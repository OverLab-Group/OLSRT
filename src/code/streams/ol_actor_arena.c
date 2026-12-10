/**
 * @file ol_actor_arena.c
 * @brief Complete memory arena implementation for process isolation
 * @version 1.2.0
 * 
 * @details Implements per-process memory arenas that provide complete isolation
 * between processes. Each arena manages its own memory pool, preventing
 * cross-process memory corruption and enabling Erlang-style "let it crash" philosophy.
 * 
 * Architecture:
 * - Each arena has a contiguous memory region from the OS
 * - Memory is allocated using bump pointer for speed
 * - Freed memory goes to free list for reuse
 * - Guard pages detect buffer overflows (platform-dependent)
 * - Statistics track usage for debugging and monitoring
 * 
 * Performance characteristics:
 * - Allocation: O(1) for bump allocation, O(n) for free list search
 * - Free: O(1) addition to free list
 * - Reset: O(1) reset of bump pointer and free list
 * 
 * @author OverLab Group
 * @date 2026
 */

#define _GNU_SOURCE

#include "ol_actor_arena.h"
#include "ol_common.h"
#include "ol_lock_mutex.h"

#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>

#if defined(_WIN32)
#include <windows.h>
#define OL_PAGE_SIZE 4096
#define OL_ALIGN_TO_PAGE(addr)                                                 \
    (((uintptr_t)(addr) + OL_PAGE_SIZE - 1) & ~(OL_PAGE_SIZE - 1))
#else
#include <unistd.h>
#include <sys/mman.h>

/**
     * @brief Get system page size
     * 
     * @return size_t System page size in bytes
     * 
     * @note Cached after first call for efficiency.
     */
static size_t ol_get_page_size(void) {
    static int state =
        0; /* 0=uninitialized, 1=initializing, 2=ready, -1=failed */
    static size_t cached_page_size = 0;
    int current = __atomic_load_n(&state, __ATOMIC_ACQUIRE);
    if (current == 2)
        return __atomic_load_n(&cached_page_size, __ATOMIC_RELAXED);
    if (current == -1)
        return 0;

    int expected = 0;
    if (__atomic_compare_exchange_n(
            &state, &expected, 1, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        long raw = sysconf(_SC_PAGESIZE);
        if (raw <= 0) {
            __atomic_store_n(&state, -1, __ATOMIC_RELEASE);
            return 0;
        }
        __atomic_store_n(&cached_page_size, (size_t)raw, __ATOMIC_RELAXED);
        __atomic_store_n(&state, 2, __ATOMIC_RELEASE);
        return (size_t)raw;
    }

    do {
        current = __atomic_load_n(&state, __ATOMIC_ACQUIRE);
    } while (current == 1);
    return current == 2 ? __atomic_load_n(&cached_page_size, __ATOMIC_RELAXED)
                        : 0;
}
#define OL_PAGE_SIZE ol_get_page_size()
#define OL_ALIGN_TO_PAGE(addr)                                                 \
    (((uintptr_t)(addr) + OL_PAGE_SIZE - 1) & ~(OL_PAGE_SIZE - 1))
#endif

/* ==================== Internal Structures ==================== */

/**
 * @brief Free list node for deallocated memory blocks
 * 
 * @details When memory is freed, it's added to a singly-linked free list
 * for future reuse. Each free block has metadata at its start.
 */
typedef struct arena_free_node {
    size_t size; /**< Size of free block (including this header) */
    struct arena_free_node* next; /**< Pointer to next free block in list */
} arena_free_node_t;

/**
 * @brief Arena metadata header
 * 
 * @details Located at the start of the arena's memory region.
 * Contains management information and guard patterns for corruption detection.
 */
typedef struct arena_header {
    size_t total_size; /**< Total arena size including this header */
    size_t used_size;  /**< Currently allocated bytes (excluding free list) */
    size_t allocated_blocks; /**< Number of active allocations */
    size_t free_blocks;      /**< Number of blocks in free list */
    size_t peak_usage;       /**< Peak memory usage reached */
    bool is_shared;     /**< Whether arena can be shared between processes */
    uint64_t owner_pid; /**< Owner process ID (0 for shared arenas) */
    uint8_t guard_pattern[64]; /**< Guard pattern for detecting corruption */
} arena_header_t;

/**
 * @brief Allocation metadata header
 * 
 * @details Prepended to each user allocation. Contains size, validation
 * magic, and guard patterns for overflow detection.
 */
typedef struct alloc_header {
    size_t size;         /* User-visible payload size. */
    size_t block_size;   /* Full block size returned to the free list. */
    size_t block_offset; /* Distance from block start to this header. */
    uint32_t magic;
    uint8_t guard_start[16];
} alloc_header_t;

/**
 * @brief Magic number for allocation validation
 * 
 * @note Helps detect memory corruption, use-after-free, and wrong pointer types.
 */
#define ALLOC_MAGIC 0xAFEA1234

/**
 * @brief Guard pattern byte value for overflow detection
 * 
 * @note 0xCC is often used in debug builds to indicate uninitialized memory.
 */
#define GUARD_PATTERN 0xCC

/**
 * @brief Main arena structure
 * 
 * @details Contains all state needed to manage the arena's memory pool.
 * Allocated separately from the arena memory itself.
 */
struct ol_arena {
    arena_header_t* header; /**< Pointer to arena metadata header */
    void* memory_pool;      /**< Start of usable memory (after header) */
    size_t pool_size;       /**< Size of usable memory in bytes */

    /* Allocation management */
    arena_free_node_t* free_list; /**< Linked list of free blocks */
    size_t free_list_size;        /**< Total bytes available in free list */

    /* Guard pages for overflow detection */
    void* guard_before; /**< Guard page before arena (read-only) */
    void* guard_after;  /**< Guard page after arena (read-only) */
    size_t guard_size;  /**< Size of each guard region */

    /* Synchronization */
    ol_mutex_t mutex; /**< Mutex for thread-safe operations */

    /*
     * Root arena mapping:
     *
     * [ guard_before ][ arena mapping ][ guard_after ]
     *
     * Sub-arenas leave these fields NULL/zero.
     */
    void* backing_mapping;
    size_t backing_mapping_size;

    /* Sub-arena ownership / relocation pinning */
    bool is_subarena;
    struct ol_arena* parent;
    void* backing_allocation;
    size_t
        child_count; /* Direct children; pins this arena against relocation */
    size_t
        pending_child_count; /* Children whose backing allocation is in progress */
    bool destroying;         /* Reject new operations after teardown begins */

    /* Statistics */
    size_t total_allocations; /**< Total allocations in arena lifetime */
    size_t total_frees;       /**< Total frees in arena lifetime */
    size_t expansion_count;   /**< Number of times arena expanded */
};

/* ==================== Internal Helper Functions ==================== */

/**
 * @brief Initialize guard pages around arena memory
 * 
 * @param arena Arena instance
 * @return int OL_SUCCESS on success, OL_ERROR on failure
 * 
 * @details Creates read-only memory pages before and after the arena
 * to detect buffer overflows and underflows via segmentation faults.
 * 
 * @note Platform-specific implementation:
 *       - Windows: VirtualAlloc with PAGE_READONLY
 *       - Unix: mmap with PROT_READ
 */

/*
 * Validate the complete backing mapping before publishing it into an arena.
 * This function does not mutate arena state.
 */
static bool ol_arena_validate_mapping(void* mapping,
                                      size_t mapping_size,
                                      arena_header_t* header,
                                      size_t total_size,
                                      size_t page_size) {
    if (!mapping || !header || page_size == 0 ||
        (page_size & (page_size - 1)) != 0) {
        return false;
    }

    if (page_size > SIZE_MAX / 2)
        return false;
    const size_t guard_span = page_size * 2;

    if (total_size < sizeof(arena_header_t) ||
        total_size > SIZE_MAX - guard_span) {
        return false;
    }

    const size_t expected_mapping_size = total_size + guard_span;

    if (mapping_size != expected_mapping_size) {
        return false;
    }

    const uintptr_t mapping_addr = (uintptr_t)mapping;

    if (mapping_addr % page_size != 0 ||
        mapping_addr > UINTPTR_MAX - mapping_size ||
        mapping_addr > UINTPTR_MAX - page_size) {
        return false;
    }

    const uintptr_t expected_header_addr = mapping_addr + page_size;

    if ((uintptr_t)header != expected_header_addr ||
        expected_header_addr > UINTPTR_MAX - total_size) {
        return false;
    }

    const uintptr_t guard_after_addr = expected_header_addr + total_size;
    const uintptr_t mapping_end_addr = mapping_addr + mapping_size;

    if (guard_after_addr > UINTPTR_MAX - page_size ||
        guard_after_addr + page_size != mapping_end_addr) {
        return false;
    }

    return true;
}

static int ol_arena_init_guards(ol_arena_t* arena) {
    if (!arena || !arena->header || arena->is_subarena ||
        !arena->backing_mapping || arena->backing_mapping_size == 0) {
        return OL_ERROR;
    }

    const size_t page_size = (size_t)OL_PAGE_SIZE;
    const size_t total_size = arena->header->total_size;

    if (!ol_arena_validate_mapping(arena->backing_mapping,
                                   arena->backing_mapping_size,
                                   arena->header,
                                   total_size,
                                   page_size)) {
        return OL_ERROR;
    }

    arena->guard_size = page_size;
    arena->guard_before = arena->backing_mapping;
    arena->guard_after = (char*)arena->header + total_size;

    return OL_SUCCESS;
}

/**
 * @brief Destroy guard pages
 * 
 * @param arena Arena instance
 * 
 * @note Platform-specific cleanup of guard page memory.
 */
static void ol_arena_destroy_guards(ol_arena_t* arena) {
    if (!arena) {
        return;
    }

    /*
     * Guard pages are part of the root backing mapping.
     * Do not unmap them independently.
     *
     * The complete mapping is released by root destruction or replaced
     * during expansion.
     */
    arena->guard_before = NULL;
    arena->guard_after = NULL;
    arena->guard_size = 0;
}

/**
 * @brief Validate allocation header for corruption
 * 
 * @param header Allocation header to validate
 * @return int OL_SUCCESS if valid, OL_ERROR if corrupted
 * 
 * @details Checks:
 * 1. Magic number matches ALLOC_MAGIC
 * 2. Guard patterns are intact
 * 
 * @note This validation helps catch memory corruption early.
 */
static int ol_arena_validate_allocation(const alloc_header_t* header) {
    if (!header)
        return OL_ERROR;

    /* Check magic number */
    if (header->magic != ALLOC_MAGIC) {
        return OL_ERROR;
    }

    /* Check start guard pattern */
    for (int i = 0; i < 16; i++) {
        if (header->guard_start[i] != GUARD_PATTERN) {
            return OL_ERROR;
        }
    }

    return OL_SUCCESS;
}

/**
 * @brief Find free block of at least specified size
 * 
 * @param arena Arena instance
 * @param size Minimum size needed (including headers)
 * @return arena_free_node_t** Pointer to pointer to found block (for list removal)
 * 
 * @details Searches free list for first-fit block. Returns pointer to
 * the pointer that points to the found block, allowing easy removal.
 * 
 * @note Returns NULL if no suitable block found.
 */
static arena_free_node_t** ol_arena_find_free_block(ol_arena_t* arena,
                                                    size_t size) {
    if (!arena || !arena->free_list)
        return NULL;

    arena_free_node_t** node_ptr = &arena->free_list;
    while (*node_ptr) {
        if ((*node_ptr)->size >= size) {
            return node_ptr;
        }
        node_ptr = &(*node_ptr)->next;
    }

    return NULL;
}

/**
 * @brief Split a free block if it's larger than needed
 * 
 * @param block Free block to split
 * @param size Size needed for allocation
 * 
 * @details If block is significantly larger than requested size,
 * splits it into two blocks: one of requested size and one with
 * the remainder.
 * 
 * @note Only splits if remainder is large enough to be useful
 *       (at least sizeof(arena_free_node_t) + 16 bytes).
 */
static void ol_arena_split_free_block(arena_free_node_t* block, size_t size) {
    if (!block || block->size < size ||
        block->size - size < sizeof(arena_free_node_t) + 16) {
        return; /* Not worth splitting */
    }

    size_t remaining = block->size - size;
    arena_free_node_t* new_block = (arena_free_node_t*)((char*)block + size);
    new_block->size = remaining;
    new_block->next = block->next;

    block->size = size;
    block->next = new_block;
}

/**
 * @brief Coalesce adjacent free blocks in free list
 * 
 * @param arena Arena instance
 * 
 * @details Merges physically adjacent free blocks into larger blocks
 * to reduce fragmentation and improve allocation efficiency.
 * 
 * @note Called periodically when free list grows large.
 */
static void ol_arena_coalesce_free_blocks(ol_arena_t* arena) {
    if (!arena || !arena->free_list)
        return;

    arena_free_node_t* current = arena->free_list;
    while (current && current->next) {
        void* current_end = (char*)current + current->size;
        if (current_end == (void*)current->next) {
            /* Merge only if the combined size is representable. */
            if (current->next->size > SIZE_MAX - current->size) {
                current = current->next;
                continue;
            }

            current->size += current->next->size;
            current->next = current->next->next;
            if (arena->header->free_blocks > 0)
                arena->header->free_blocks--;
        } else {
            current = current->next;
        }
    }
}

/**
 * @brief Expand arena memory pool without copying data
 * 
 * @param arena Arena to expand
 * @param additional_size Additional size needed in bytes
 * @return int OL_SUCCESS on success, OL_ERROR on failure
 * 
 * @details Attempts to expand arena in-place if possible. If not,
 * allocates new region and copies data (expensive fallback).
 * 
 * @note Platform-specific expansion strategies:
 *       - Windows: VirtualAlloc with MEM_COMMIT on existing region
 *       - Linux: mremap for efficient in-place expansion
 *       - Other Unix: mmap new region and copy
 */
static int ol_arena_expand_pool(ol_arena_t* arena, size_t additional_size) {
    if (!arena || additional_size == 0 || arena->is_subarena ||
        arena->child_count != 0 || arena->pending_child_count != 0 ||
        arena->destroying || !arena->header || !arena->backing_mapping ||
        arena->header->allocated_blocks != 0 || arena->free_list != NULL) {
        return OL_ERROR;
    }

    const size_t page_size = (size_t)OL_PAGE_SIZE;

    if (page_size == 0 || additional_size % page_size != 0) {
        return OL_ERROR;
    }

    const size_t header_span = (size_t)OL_ALIGN_TO_PAGE(sizeof(arena_header_t));

    const size_t old_total_size = arena->header->total_size;

    if (old_total_size < header_span ||
        additional_size > SIZE_MAX - old_total_size) {
        return OL_ERROR;
    }

    const size_t new_total_size = old_total_size + additional_size;

    if (page_size > SIZE_MAX / 2)
        return OL_ERROR;
    const size_t guard_span = page_size * 2;

    if (new_total_size > SIZE_MAX - guard_span ||
        old_total_size > SIZE_MAX - guard_span) {
        return OL_ERROR;
    }

    const size_t old_mapping_size = arena->backing_mapping_size;
    const size_t new_mapping_size = new_total_size + guard_span;

    if (old_mapping_size != old_total_size + guard_span) {
        return OL_ERROR;
    }

    void* old_mapping = arena->backing_mapping;
    void* old_header = arena->header;

    void* new_mapping = NULL;
    void* new_header = NULL;

#if defined(_WIN32)

    /*
     * Reserve a complete replacement mapping with inaccessible guards.
     * Commit only the arena's interior region.
     */
    new_mapping =
        VirtualAlloc(NULL, new_mapping_size, MEM_RESERVE, PAGE_NOACCESS);

    if (!new_mapping) {
        return OL_ERROR;
    }

    new_header = (char*)new_mapping + page_size;

    void* committed =
        VirtualAlloc(new_header, new_total_size, MEM_COMMIT, PAGE_READWRITE);

    if (committed != new_header) {
        VirtualFree(new_mapping, 0, MEM_RELEASE);
        return OL_ERROR;
    }

    memcpy(new_header, old_header, old_total_size);

    ((arena_header_t*)new_header)->total_size = new_total_size;

    if (!ol_arena_validate_mapping(new_mapping,
                                   new_mapping_size,
                                   (arena_header_t*)new_header,
                                   new_total_size,
                                   page_size)) {
        VirtualFree(new_mapping, 0, MEM_RELEASE);
        return OL_ERROR;
    }

    /*
     * The replacement is ready and validated before the old mapping
     * is released.
     */
    if (!VirtualFree(old_mapping, 0, MEM_RELEASE)) {
        VirtualFree(new_mapping, 0, MEM_RELEASE);
        return OL_ERROR;
    }

#else

    /* Linux uses the portable replacement mapping fallback below. */

    if (!new_mapping) {
        /*
         * Portable Unix fallback:
         * allocate a new inaccessible mapping, enable the interior,
         * copy old contents, then release the old mapping.
         */
        new_mapping = mmap(NULL,
                           new_mapping_size,
                           PROT_NONE,
                           MAP_PRIVATE | MAP_ANONYMOUS,
                           -1,
                           0);

        if (new_mapping == MAP_FAILED) {
            return OL_ERROR;
        }

        new_header = (char*)new_mapping + page_size;

        if (mprotect(new_header, new_total_size, PROT_READ | PROT_WRITE) != 0) {
            munmap(new_mapping, new_mapping_size);
            return OL_ERROR;
        }

        memcpy(new_header, old_header, old_total_size);

        ((arena_header_t*)new_header)->total_size = new_total_size;

        if (!ol_arena_validate_mapping(new_mapping,
                                       new_mapping_size,
                                       (arena_header_t*)new_header,
                                       new_total_size,
                                       page_size)) {
            munmap(new_mapping, new_mapping_size);
            return OL_ERROR;
        }

        if (munmap(old_mapping, old_mapping_size) != 0) {
            munmap(new_mapping, new_mapping_size);
            return OL_ERROR;
        }
    }

#endif /* _WIN32 */

    /*
     * Commit the replacement metadata.
     */
    arena->backing_mapping = new_mapping;
    arena->backing_mapping_size = new_mapping_size;

    arena->header = (arena_header_t*)new_header;
    arena->memory_pool = (char*)new_header + header_span;
    arena->pool_size = new_total_size - header_span;

    arena->header->total_size = new_total_size;

    /*
     * The candidate mapping was validated before the old mapping
     * was released. Publish the corresponding guard metadata directly.
     */
    arena->guard_size = page_size;
    arena->guard_before = new_mapping;
    arena->guard_after = (char*)new_header + new_total_size;

    arena->expansion_count++;

    return OL_SUCCESS;
}


/* Allocate a block whose returned user pointer satisfies `alignment`.
 * The allocation header is placed immediately before the user pointer while
 * block_offset/block_size retain the original block boundaries. */
static void* ol_arena_alloc_internal(ol_arena_t* arena,
                                     size_t alignment,
                                     size_t size,
                                     bool lock_mutex) {
    if (!arena || size == 0 || alignment == 0 ||
        (alignment & (alignment - 1)) != 0) {
        return NULL;
    }

    /* Keep ordinary allocations at least 8-byte aligned. */
    if (alignment < 8)
        alignment = 8;

    const size_t fixed_overhead = sizeof(alloc_header_t) + 16;
    if (alignment - 1 > SIZE_MAX - fixed_overhead ||
        size > SIZE_MAX - fixed_overhead - (alignment - 1)) {
        return NULL;
    }

    size_t total_size = fixed_overhead + (alignment - 1) + size;
    if (total_size > SIZE_MAX - 7)
        return NULL;
    total_size = (total_size + 7) & ~(size_t)7;

    if (lock_mutex)
        ol_mutex_lock(&arena->mutex);

    if (!arena->header || arena->destroying ||
        arena->header->used_size > arena->pool_size) {
        if (lock_mutex)
            ol_mutex_unlock(&arena->mutex);
        return NULL;
    }

    arena_free_node_t** free_block_ptr =
        ol_arena_find_free_block(arena, total_size);

    if (!free_block_ptr || !*free_block_ptr) {
        size_t available = arena->pool_size - arena->header->used_size;
        if (available < total_size) {
            size_t needed = total_size - available;
            size_t page_extra = (size_t)OL_PAGE_SIZE;
            if (page_extra > SIZE_MAX / 4 ||
                needed > SIZE_MAX - page_extra * 4) {
                if (lock_mutex)
                    ol_mutex_unlock(&arena->mutex);
                return NULL;
            }

            size_t expansion = needed + page_extra * 4;
            size_t page = (size_t)OL_PAGE_SIZE;
            if (page == 0) {
                if (lock_mutex)
                    ol_mutex_unlock(&arena->mutex);
                return NULL;
            }

            size_t remainder = expansion % page;
            if (remainder != 0) {
                size_t padding = page - remainder;

                if (expansion > SIZE_MAX - padding) {
                    if (lock_mutex)
                        ol_mutex_unlock(&arena->mutex);
                    return NULL;
                }

                expansion += padding;
            }

            if (ol_arena_expand_pool(arena, expansion) != OL_SUCCESS) {
                if (lock_mutex)
                    ol_mutex_unlock(&arena->mutex);
                return NULL;
            }

            /*
             * Expansion may relocate the backing mapping.
             * Recompute the free-list link to avoid a stale pointer.
             */
            free_block_ptr = ol_arena_find_free_block(arena, total_size);
        }
    }
    void* block = NULL;
    size_t block_size = total_size;
    bool from_free_list = false;
    size_t previous_used_size = arena->header->used_size;

    if (free_block_ptr && *free_block_ptr) {
        arena_free_node_t* free_block = *free_block_ptr;
        size_t original_block_size = free_block->size;

        /*
         * Validate accounting before modifying the free-list node.
         * This guarantees that removing and later restoring block_size
         * cannot overflow free_list_size.
         */
        if (arena->free_list_size < original_block_size) {
            if (lock_mutex)
                ol_mutex_unlock(&arena->mutex);
            return NULL;
        }

        ol_arena_split_free_block(free_block, total_size);

        bool was_split = free_block->size < original_block_size;

        block = (void*)free_block;
        block_size = free_block->size;
        *free_block_ptr = free_block->next;
        from_free_list = true;

        if (arena->free_list_size >= block_size)
            arena->free_list_size -= block_size;
        else
            arena->free_list_size = 0;

        /* A split leaves one remainder node in the free list. */
        /* Removing a whole node decreases the count; a split keeps
         * one remainder node in the free list, so the count is unchanged. */
        if (!was_split && arena->header->free_blocks > 0)
            arena->header->free_blocks--;
    } else {
        block = (char*)arena->memory_pool + previous_used_size;
        arena->header->used_size += total_size;
    }

    uintptr_t first_user = (uintptr_t)block + sizeof(alloc_header_t);
    if (first_user > UINTPTR_MAX - (alignment - 1)) {
        /* This should be unreachable for a valid mapped arena; fail safely. */
        if (from_free_list) {
            arena_free_node_t* node = (arena_free_node_t*)block;
            node->size = block_size;
            node->next = arena->free_list;
            arena->free_list = node;
            arena->free_list_size += block_size;
            arena->header->free_blocks++;
        } else {
            /* Bump allocation is at the tail; restore its previous position. */
            arena->header->used_size = previous_used_size;
        }
        if (lock_mutex)
            ol_mutex_unlock(&arena->mutex);
        return NULL;
    }
    uintptr_t user_addr =
        (first_user + alignment - 1) & ~(uintptr_t)(alignment - 1);
    alloc_header_t* header =
        (alloc_header_t*)(user_addr - sizeof(alloc_header_t));
    size_t block_offset = (size_t)((uintptr_t)header - (uintptr_t)block);

    if (block_offset > block_size ||
        sizeof(*header) > block_size - block_offset ||
        size > block_size - block_offset - sizeof(*header) ||
        16 > block_size - block_offset - sizeof(*header) - size) {
        /* Return the block to the free list rather than exposing bad metadata. */
        if (from_free_list) {
            arena_free_node_t* node = (arena_free_node_t*)block;
            node->size = block_size;
            node->next = arena->free_list;
            arena->free_list = node;
            arena->free_list_size += block_size;
            arena->header->free_blocks++;
        } else {
            /* Bump allocation is at the tail; restore its previous position. */
            arena->header->used_size = previous_used_size;
        }
        if (lock_mutex)
            ol_mutex_unlock(&arena->mutex);
        return NULL;
    }

    header->size = size;
    header->block_size = block_size;
    header->block_offset = block_offset;
    header->magic = ALLOC_MAGIC;
    memset(header->guard_start, GUARD_PATTERN, sizeof(header->guard_start));
    memset((void*)(user_addr + size), GUARD_PATTERN, 16);

    arena->header->allocated_blocks++;
    arena->total_allocations++;
    if (arena->header->used_size > arena->header->peak_usage)
        arena->header->peak_usage = arena->header->used_size;

    if (lock_mutex)
        ol_mutex_unlock(&arena->mutex);
    return (void*)user_addr;
}

/* ==================== Public API Implementation ==================== */

/**
 * @brief Create a new memory arena
 * 
 * @param size Initial arena size in bytes (0 = use default)
 * @param is_shared If true, arena can be shared between processes
 * @return ol_arena_t* New arena instance, NULL on failure
 * 
 * @details Creates a fully initialized memory arena with:
 * 1. Arena structure allocation
 * 2. Memory region from OS (page-aligned)
 * 3. Guard pages for overflow detection
 * 4. Initialized metadata and free list
 * 5. Synchronization mutex
 * 
 * @note Default size is 4MB. Actual allocated size is page-aligned.
 */
ol_arena_t* ol_arena_create(size_t size, bool is_shared) {
    const size_t page_size = (size_t)OL_PAGE_SIZE;

    if (page_size == 0) {
        return NULL;
    }

    if (size == 0) {
        size = 4 * 1024 * 1024;
    }

    /*
     * Safe page alignment for requested pool size.
     */
    if (size > SIZE_MAX - (page_size - 1)) {
        return NULL;
    }

    size = ((size + page_size - 1) / page_size) * page_size;

    /*
     * Safe page alignment for the arena header.
     */
    const size_t header_size = sizeof(arena_header_t);

    if (header_size > SIZE_MAX - (page_size - 1)) {
        return NULL;
    }

    const size_t header_span =
        ((header_size + page_size - 1) / page_size) * page_size;

    if (size > SIZE_MAX - header_span) {
        return NULL;
    }

    const size_t total_size = header_span + size;

    if (total_size > SIZE_MAX - (2 * page_size)) {
        return NULL;
    }

    const size_t mapping_size = total_size + (2 * page_size);

    void* mapping = NULL;
    void* memory = NULL;

#if defined(_WIN32)

    /*
     * Reserve the complete mapping as inaccessible.
     * Commit the middle arena region as read/write.
     */
    mapping = VirtualAlloc(NULL, mapping_size, MEM_RESERVE, PAGE_NOACCESS);

    if (!mapping) {
        return NULL;
    }

    memory = (char*)mapping + page_size;

    void* committed =
        VirtualAlloc(memory, total_size, MEM_COMMIT, PAGE_READWRITE);

    if (committed != memory) {
        VirtualFree(mapping, 0, MEM_RELEASE);
        return NULL;
    }

#else

    mapping =
        mmap(NULL, mapping_size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    if (mapping == MAP_FAILED) {
        return NULL;
    }

    memory = (char*)mapping + page_size;

    if (mprotect(memory, total_size, PROT_READ | PROT_WRITE) != 0) {
        munmap(mapping, mapping_size);
        return NULL;
    }

#endif

    ol_arena_t* arena = (ol_arena_t*)calloc(1, sizeof(ol_arena_t));

    if (!arena) {
#if defined(_WIN32)
        VirtualFree(mapping, 0, MEM_RELEASE);
#else
        munmap(mapping, mapping_size);
#endif
        return NULL;
    }

    arena->backing_mapping = mapping;
    arena->backing_mapping_size = mapping_size;

    arena->header = (arena_header_t*)memory;

    arena->header->total_size = total_size;
    arena->header->used_size = 0;
    arena->header->allocated_blocks = 0;
    arena->header->free_blocks = 0;
    arena->header->peak_usage = 0;
    arena->header->is_shared = is_shared;
    arena->header->owner_pid = 0;

    memset(arena->header->guard_pattern, GUARD_PATTERN, 64);

    arena->memory_pool = (char*)memory + header_span;
    arena->pool_size = size;

    arena->free_list = NULL;
    arena->free_list_size = 0;

    arena->total_allocations = 0;
    arena->total_frees = 0;
    arena->expansion_count = 0;

    if (ol_mutex_init(&arena->mutex) != OL_SUCCESS) {
        free(arena);

#if defined(_WIN32)
        VirtualFree(mapping, 0, MEM_RELEASE);
#else
        munmap(mapping, mapping_size);
#endif
        return NULL;
    }

    if (ol_arena_init_guards(arena) != OL_SUCCESS) {
        ol_mutex_destroy(&arena->mutex);
        free(arena);

#if defined(_WIN32)
        VirtualFree(mapping, 0, MEM_RELEASE);
#else
        munmap(mapping, mapping_size);
#endif
        return NULL;
    }

    return arena;
}

/**
 * @brief Destroy arena and free all resources
 * 
 * @param arena Arena to destroy (can be NULL)
 * 
 * @details Performs complete cleanup in reverse creation order:
 * 1. Destroy guard pages
 * 2. Free OS memory region
 * 3. Destroy synchronization mutex
 * 4. Free arena structure
 * 
 * @note Safe to call with NULL (no-op).
 */
void ol_arena_destroy(ol_arena_t* arena) {
    if (!arena) {
        return;
    }

    /*
     * Sub-arena teardown remains independent from root mapping release.
     */
    if (arena->is_subarena) {
        ol_arena_t* parent = arena->parent;
        void* backing = arena->backing_allocation;

        ol_mutex_lock(&arena->mutex);

        if (arena->destroying || arena->child_count != 0) {
            ol_mutex_unlock(&arena->mutex);
            return;
        }

        arena->destroying = true;
        ol_mutex_unlock(&arena->mutex);

        (void)ol_arena_destroy_guards(arena);
        ol_mutex_destroy(&arena->mutex);
        free(arena);

        /*
         * Keep the parent pinned until the backing allocation is returned.
         */
        if (parent && backing) {
            ol_arena_free(parent, backing);

            ol_mutex_lock(&parent->mutex);

            if (parent->child_count > 0) {
                parent->child_count--;
            }

            ol_mutex_unlock(&parent->mutex);
        }

        return;
    }

    /*
     * Root teardown cannot invalidate storage still owned by children.
     */
    ol_mutex_lock(&arena->mutex);

    if (!arena->header || !arena->backing_mapping || arena->destroying ||
        arena->child_count != 0 || arena->pending_child_count != 0) {
        ol_mutex_unlock(&arena->mutex);
        return;
    }

    arena->destroying = true;

    void* mapping = arena->backing_mapping;
    size_t mapping_size = arena->backing_mapping_size;

    arena->backing_mapping = NULL;
    arena->backing_mapping_size = 0;

    arena->header = NULL;
    arena->memory_pool = NULL;
    arena->pool_size = 0;

    ol_mutex_unlock(&arena->mutex);

    (void)ol_arena_destroy_guards(arena);

#if defined(_WIN32)
    VirtualFree(mapping, 0, MEM_RELEASE);
#else
    munmap(mapping, mapping_size);
#endif

    ol_mutex_destroy(&arena->mutex);
    free(arena);
}

/**
 * @brief Allocate memory from arena
 * 
 * @param arena Arena to allocate from
 * @param size Size to allocate in bytes
 * @return void* Allocated memory, NULL on failure
 * 
 * @details Allocation process:
 * 1. Check free list first (reuse)
 * 2. If no suitable free block, use bump allocation
 * 3. Expand arena if out of space
 * 4. Initialize allocation header and guard patterns
 * 
 * @note Thread-safe (uses mutex). Returns 8-byte aligned memory.
 */
void* ol_arena_alloc(ol_arena_t* arena, size_t size) {
    return ol_arena_alloc_internal(arena, 8, size, true);
}

void* ol_arena_alloc_aligned(ol_arena_t* arena, size_t alignment, size_t size) {
    if (alignment == 0 || (alignment & (alignment - 1)) != 0)
        return NULL;
    return ol_arena_alloc_internal(arena, alignment, size, true);
}

/**
 * @brief Free memory allocated from arena
 * 
 * @param arena Arena that memory belongs to
 * @param ptr Pointer to free (must have been allocated from this arena)
 * 
 * @details Freeing process:
 * 1. Find allocation header
 * 2. Validate allocation (magic, guard patterns)
 * 3. Add to free list for reuse
 * 4. Update statistics
 * 5. Optionally coalesce adjacent free blocks
 * 
 * @note Thread-safe. Does not immediately return memory to OS.
 *       Memory becomes available for future allocations.
 */
void ol_arena_free(ol_arena_t* arena, void* ptr) {
    if (!arena || !ptr)
        return;

    ol_mutex_lock(&arena->mutex);
    if (!arena->header || !arena->memory_pool || arena->destroying) {
        ol_mutex_unlock(&arena->mutex);
        return;
    }

    uintptr_t pool_base = (uintptr_t)arena->memory_pool;
    uintptr_t user_addr = (uintptr_t)ptr;
    if (user_addr < pool_base || user_addr - pool_base >= arena->pool_size ||
        user_addr - pool_base < sizeof(alloc_header_t)) {
        ol_mutex_unlock(&arena->mutex);
        return;
    }

    alloc_header_t* header =
        (alloc_header_t*)(user_addr - sizeof(alloc_header_t));
    if (ol_arena_validate_allocation(header) != OL_SUCCESS ||
        header->block_offset > user_addr - pool_base ||
        header->block_offset > header->block_size ||
        sizeof(*header) > header->block_size - header->block_offset ||
        header->size >
            header->block_size - header->block_offset - sizeof(*header) ||
        16 > header->block_size - header->block_offset - sizeof(*header) -
                 header->size) {
        ol_mutex_unlock(&arena->mutex);
        return;
    }

    uintptr_t block_addr = (uintptr_t)header - header->block_offset;
    if (block_addr < pool_base || block_addr - pool_base > arena->pool_size ||
        header->block_size >
            arena->pool_size - (size_t)(block_addr - pool_base) ||
        header->block_offset > header->block_size ||
        sizeof(*header) > header->block_size - header->block_offset ||
        header->size >
            header->block_size - header->block_offset - sizeof(*header) ||
        16 > header->block_size - header->block_offset - sizeof(*header) -
                 header->size) {
        ol_mutex_unlock(&arena->mutex);
        return;
    }

    /* Validate the trailing guard before returning the block to the free list. */
    const uint8_t* end_guard = (const uint8_t*)ptr + header->size;
    for (size_t i = 0; i < 16; ++i) {
        if (end_guard[i] != GUARD_PATTERN) {
            ol_mutex_unlock(&arena->mutex);
            return;
        }
    }

    size_t block_size = header->block_size;
    if (block_size > SIZE_MAX - arena->free_list_size) {
        /* Refuse the free rather than corrupt free-list accounting. */
        ol_mutex_unlock(&arena->mutex);
        return;
    }

    header->magic = 0;

    arena_free_node_t* free_node = (arena_free_node_t*)block_addr;
    free_node->size = block_size;
    free_node->next = arena->free_list;
    arena->free_list = free_node;
    arena->free_list_size += block_size;

    if (arena->header->allocated_blocks > 0)
        arena->header->allocated_blocks--;
    arena->header->free_blocks++;
    arena->total_frees++;

    if (arena->header->free_blocks > 16)
        ol_arena_coalesce_free_blocks(arena);

    ol_mutex_unlock(&arena->mutex);
}

/**
 * @brief Reset arena (free all allocations)
 * 
 * @param arena Arena to reset
 * 
 * @details Quickly resets arena to empty state by:
 * 1. Resetting used size counter
 * 2. Clearing allocation count
 * 3. Discarding free list
 * 4. Resetting peak usage
 * 
 * @note Much faster than freeing each allocation individually.
 *       Does not return memory to OS.
 */
void ol_arena_reset(ol_arena_t* arena) {
    if (!arena)
        return;

    ol_mutex_lock(&arena->mutex);

    if (!arena->header || !arena->memory_pool || arena->destroying ||
        arena->child_count != 0 || arena->pending_child_count != 0) {
        ol_mutex_unlock(&arena->mutex);
        return;
    }

    /* Reset invalidates prior allocations and erases stale allocation headers. */
    memset(arena->memory_pool, 0, arena->pool_size);
    arena->header->used_size = 0;
    arena->header->allocated_blocks = 0;
    arena->header->free_blocks = 0;
    arena->header->peak_usage = 0;
    arena->free_list = NULL;
    arena->free_list_size = 0;
    arena->total_allocations = 0;
    arena->total_frees = 0;

    ol_mutex_unlock(&arena->mutex);
}

/**
 * @brief Get arena statistics
 * 
 * @param arena Arena to get stats for
 * @param stats Output structure to fill with statistics
 * @return int OL_SUCCESS on success, OL_ERROR on error
 */
int ol_arena_get_stats(const ol_arena_t* arena, ol_arena_stats_t* stats) {
    if (!arena || !stats) {
        return OL_ERROR;
    }

    ol_mutex_lock((ol_mutex_t*)&arena->mutex);

    if (!arena->header || arena->destroying) {
        ol_mutex_unlock((ol_mutex_t*)&arena->mutex);
        return OL_ERROR;
    }

    stats->total_size = arena->pool_size;
    stats->used_size = arena->header->used_size;
    stats->alloc_count = arena->header->allocated_blocks;
    stats->free_count = arena->header->free_blocks;
    stats->peak_usage = arena->header->peak_usage;

    ol_mutex_unlock((ol_mutex_t*)&arena->mutex);

    return OL_SUCCESS;
}

/**
 * @brief Check if pointer belongs to arena
 * 
 * @param arena Arena to check against
 * @param ptr Pointer to check
 * @return bool true if pointer is within arena's memory range, false otherwise
 */
bool ol_arena_contains(const ol_arena_t* arena, const void* ptr) {
    if (!arena || !ptr) {
        return false;
    }

    ol_mutex_lock((ol_mutex_t*)&arena->mutex);
    bool contains = false;
    if (arena->memory_pool && !arena->destroying) {
        uintptr_t addr = (uintptr_t)ptr;
        uintptr_t pool_start = (uintptr_t)arena->memory_pool;
        if (pool_start <= UINTPTR_MAX - arena->pool_size) {
            uintptr_t pool_end = pool_start + arena->pool_size;
            contains = addr >= pool_start && addr < pool_end;
        }
    }
    ol_mutex_unlock((ol_mutex_t*)&arena->mutex);
    return contains;
}

/**
 * @brief Get arena total size
 * 
 * @param arena Arena instance
 * @return size_t Total size in bytes, 0 if arena is NULL
 */
size_t ol_arena_total_size(const ol_arena_t* arena) {
    if (!arena)
        return 0;

    size_t total = 0;
    ol_mutex_lock((ol_mutex_t*)&arena->mutex);
    if (arena->header && !arena->destroying)
        total = arena->pool_size;
    ol_mutex_unlock((ol_mutex_t*)&arena->mutex);
    return total;
}

/**
 * @brief Get arena used size
 * 
 * @param arena Arena instance
 * @return size_t Currently used size in bytes, 0 if arena is NULL
 */
size_t ol_arena_used_size(const ol_arena_t* arena) {
    if (!arena)
        return 0;

    size_t used = 0;
    ol_mutex_lock((ol_mutex_t*)&arena->mutex);
    if (arena->header && !arena->destroying)
        used = arena->header->used_size;
    ol_mutex_unlock((ol_mutex_t*)&arena->mutex);

    return used;
}

/**
 * @brief Expand arena if possible
 * 
 * @param arena Arena to expand
 * @param additional_size Additional size needed in bytes
 * @return int OL_SUCCESS on success, OL_ERROR on failure
 * 
 * @note Thread-safe wrapper around internal expansion function.
 */
int ol_arena_expand(ol_arena_t* arena, size_t additional_size) {
    if (!arena || additional_size == 0 || arena->is_subarena) {
        return OL_ERROR;
    }

    ol_mutex_lock(&arena->mutex);

    /* Check lifecycle and relocation pins under the arena mutex. */
    if (!arena->header || arena->destroying || arena->child_count != 0 ||
        arena->pending_child_count != 0) {
        ol_mutex_unlock(&arena->mutex);
        return OL_ERROR;
    }

    /* Align to page size without overflowing. */
    size_t page_size = (size_t)OL_PAGE_SIZE;
    if (page_size == 0) {
        ol_mutex_unlock(&arena->mutex);
        return OL_ERROR;
    }

    size_t remainder = additional_size % page_size;
    if (remainder != 0) {
        size_t padding = page_size - remainder;

        if (additional_size > SIZE_MAX - padding) {
            ol_mutex_unlock(&arena->mutex);
            return OL_ERROR;
        }

        additional_size += padding;
    }

    int result = ol_arena_expand_pool(arena, additional_size);

    ol_mutex_unlock(&arena->mutex);

    return result;
}

/**
 * @brief Create a sub-arena within parent arena
 * 
 * @param parent Parent arena to allocate sub-arena from
 * @param size Sub-arena size in bytes
 * @return ol_arena_t* New sub-arena, NULL on failure
 * 
 * @details Sub-arenas are allocated from parent arena's memory.
 * They share the parent's mutex for synchronization.
 * 
 * @note Sub-arena destruction is manual, but destroying parent
 *       invalidates all sub-arenas.
 */
ol_arena_t* ol_arena_create_sub(ol_arena_t* parent, size_t size) {
    if (!parent || size == 0 || size > SIZE_MAX - sizeof(arena_header_t))
        return NULL;

    /*
     * Keep the parent mutex held across backing allocation and pin
     * conversion. This permits expansion while preventing relocation
     * between allocation and activation of the child pin.
     */
    ol_mutex_lock(&parent->mutex);

    if (!parent->header || parent->destroying) {
        ol_mutex_unlock(&parent->mutex);
        return NULL;
    }

    parent->pending_child_count++;

    /*
     * The mutex is already held. The allocation function must leave
     * it held on every exit path.
     *
     * Expansion remains possible while child_count is zero.
     */
    void* backing = ol_arena_alloc_internal(
        parent, 8, sizeof(arena_header_t) + size, false);

    if (!backing) {
        if (parent->pending_child_count > 0)
            parent->pending_child_count--;

        ol_mutex_unlock(&parent->mutex);
        return NULL;
    }

    /*
     * Atomically convert pending to active while the parent mutex
     * remains held. Relocation is blocked after this point.
     */
    if (parent->pending_child_count > 0)
        parent->pending_child_count--;

    parent->child_count++;

    ol_mutex_unlock(&parent->mutex);

    ol_arena_t* sub_arena = (ol_arena_t*)calloc(1, sizeof(*sub_arena));
    if (!sub_arena) {
        ol_arena_free(parent, backing);
        ol_mutex_lock(&parent->mutex);
        if (parent->child_count > 0)
            parent->child_count--;
        ol_mutex_unlock(&parent->mutex);
        return NULL;
    }

    sub_arena->header = (arena_header_t*)backing;
    sub_arena->memory_pool = (char*)backing + sizeof(arena_header_t);
    sub_arena->pool_size = size;
    sub_arena->free_list = NULL;
    sub_arena->free_list_size = 0;
    sub_arena->guard_before = NULL;
    sub_arena->guard_after = NULL;
    sub_arena->guard_size = 0;
    sub_arena->is_subarena = true;
    sub_arena->parent = parent;
    sub_arena->backing_allocation = backing;
    sub_arena->child_count = 0;

    sub_arena->header->total_size = sizeof(arena_header_t) + size;
    sub_arena->header->used_size = 0;
    sub_arena->header->allocated_blocks = 0;
    sub_arena->header->free_blocks = 0;
    sub_arena->header->peak_usage = 0;
    sub_arena->header->is_shared = false;
    sub_arena->header->owner_pid = 0;
    memset(sub_arena->header->guard_pattern,
           GUARD_PATTERN,
           sizeof(sub_arena->header->guard_pattern));

    if (ol_mutex_init(&sub_arena->mutex) != OL_SUCCESS) {
        free(sub_arena);
        ol_arena_free(parent, backing);
        ol_mutex_lock(&parent->mutex);
        if (parent->child_count > 0)
            parent->child_count--;
        ol_mutex_unlock(&parent->mutex);
        return NULL;
    }

    return sub_arena;
}

/**
 * @brief Check if arena is shared between processes
 * 
 * @param arena Arena instance
 * @return bool true if arena is shared, false otherwise
 */
bool ol_arena_is_shared(const ol_arena_t* arena) {
    if (!arena)
        return false;

    bool shared = false;
    ol_mutex_lock((ol_mutex_t*)&arena->mutex);
    if (arena->header && !arena->destroying)
        shared = arena->header->is_shared;
    ol_mutex_unlock((ol_mutex_t*)&arena->mutex);
    return shared;
}
