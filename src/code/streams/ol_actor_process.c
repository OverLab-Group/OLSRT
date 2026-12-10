/**
 * @file ol_actor_process.c
 * @brief Complete process management with Erlang/OTP-style isolation
 * @version 1.2.0
 *
 * @details Implements isolated processes similar to Erlang/OTP BEAM VM.
 * Each process has its own memory arena, execution context, mailbox, and
 * can be linked/monitored. Supports supervision trees and "let it crash"
 * philosophy with automatic restarts.
 *
 * Architecture highlights:
 * - Global process registry for PID lookup
 * - Mailbox with serialized message passing
 * - Process linking and monitoring
 * - Exit signal propagation
 * - Green thread integration
 *
 * Process isolation guarantees:
 * 1. Memory isolation (separate arenas)
 * 2. Fault isolation (crashes don't propagate)
 * 3. Message isolation (serialized transfer)
 * 4. Execution isolation (green threads)
 *
 * @author OverLab Group
 * @date 2026
 */

#include "ol_actor_process.h"
#include "ol_actor_arena.h"
#include "ol_green_threads.h"
#include "ol_actor_serialize.h"
#include "ol_lock_mutex.h"
#include "ol_deadlines.h"
#include "ol_actor_hashmap.h"

#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <stdatomic.h> /* v1.3.3: C11 atomics for state and exit reason */

#if defined(_WIN32)
#include <windows.h>
#define OL_GET_TID() GetCurrentThreadId()
#else
#include <unistd.h>
#include <sys/syscall.h>
#define OL_GET_TID() (pid_t) syscall(SYS_gettid)
#endif

/* ==================== Internal Constants ==================== */

/**
 * @def DEFAULT_ARENA_SIZE
 * @brief Default arena size for processes (4MB)
 */
#define DEFAULT_ARENA_SIZE (4 * 1024 * 1024) /* 4MB default arena */

/**
 * @def MAX_PROCESS_NAME
 * @brief Maximum length of process name string
 */
#define MAX_PROCESS_NAME 256

/**
 * @def MAILBOX_CAPACITY
 * @brief Default mailbox capacity (messages)
 */
#define MAILBOX_CAPACITY 1024

/**
 * @def MAX_LINKS
 * @brief Maximum number of linked processes (initial capacity)
 */
#define MAX_LINKS 256

/**
 * @def MAX_MONITORS
 * @brief Maximum number of monitoring processes (initial capacity)
 */
#define MAX_MONITORS 256

/**
 * @def PROCESS_TIMEOUT_MS
 * @brief Default timeout for process shutdown (5 seconds)
 */
#define PROCESS_TIMEOUT_MS 5000

/* ==================== Internal Structures ==================== */

/**
 * @brief Mailbox entry for process messages
 *
 * @details Messages in the mailbox are stored as serialized messages
 * with sender information and timestamp.
 */
typedef struct mailbox_entry {
    ol_serialized_msg_t* msg;   /**< Serialized message */
    ol_pid_t sender;            /**< Sender process ID */
    uint64_t timestamp;         /**< Message arrival timestamp */
    struct mailbox_entry* next; /**< Next entry in linked list */
} mailbox_entry_t;

/**
 * @brief Process link entry
 *
 * @details Represents a link to another process, either bidirectional
 * (link) or unidirectional (monitor).
 */
typedef struct process_link {
    ol_pid_t pid;    /**< Linked/monitored process ID */
    bool is_monitor; /**< true = monitor, false = bidirectional link */
    uint64_t ref;    /**< Monitor reference (0 for bidirectional links) */
} process_link_t;

/**
 * @brief Exit information for crashed/terminated processes
 *
 * @details Captures information about why a process exited,
 * used for exit notifications and supervision decisions.
 */
typedef struct exit_info {
    _Atomic ol_exit_reason_t reason; /**< Exit reason */
    void* data;                      /**< Exit data (process-specific) */
    size_t data_size;                /**< Exit data size */
    uint64_t timestamp;              /**< Exit timestamp */
} exit_info_t;

/**
 * @brief Main process structure
 *
 * @details Contains all state for a process instance. This is the
 * internal representation that backs the opaque ol_process_t.
 */
struct ol_process {
    /* Identity and state */
    ol_pid_t pid;                     /**< Unique process ID */
    char name[MAX_PROCESS_NAME];      /**< Process name (for debugging) */
    _Atomic ol_process_state_t state; /**< Current process state */
    ol_process_flags_t flags;         /**< Process configuration flags */

    /* Execution context */
    ol_gt_t* green_thread; /**< Green thread for execution */
#if defined(_WIN32)
    HANDLE driver_thread; /**< v1.3.2: OS driver thread */
#else
    pthread_t driver_thread; /**< v1.3.2: OS driver thread */
#endif
    bool driver_thread_active; /**< v1.3.2: driver-thread liveness */
    ol_process_entry_fn entry; /**< Entry function */
    void* entry_arg;           /**< Argument for entry function */

    /* Memory isolation */
    ol_arena_t* arena; /**< Private memory arena */
    size_t arena_size; /**< Arena size */

    /* Message passing */
    mailbox_entry_t* mailbox_head; /**< Mailbox linked list head */
    mailbox_entry_t* mailbox_tail; /**< Mailbox linked list tail */
    size_t mailbox_size;           /**< Number of messages in mailbox */
    ol_mutex_t mailbox_mutex;      /**< Mailbox synchronization */
    ol_cond_t mailbox_cond;        /**< Condition for message arrival */

    /* Process relationships */
    ol_process_t* parent;  /**< Parent process (supervision tree) */
    process_link_t* links; /**< Array of linked processes */
    size_t link_count;     /**< Number of links */
    size_t link_capacity;  /**< Links array capacity */

    process_link_t* monitors; /**< Array of monitoring processes */
    size_t monitor_count;     /**< Number of monitors */
    size_t monitor_capacity;  /**< Monitors array capacity */

    /* Exit handling */
    exit_info_t exit_info;           /**< Exit information */
    ol_exit_handler_fn exit_handler; /**< Exit handler callback */
    void* exit_handler_data;         /**< Data for exit handler */

    /* Synchronization */
    ol_mutex_t state_mutex; /**< Protects process state */
    ol_cond_t state_cond;   /**< Condition for state changes */

    /* Statistics */
    uint64_t create_time;     /**< Process creation timestamp */
    uint64_t start_time;      /**< Process start timestamp */
    uint64_t message_count;   /**< Total messages received */
    uint64_t send_count;      /**< Total messages sent */
    size_t peak_mailbox_size; /**< Peak mailbox usage */

    /* System information */
    uint64_t system_thread_id; /**< OS thread ID (for debugging) */
};

/* ==================== Global Process Management ==================== */

/* Global process registry (hashmap from PID to process pointer) */
static ol_hashmap_t* g_process_registry = NULL;

/* Mutex for protecting global registry */
static ol_mutex_t g_registry_mutex;

/*
 * Serializes one-time registry initialization.
 *
 * The registry is intentionally never destroyed during runtime, so this
 * atomic flag protects only initialization and publication of the registry
 * pointer and its mutex.
 */
static atomic_flag g_registry_init_lock = ATOMIC_FLAG_INIT;

/* Next PID to assign (starts from 1000 to avoid confusion with system PIDs) */
static uint64_t g_next_pid = 1000;

/* Next monitor reference ID */
static uint64_t g_next_monitor_ref = 1;

/* Process creation counter for unique names */
static uint32_t g_process_counter = 0;

/* Thread-local current process (for ol_process_self() equivalent) */
#if defined(_WIN32)
static __declspec(thread) ol_process_t* g_current_process = NULL;
#else
static __thread ol_process_t* g_current_process = NULL;
#endif

/* ==================== Internal Helper Functions ==================== */

/**
 * @brief Generate unique process ID
 *
 * @return ol_pid_t New unique process ID
 *
 * @note Thread-safe. PIDs start from 1000 and increment.
 *       Wraps around after UINT64_MAX back to 1000.
 */
static ol_pid_t ol_process_generate_pid(void) {
    ol_mutex_lock(&g_registry_mutex);
    ol_pid_t pid = g_next_pid++;

    /* Ensure we don't wrap around to system PIDs */
    if (g_next_pid < 1000) {
        g_next_pid = 1000;
    }

    ol_mutex_unlock(&g_registry_mutex);
    return pid;
}

/**
 * @brief Generate unique monitor reference
 *
 * @return uint64_t New unique monitor reference
 *
 * @note Thread-safe. References start from 1 and increment.
 */
static uint64_t ol_process_generate_monitor_ref(void) {
    uint64_t ref;
    ol_mutex_lock(&g_registry_mutex);
    ref = g_next_monitor_ref++;
    ol_mutex_unlock(&g_registry_mutex);
    return ref;
}

/**
 * @brief Initialize global process registry
 *
 * @return int OL_SUCCESS on success, OL_ERROR on failure
 *
 * @note Called automatically on first process creation.
 *       Thread-safe via double-checked locking pattern.
 */
static int ol_process_init_registry(void) {
    while (atomic_flag_test_and_set_explicit(&g_registry_init_lock,
                                             memory_order_acquire)) {
        /* Initialization is short; wait for the initializing thread. */
    }

    if (g_process_registry) {
        atomic_flag_clear_explicit(&g_registry_init_lock, memory_order_release);
        return OL_SUCCESS;
    }

    if (ol_mutex_init(&g_registry_mutex) != OL_SUCCESS) {
        atomic_flag_clear_explicit(&g_registry_init_lock, memory_order_release);
        return OL_ERROR;
    }

    ol_hashmap_t* registry = ol_hashmap_create(1024, NULL);
    if (!registry) {
        ol_mutex_destroy(&g_registry_mutex);
        atomic_flag_clear_explicit(&g_registry_init_lock, memory_order_release);
        return OL_ERROR;
    }

    /*
     * Publish the initialized registry only after its mutex and hashmap
     * are fully constructed.
     */
    g_process_registry = registry;

    atomic_flag_clear_explicit(&g_registry_init_lock, memory_order_release);

    return OL_SUCCESS;
}

/**
 * @brief Register process in global registry
 *
 * @param process Process to register
 * @return int OL_SUCCESS on success, OL_ERROR on failure
 *
 * @note Thread-safe. Fails if PID already exists (shouldn't happen).
 */
static int ol_process_register(ol_process_t* process) {
    if (!process || !g_process_registry) {
        return OL_ERROR;
    }

    ol_mutex_lock(&g_registry_mutex);

    /* Check if PID already exists (should be unique) */
    if (ol_hashmap_get(g_process_registry, &process->pid, sizeof(ol_pid_t))) {
        ol_mutex_unlock(&g_registry_mutex);
        return OL_ERROR;
    }

    /* Add to registry */
    if (!ol_hashmap_put(
            g_process_registry, &process->pid, sizeof(ol_pid_t), process)) {
        ol_mutex_unlock(&g_registry_mutex);
        return OL_ERROR;
    }

    ol_mutex_unlock(&g_registry_mutex);

    return OL_SUCCESS;
}

/**
 * @brief Unregister process from global registry
 *
 * @param process Process to unregister
 *
 * @note Thread-safe. Safe to call even if process not registered.
 */
static void ol_process_unregister(ol_process_t* process) {
    if (!process || !g_process_registry) {
        return;
    }

    ol_mutex_lock(&g_registry_mutex);
    ol_hashmap_remove(g_process_registry, &process->pid, sizeof(ol_pid_t));
    ol_mutex_unlock(&g_registry_mutex);
}

/**
 * @brief Find process by PID
 *
 * @param pid Process ID to find
 * @return ol_process_t* Found process or NULL if not found
 *
 * @note Thread-safe. Returns NULL if PID not found or registry not initialized.
 */
static ol_process_t* ol_process_find_by_pid(ol_pid_t pid) {
    if (!g_process_registry) {
        return NULL;
    }

    ol_mutex_lock(&g_registry_mutex);
    ol_process_t* process = (ol_process_t*)ol_hashmap_get(
        g_process_registry, &pid, sizeof(ol_pid_t));
    ol_mutex_unlock(&g_registry_mutex);

    return process;
}

/**
 * @brief Create default process name
 *
 * @param buffer Buffer to store name
 * @param size Buffer size
 * @param prefix Name prefix (can be NULL)
 *
 * @note Generates names like "process.1", "process.2", etc.
 *       Thread-safe for counter increment.
 */
static void
ol_process_create_default_name(char* buffer, size_t size, const char* prefix) {
    uint32_t counter;
    ol_mutex_lock(&g_registry_mutex);
    counter = ++g_process_counter;
    ol_mutex_unlock(&g_registry_mutex);

    if (prefix) {
        snprintf(buffer, size, "%s.%u", prefix, counter);
    } else {
        snprintf(buffer, size, "process.%u", counter);
    }
}

/**
 * @brief Process trampoline function (runs in green thread)
 *
 * @param arg Process instance (cast from void*)
 *
 * @details This is the entry point for process execution in green threads.
 * It sets up the execution environment and runs the main process loop.
 */
/**
 * @brief OS-thread trampoline that drives a process green thread.
 *
 * @details
 * v1.3.2: each process is created with a dedicated OS driver thread
 * that runs the process green thread to completion. This is what makes
 * ol_actor_start work without manual pumping. The driver thread
 * destroys the green thread after it reaches a terminal state, because
 * the green thread cannot safely destroy itself from its own stack.
 *
 * @param arg The process instance (`ol_process_t*`).
 * @return Always NULL.
 */
static void* ol_process_driver_thread(void* arg) {
    ol_process_t* process = (ol_process_t*)arg;
    if (!process)
        return NULL;

    ol_gt_t* gt = process->green_thread;
    if (!gt)
        return NULL;

    (void)ol_gt_run_to_completion(gt);

    /* The green thread has reached a terminal state. Destroying it
     * from the driver thread is safe; destroying it from inside the
     * green thread would free a stack that is still in use. */
    ol_gt_destroy(gt);
    process->green_thread = NULL;

    /* v1.3.2: shut down this driver thread's scheduler. Without
     * this, the per-thread stack pool caches up to 256 KB per
     * materialized green thread and LSan reports every cached
     * stack as a leak. Each driver thread is dedicated to one
     * process, so it owns its scheduler exclusively. */
    ol_gt_scheduler_shutdown();
    return NULL;
}

static void ol_process_trampoline(void* arg) {
    ol_process_t* process = (ol_process_t*)arg;
    if (!process) {
        return;
    }

    /* Set thread-local current process */
    g_current_process = process;

    /* Update process state to RUNNING */
    ol_mutex_lock(&process->state_mutex);
    atomic_store_explicit(
        &process->state, OL_PROCESS_RUNNING, memory_order_release);
    process->start_time = ol_monotonic_now_ns();
    process->system_thread_id = OL_GET_TID();
    ol_mutex_unlock(&process->state_mutex);

    /* Check for trap exit flag (affects exit signal handling) */
    bool trap_exit = (process->flags & OL_PROCESS_TRAP_EXIT) != 0;

    /* Main process loop */
    while (atomic_load_explicit(&process->state, memory_order_acquire) ==
           OL_PROCESS_RUNNING) {
        /* Check for exit signals (unless trapping exits) */
        if (!trap_exit && process->exit_info.reason != OL_EXIT_NORMAL) {
            break;
        }

        /* Execute process entry function if provided */
        if (process->entry) {
            process->entry(process, process->entry_arg);
        } else {
            /* No entry function - process just waits for messages */
            void* msg = NULL;
            size_t size = 0;
            ol_pid_t sender = 0;

            if (ol_process_recv(process, &msg, &size, &sender, 1000) == 1) {
                /* Message received - but no handler to process it */
                if (msg) {
                    free(msg);
                }
            }
        }

        /* If still running after entry function, transition to SUSPENDED */
        if (process->state == OL_PROCESS_RUNNING) {
            process->state = OL_PROCESS_SUSPENDED;
        }
    }

    /* Process is terminating - perform cleanup */
    ol_mutex_lock(&process->state_mutex);

    if (process->state == OL_PROCESS_RUNNING) {
        atomic_store_explicit(
            &process->state, OL_PROCESS_DONE, memory_order_release);
    }

    /*
     * NOTE(v1.3.2): do NOT destroy the green thread from within
     * it. The driver thread destroys it after we yield back.
     * Touching process->green_thread here would race with the driver.
     */

    /*
     * Snapshot linked PIDs while the process state lock is held.
     * Exit callbacks must never run while this lock is held because
     * callbacks may re-enter process APIs.
     */
    size_t linked_count = process->link_count;
    ol_pid_t* linked_pids = NULL;

    if (linked_count > 0 && linked_count <= SIZE_MAX / sizeof(*linked_pids)) {
        linked_pids = malloc(linked_count * sizeof(*linked_pids));

        if (linked_pids) {
            for (size_t i = 0; i < linked_count; i++) {
                linked_pids[i] = process->links[i].pid;
            }
        } else {
            linked_count = 0;
        }
    } else {
        linked_count = 0;
    }

    ol_exit_reason_t exit_reason =
        atomic_load_explicit(&process->exit_info.reason, memory_order_acquire);
    void* exit_data = process->exit_info.data;
    ol_pid_t exiting_pid = process->pid;

    /* Clear thread-local current process */
    g_current_process = NULL;

    ol_mutex_unlock(&process->state_mutex);

    /*
     * Resolve handlers and invoke callbacks outside the exiting
     * process's state lock.
     *
     * Handler and user_data are snapshotted under the target's
     * state_mutex. The callback itself runs without that mutex.
     */
    for (size_t i = 0; i < linked_count; i++) {
        ol_process_t* linked = ol_process_find_by_pid(linked_pids[i]);

        if (!linked) {
            continue;
        }

        ol_exit_handler_fn handler = NULL;
        void* handler_data = NULL;

        ol_mutex_lock(&linked->state_mutex);
        handler = linked->exit_handler;
        handler_data = linked->exit_handler_data;
        ol_mutex_unlock(&linked->state_mutex);

        if (handler) {
            handler(linked, exiting_pid, exit_reason, exit_data);

            /*
             * The public callback signature does not include handler_data.
             * Keep the snapshot to make its synchronized read explicit.
             */
            (void)handler_data;
        }
    }

    free(linked_pids);
}

/**
 * @brief Send exit signal to process
 *
 * @param process Process to signal
 * @param reason Exit reason
 * @param exit_data Exit data (can be NULL)
 * @param exit_data_size Exit data size (0 if no data)
 *
 * @note Sets exit information and transitions process to terminal state.
 *       Wakes up any waiting threads.
 */
static void ol_process_send_exit(ol_process_t* process,
                                 ol_exit_reason_t reason,
                                 void* exit_data,
                                 size_t exit_data_size) {
    if (!process)
        return;

    ol_mutex_lock(&process->state_mutex);

    /* Check if already exiting */
    if (process->state != OL_PROCESS_RUNNING &&
        process->state != OL_PROCESS_SUSPENDED) {
        ol_mutex_unlock(&process->state_mutex);
        return;
    }

    /* Set exit information */
    atomic_store_explicit(
        &process->exit_info.reason, reason, memory_order_release);
    process->exit_info.timestamp = ol_monotonic_now_ns();

    /* Copy exit data if provided */
    if (exit_data && exit_data_size > 0) {
        process->exit_info.data = malloc(exit_data_size);
        if (process->exit_info.data) {
            memcpy(process->exit_info.data, exit_data, exit_data_size);
            process->exit_info.data_size = exit_data_size;
        }
    } else {
        process->exit_info.data = NULL;
        process->exit_info.data_size = 0;
    }

    /* Update process state based on exit reason */
    switch (reason) {
    case OL_EXIT_NORMAL:
        atomic_store_explicit(
            &process->state, OL_PROCESS_DONE, memory_order_release);
        break;
    case OL_EXIT_KILL:
        atomic_store_explicit(
            &process->state, OL_PROCESS_KILLED, memory_order_release);
        break;
    default:
        atomic_store_explicit(
            &process->state, OL_PROCESS_CRASHED, memory_order_release);
        break;
    }

    /* Wake up process if it's waiting */
    ol_cond_signal(&process->state_cond);

    /* Wake up mailbox waiters */
    ol_cond_signal(&process->mailbox_cond);

    ol_mutex_unlock(&process->state_mutex);
}

/**
 * @brief Add link to process
 *
 * @param process Process to add link to
 * @param pid Linked process ID
 * @param is_monitor Whether this is a monitor link (true) or bidirectional link (false)
 * @param ref Monitor reference (0 for bidirectional links)
 * @return int OL_SUCCESS on success, OL_ERROR on failure
 *
 * @note Handles array resizing if needed. Checks for duplicate links.
 */
static int ol_process_add_link(ol_process_t* process,
                               ol_pid_t pid,
                               bool is_monitor,
                               uint64_t ref) {
    if (!process) {
        return OL_ERROR;
    }

    if (ol_mutex_lock(&process->state_mutex) != OL_SUCCESS) {
        return OL_ERROR;
    }

    int result = OL_ERROR;

    for (size_t i = 0; i < process->link_count; i++) {
        if (process->links[i].pid == pid) {
            result = OL_SUCCESS;
            goto cleanup;
        }
    }

    if (process->link_count >= process->link_capacity) {
        size_t new_capacity = process->link_capacity;

        if (new_capacity == 0) {
            new_capacity = 8;
        } else {
            if (new_capacity > SIZE_MAX / 2) {
                goto cleanup;
            }
            new_capacity *= 2;
        }

        if (new_capacity > SIZE_MAX / sizeof(process_link_t)) {
            goto cleanup;
        }

        process_link_t* new_links =
            realloc(process->links, new_capacity * sizeof(process_link_t));

        if (!new_links) {
            goto cleanup;
        }

        process->links = new_links;
        process->link_capacity = new_capacity;
    }

    process_link_t* link = &process->links[process->link_count++];
    link->pid = pid;
    link->is_monitor = is_monitor;
    link->ref = ref;

    result = OL_SUCCESS;

cleanup:
    ol_mutex_unlock(&process->state_mutex);
    return result;
}

/**
 * @brief Remove link from process
 *
 * @param process Process to remove link from
 * @param pid Process ID to unlink
 * @return int OL_SUCCESS on success, OL_ERROR on failure (not found)
 */
static int ol_process_remove_link(ol_process_t* process, ol_pid_t pid) {
    if (!process) {
        return OL_ERROR;
    }

    if (ol_mutex_lock(&process->state_mutex) != OL_SUCCESS) {
        return OL_ERROR;
    }

    int result = OL_ERROR;

    for (size_t i = 0; i < process->link_count; i++) {
        if (process->links[i].pid == pid) {
            for (size_t j = i; j < process->link_count - 1; j++) {
                process->links[j] = process->links[j + 1];
            }

            process->link_count--;
            result = OL_SUCCESS;
            break;
        }
    }

    ol_mutex_unlock(&process->state_mutex);
    return result;
}

/**
 * @brief Add monitor to process
 *
 * @param process Process being monitored
 * @param monitor_pid Monitoring process ID
 * @param ref Monitor reference (unique ID)
 * @return int OL_SUCCESS on success, OL_ERROR on failure
 *
 * @note Monitors are stored separately from bidirectional links.
 */
static int ol_process_add_monitor(ol_process_t* process,
                                  ol_pid_t monitor_pid,
                                  uint64_t ref) {
    if (!process) {
        return OL_ERROR;
    }

    if (ol_mutex_lock(&process->state_mutex) != OL_SUCCESS) {
        return OL_ERROR;
    }

    int result = OL_ERROR;

    if (process->monitor_count >= process->monitor_capacity) {
        size_t new_capacity = process->monitor_capacity;

        if (new_capacity == 0) {
            new_capacity = 8;
        } else {
            if (new_capacity > SIZE_MAX / 2) {
                goto cleanup;
            }
            new_capacity *= 2;
        }

        if (new_capacity > SIZE_MAX / sizeof(process_link_t)) {
            goto cleanup;
        }

        process_link_t* new_monitors =
            realloc(process->monitors, new_capacity * sizeof(process_link_t));

        if (!new_monitors) {
            goto cleanup;
        }

        process->monitors = new_monitors;
        process->monitor_capacity = new_capacity;
    }

    process_link_t* monitor = &process->monitors[process->monitor_count++];

    monitor->pid = monitor_pid;
    monitor->is_monitor = true;
    monitor->ref = ref;

    result = OL_SUCCESS;

cleanup:
    ol_mutex_unlock(&process->state_mutex);
    return result;
}

/**
 * @brief Remove monitor from process
 *
 * @param process Process being monitored
 * @param ref Monitor reference to remove
 * @return int OL_SUCCESS on success, OL_ERROR on failure (not found)
 */
static int ol_process_remove_monitor(ol_process_t* process, uint64_t ref) {
    if (!process) {
        return OL_ERROR;
    }

    if (ol_mutex_lock(&process->state_mutex) != OL_SUCCESS) {
        return OL_ERROR;
    }

    int result = OL_ERROR;

    for (size_t i = 0; i < process->monitor_count; i++) {
        if (process->monitors[i].ref == ref) {
            for (size_t j = i; j < process->monitor_count - 1; j++) {
                process->monitors[j] = process->monitors[j + 1];
            }

            process->monitor_count--;
            result = OL_SUCCESS;
            break;
        }
    }

    ol_mutex_unlock(&process->state_mutex);
    return result;
}

/**
 * @brief Clean up process resources
 *
 * @param process Process to clean up
 *
 * @note Called during process destruction. Frees all allocated resources.
 */
static void ol_process_cleanup(ol_process_t* process) {
    if (!process)
        return;

    /*
     * Remove the process from the registry before releasing its resources.
     * This prevents new PID lookups from discovering a process that has
     * already entered cleanup.
     */
    ol_process_unregister(process);

    /* Clear mailbox (free all messages) */
    ol_mutex_lock(&process->mailbox_mutex);
    mailbox_entry_t* entry = process->mailbox_head;
    while (entry) {
        mailbox_entry_t* next = entry->next;
        if (entry->msg) {
            ol_serialize_free(entry->msg);
        }
        free(entry);
        entry = next;
    }
    process->mailbox_head = NULL;
    process->mailbox_tail = NULL;
    process->mailbox_size = 0;
    ol_mutex_unlock(&process->mailbox_mutex);

    /* Destroy synchronization primitives */
    ol_mutex_destroy(&process->mailbox_mutex);
    ol_cond_destroy(&process->mailbox_cond);
    ol_mutex_destroy(&process->state_mutex);
    ol_cond_destroy(&process->state_cond);

    /* Free dynamic arrays */
    free(process->links);
    free(process->monitors);

    /* Free exit data if any */
    if (process->exit_info.data) {
        free(process->exit_info.data);
    }

    /* Destroy arena (if not using heap-only) */
    if (process->arena) {
        ol_arena_destroy(process->arena);
    }
}

/* ==================== Public API Implementation ==================== */

/**
 * @brief Create a new process with full isolation
 *
 * @param entry Entry function to execute
 * @param arg Argument passed to entry function
 * @param parent Parent process (NULL for root)
 * @param flags Process flags
 * @param arena_size Size of memory arena (0 for default)
 * @return ol_process_t* New process or NULL on failure
 *
 * @details Creates a fully initialized process with all necessary
 * resources. The process starts in NEW state and needs to be
 * started (via green thread) to begin execution.
 */
ol_process_t* ol_process_create(ol_process_entry_fn entry,
                                void* arg,
                                ol_process_t* parent,
                                uint32_t flags,
                                size_t arena_size) {
    /* Initialize registry if needed */
    if (ol_process_init_registry() != OL_SUCCESS) {
        return NULL;
    }

    /* Validate parameters */
    if (arena_size == 0) {
        arena_size = DEFAULT_ARENA_SIZE;
    }

    /* Allocate process structure */
    ol_process_t* process = (ol_process_t*)calloc(1, sizeof(ol_process_t));
    if (!process) {
        return NULL;
    }

    /* Generate unique PID */
    process->pid = ol_process_generate_pid();

    /* Set process name */
    ol_process_create_default_name(
        process->name, sizeof(process->name), "process");

    /* Set initial state and metadata */
    process->state = OL_PROCESS_NEW;
    process->flags = flags;
    process->create_time = ol_monotonic_now_ns();

    /* Set entry function */
    process->entry = entry;
    process->entry_arg = arg;

    /* Set parent process (for supervision tree) */
    process->parent = parent;

    /* Create memory arena (unless heap-only flag set) */
    if (!(flags & OL_PROCESS_HEAP_ONLY)) {
        process->arena = ol_arena_create(arena_size, false);
        if (!process->arena) {
            free(process);
            return NULL;
        }
        process->arena_size = arena_size;
    }

    /* Initialize mailbox synchronization */
    if (ol_mutex_init(&process->mailbox_mutex) != OL_SUCCESS) {
        if (process->arena) {
            ol_arena_destroy(process->arena);
        }
        free(process);
        return NULL;
    }

    if (ol_cond_init(&process->mailbox_cond) != OL_SUCCESS) {
        ol_mutex_destroy(&process->mailbox_mutex);
        if (process->arena) {
            ol_arena_destroy(process->arena);
        }
        free(process);
        return NULL;
    }

    /* Initialize state synchronization */
    if (ol_mutex_init(&process->state_mutex) != OL_SUCCESS) {
        ol_cond_destroy(&process->mailbox_cond);
        ol_mutex_destroy(&process->mailbox_mutex);
        if (process->arena) {
            ol_arena_destroy(process->arena);
        }
        free(process);
        return NULL;
    }

    if (ol_cond_init(&process->state_cond) != OL_SUCCESS) {
        ol_mutex_destroy(&process->state_mutex);
        ol_cond_destroy(&process->mailbox_cond);
        ol_mutex_destroy(&process->mailbox_mutex);
        if (process->arena) {
            ol_arena_destroy(process->arena);
        }
        free(process);
        return NULL;
    }

    /* Initialize arrays for links and monitors */
    process->links = NULL;
    process->link_count = 0;
    process->link_capacity = 0;

    process->monitors = NULL;
    process->monitor_count = 0;
    process->monitor_capacity = 0;

    /* Initialize exit info */
    process->exit_info.reason = OL_EXIT_NORMAL;
    process->exit_info.data = NULL;
    process->exit_info.data_size = 0;
    process->exit_info.timestamp = 0;

    /* Create green thread for execution */
    process->green_thread = ol_gt_spawn(ol_process_trampoline, process, 0);
    if (!process->green_thread) {
        ol_process_cleanup(process);
        free(process);
        return NULL;
    }

    /* Register process in global registry */
    if (ol_process_register(process) != OL_SUCCESS) {
        ol_gt_destroy(process->green_thread);
        ol_process_cleanup(process);
        free(process);
        return NULL;
    }

    /* v1.3.2: spawn a dedicated OS driver thread that runs the green
     * thread to completion. Without this, the actor main loop is never
     * scheduled and callers must pump the mailbox manually. */
#if defined(_WIN32)
    process->driver_thread =
        CreateThread(NULL,
                     0,
                     (LPTHREAD_START_ROUTINE)ol_process_driver_thread,
                     process,
                     0,
                     NULL);
    if (process->driver_thread == NULL) {
        ol_process_unregister(process);
        ol_gt_destroy(process->green_thread);
        ol_process_cleanup(process);
        free(process);
        return NULL;
    }
#else
    if (pthread_create(
            &process->driver_thread, NULL, ol_process_driver_thread, process) !=
        0) {
        ol_process_unregister(process);
        ol_gt_destroy(process->green_thread);
        ol_process_cleanup(process);
        free(process);
        return NULL;
    }
#endif
    process->driver_thread_active = true;

    return process;
}

/**
 * @brief Destroy a process and all its resources
 *
 * @param process Process to destroy
 * @param reason Exit reason to report
 *
 * @details Performs graceful shutdown with timeout. Notifies linked
 * processes and cleans up all resources.
 */
void ol_process_destroy(ol_process_t* process, ol_exit_reason_t reason) {
    if (!process)
        return;

    /* Send exit signal to process */
    ol_process_send_exit(process, reason, NULL, 0);

    /* Wait for process to terminate (with timeout) */
    ol_deadline_t deadline = ol_deadline_from_ms(PROCESS_TIMEOUT_MS);

    ol_mutex_lock(&process->state_mutex);
    while (process->state == OL_PROCESS_RUNNING ||
           process->state == OL_PROCESS_SUSPENDED) {
        if (ol_cond_wait_until(&process->state_cond,
                               &process->state_mutex,
                               deadline.when_ns) == 0) {
            break; /* Timeout */
        }
    }
    ol_mutex_unlock(&process->state_mutex);

    /* v1.3.2: wait for the driver thread to exit before freeing
     * the process structure. The green thread has reached a terminal
     * state by this point, so the join returns promptly. */
    if (process->driver_thread_active) {
#if defined(_WIN32)
        WaitForSingleObject(process->driver_thread, INFINITE);
        CloseHandle(process->driver_thread);
        process->driver_thread = NULL;
#else
        pthread_join(process->driver_thread, NULL);
#endif
        process->driver_thread_active = false;
    }

    /* Clean up resources */
    ol_process_cleanup(process);

    /* Free process structure */
    free(process);
}

/**
 * @brief Get process PID
 *
 * @param process Process instance
 * @return ol_pid_t Process ID, 0 if process is NULL
 */
ol_pid_t ol_process_pid(const ol_process_t* process) {
    return process ? process->pid : 0;
}

/**
 * @brief Get process state
 *
 * @param process Process instance
 * @return ol_process_state_t Current state
 */
ol_process_state_t ol_process_state(const ol_process_t* process) {
    if (!process)
        return OL_PROCESS_KILLED;

    ol_process_state_t state;
    ol_mutex_lock((ol_mutex_t*)&process->state_mutex);
    state = process->state;
    ol_mutex_unlock((ol_mutex_t*)&process->state_mutex);

    return state;
}

/**
 * @brief Get process exit reason
 *
 * @param process Process instance
 * @return ol_exit_reason_t Exit reason if terminated
 */
ol_exit_reason_t ol_process_exit_reason(const ol_process_t* process) {
    if (!process)
        return OL_EXIT_NOPROC;

    ol_exit_reason_t reason;
    ol_mutex_lock((ol_mutex_t*)&process->state_mutex);
    reason = process->exit_info.reason;
    ol_mutex_unlock((ol_mutex_t*)&process->state_mutex);

    return reason;
}

/**
 * @brief Link two processes (monitor each other)
 *
 * @param process1 First process
 * @param process2 Second process
 * @return int OL_SUCCESS on success, OL_ERROR on error
 *
 * @note Cannot link a process to itself.
 */
int ol_process_link(ol_process_t* process1, ol_process_t* process2) {
    if (!process1 || !process2 || process1->pid == process2->pid) {
        return OL_ERROR;
    }

    /* Acquire both locks in a stable PID order to avoid deadlock. */
    ol_process_t* first = (process1->pid < process2->pid) ? process1 : process2;
    ol_process_t* second = (first == process1) ? process2 : process1;

    if (ol_mutex_lock(&first->state_mutex) != OL_SUCCESS) {
        return OL_ERROR;
    }

    if (ol_mutex_lock(&second->state_mutex) != OL_SUCCESS) {
        ol_mutex_unlock(&first->state_mutex);
        return OL_ERROR;
    }

    int result = OL_ERROR;
    bool process1_has_link = false;
    bool process2_has_link = false;

    for (size_t i = 0; i < process1->link_count; i++) {
        if (process1->links[i].pid == process2->pid &&
            !process1->links[i].is_monitor && process1->links[i].ref == 0) {
            process1_has_link = true;
            break;
        }
    }

    for (size_t i = 0; i < process2->link_count; i++) {
        if (process2->links[i].pid == process1->pid &&
            !process2->links[i].is_monitor && process2->links[i].ref == 0) {
            process2_has_link = true;
            break;
        }
    }

    /* Idempotent only when both sides already contain the link. */
    if (process1_has_link || process2_has_link) {
        result =
            (process1_has_link && process2_has_link) ? OL_SUCCESS : OL_ERROR;
        goto cleanup;
    }

    /* Reserve process1's link capacity. */
    if (process1->link_count >= process1->link_capacity) {
        size_t new_capacity = process1->link_capacity;

        if (new_capacity == 0) {
            new_capacity = 8;
        } else {
            if (new_capacity > SIZE_MAX / 2) {
                goto cleanup;
            }
            new_capacity *= 2;
        }

        if (new_capacity > SIZE_MAX / sizeof(process_link_t)) {
            goto cleanup;
        }

        process_link_t* new_links =
            realloc(process1->links, new_capacity * sizeof(process_link_t));

        if (!new_links) {
            goto cleanup;
        }

        process1->links = new_links;
        process1->link_capacity = new_capacity;
    }

    /* Reserve process2's link capacity. */
    if (process2->link_count >= process2->link_capacity) {
        size_t new_capacity = process2->link_capacity;

        if (new_capacity == 0) {
            new_capacity = 8;
        } else {
            if (new_capacity > SIZE_MAX / 2) {
                goto cleanup;
            }
            new_capacity *= 2;
        }

        if (new_capacity > SIZE_MAX / sizeof(process_link_t)) {
            goto cleanup;
        }

        process_link_t* new_links =
            realloc(process2->links, new_capacity * sizeof(process_link_t));

        if (!new_links) {
            goto cleanup;
        }

        process2->links = new_links;
        process2->link_capacity = new_capacity;
    }

    /* Both capacities are available: commit the two-sided link. */
    process1->links[process1->link_count].pid = process2->pid;
    process1->links[process1->link_count].is_monitor = false;
    process1->links[process1->link_count].ref = 0;
    process1->link_count++;

    process2->links[process2->link_count].pid = process1->pid;
    process2->links[process2->link_count].is_monitor = false;
    process2->links[process2->link_count].ref = 0;
    process2->link_count++;

    result = OL_SUCCESS;

cleanup:
    ol_mutex_unlock(&second->state_mutex);
    ol_mutex_unlock(&first->state_mutex);
    return result;
}

ol_pid_t ol_process_monitor(ol_process_t* monitor, ol_process_t* target) {
    if (!monitor || !target || monitor->pid == target->pid) {
        return 0;
    }

    /* Acquire both locks in a stable PID order to avoid deadlock. */
    ol_process_t* first = (monitor->pid < target->pid) ? monitor : target;
    ol_process_t* second = (first == monitor) ? target : monitor;

    if (ol_mutex_lock(&first->state_mutex) != OL_SUCCESS) {
        return 0;
    }

    if (ol_mutex_lock(&second->state_mutex) != OL_SUCCESS) {
        ol_mutex_unlock(&first->state_mutex);
        return 0;
    }

    ol_pid_t result = 0;
    uint64_t ref = ol_process_generate_monitor_ref();

    /* Check the generated reference and the corresponding PID entries. */
    for (size_t i = 0; i < target->monitor_count; i++) {
        if (target->monitors[i].ref == ref) {
            goto cleanup;
        }
    }

    for (size_t i = 0; i < monitor->link_count; i++) {
        if (monitor->links[i].is_monitor && monitor->links[i].ref == ref) {
            goto cleanup;
        }
    }

    /* Reserve target's monitor array. */
    if (target->monitor_count >= target->monitor_capacity) {
        size_t new_capacity = target->monitor_capacity;

        if (new_capacity == 0) {
            new_capacity = 8;
        } else {
            if (new_capacity > SIZE_MAX / 2) {
                goto cleanup;
            }
            new_capacity *= 2;
        }

        if (new_capacity > SIZE_MAX / sizeof(process_link_t)) {
            goto cleanup;
        }

        process_link_t* new_monitors =
            realloc(target->monitors, new_capacity * sizeof(process_link_t));

        if (!new_monitors) {
            goto cleanup;
        }

        target->monitors = new_monitors;
        target->monitor_capacity = new_capacity;
    }

    /* Reserve monitor's link array. */
    if (monitor->link_count >= monitor->link_capacity) {
        size_t new_capacity = monitor->link_capacity;

        if (new_capacity == 0) {
            new_capacity = 8;
        } else {
            if (new_capacity > SIZE_MAX / 2) {
                goto cleanup;
            }
            new_capacity *= 2;
        }

        if (new_capacity > SIZE_MAX / sizeof(process_link_t)) {
            goto cleanup;
        }

        process_link_t* new_links =
            realloc(monitor->links, new_capacity * sizeof(process_link_t));

        if (!new_links) {
            goto cleanup;
        }

        monitor->links = new_links;
        monitor->link_capacity = new_capacity;
    }

    /* Both capacities are available: commit the monitor relationship. */
    target->monitors[target->monitor_count].pid = monitor->pid;
    target->monitors[target->monitor_count].is_monitor = true;
    target->monitors[target->monitor_count].ref = ref;
    target->monitor_count++;

    monitor->links[monitor->link_count].pid = target->pid;
    monitor->links[monitor->link_count].is_monitor = true;
    monitor->links[monitor->link_count].ref = ref;
    monitor->link_count++;

    result = ref;

cleanup:
    ol_mutex_unlock(&second->state_mutex);
    ol_mutex_unlock(&first->state_mutex);
    return result;
}

int ol_process_unlink(ol_process_t* process1, ol_process_t* process2) {
    if (!process1 || !process2 || process1->pid == process2->pid) {
        return OL_ERROR;
    }

    /* Acquire both locks in a stable PID order to avoid deadlock. */
    ol_process_t* first = (process1->pid < process2->pid) ? process1 : process2;
    ol_process_t* second = (first == process1) ? process2 : process1;

    if (ol_mutex_lock(&first->state_mutex) != OL_SUCCESS) {
        return OL_ERROR;
    }

    if (ol_mutex_lock(&second->state_mutex) != OL_SUCCESS) {
        ol_mutex_unlock(&first->state_mutex);
        return OL_ERROR;
    }

    int result = OL_ERROR;
    size_t process1_link_index = SIZE_MAX;
    size_t process2_link_index = SIZE_MAX;

    /* Find only ordinary bidirectional links; monitors are independent. */
    for (size_t i = 0; i < process1->link_count; i++) {
        if (process1->links[i].pid == process2->pid &&
            !process1->links[i].is_monitor && process1->links[i].ref == 0) {
            process1_link_index = i;
            break;
        }
    }

    for (size_t i = 0; i < process2->link_count; i++) {
        if (process2->links[i].pid == process1->pid &&
            !process2->links[i].is_monitor && process2->links[i].ref == 0) {
            process2_link_index = i;
            break;
        }
    }

    /*
     * Do not partially unlink if one side is missing its counterpart.
     * This preserves the bidirectional relationship invariant.
     */
    if (process1_link_index == SIZE_MAX || process2_link_index == SIZE_MAX) {
        goto cleanup;
    }

    /* Remove process1's link record. */
    for (size_t i = process1_link_index + 1; i < process1->link_count; i++) {
        process1->links[i - 1] = process1->links[i];
    }
    process1->link_count--;

    /* Remove process2's corresponding link record. */
    for (size_t i = process2_link_index + 1; i < process2->link_count; i++) {
        process2->links[i - 1] = process2->links[i];
    }
    process2->link_count--;

    result = OL_SUCCESS;

cleanup:
    ol_mutex_unlock(&second->state_mutex);
    ol_mutex_unlock(&first->state_mutex);
    return result;
}

/**
 * @brief Send a message to process
 *
 * @param process Target process
 * @param data Message data
 * @param size Message size
 * @param sender_pid Sender PID (0 for anonymous)
 * @return int OL_SUCCESS on success, OL_ERROR on error
 *
 * @details Serializes message and adds to target's mailbox.
 * Wakes up receiving process if it's waiting.
 */
int ol_process_send(ol_process_t* process,
                    const void* data,
                    size_t size,
                    ol_pid_t sender_pid) {
    if (!process || !data || size == 0) {
        return OL_ERROR;
    }

    /* Check if process can receive messages */
    ol_mutex_lock(&process->state_mutex);
    if (process->state != OL_PROCESS_RUNNING &&
        process->state != OL_PROCESS_SUSPENDED &&
        process->state != OL_PROCESS_READY) {
        ol_mutex_unlock(&process->state_mutex);
        return OL_ERROR;
    }
    ol_mutex_unlock(&process->state_mutex);

    /* Create mailbox entry */
    mailbox_entry_t* entry = (mailbox_entry_t*)malloc(sizeof(mailbox_entry_t));
    if (!entry) {
        return OL_ERROR;
    }

    /* Serialize message for inter-process transfer */
    entry->msg = ol_serialize(
        data, size, OL_SERIALIZE_BINARY, 0, sender_pid, process->pid);
    if (!entry->msg) {
        free(entry);
        return OL_ERROR;
    }

    entry->sender = sender_pid;
    entry->timestamp = ol_monotonic_now_ns();
    entry->next = NULL;

    /* Add to mailbox */
    ol_mutex_lock(&process->mailbox_mutex);

    /* Handle mailbox overflow (drop oldest message) */
    if (process->mailbox_size >= MAILBOX_CAPACITY) {
        mailbox_entry_t* oldest = process->mailbox_head;
        if (oldest) {
            process->mailbox_head = oldest->next;
            if (!process->mailbox_head) {
                process->mailbox_tail = NULL;
            }

            if (oldest->msg) {
                ol_serialize_free(oldest->msg);
            }
            free(oldest);
            process->mailbox_size--;
        }
    }

    /* Add new entry to tail of linked list */
    if (process->mailbox_tail) {
        process->mailbox_tail->next = entry;
        process->mailbox_tail = entry;
    } else {
        process->mailbox_head = process->mailbox_tail = entry;
    }

    process->mailbox_size++;
    process->message_count++;

    /* Update peak size */
    if (process->mailbox_size > process->peak_mailbox_size) {
        process->peak_mailbox_size = process->mailbox_size;
    }

    /* Signal waiting receivers */
    ol_cond_signal(&process->mailbox_cond);

    ol_mutex_unlock(&process->mailbox_mutex);

    return OL_SUCCESS;
}

/**
 * @brief Receive a message with timeout
 *
 * @param process Process to receive for
 * @param out_data Output data pointer
 * @param out_size Output size pointer
 * @param out_sender Output sender PID
 * @param timeout_ms Timeout in milliseconds
 * @return int 1 on success, 0 on timeout, -1 on error
 *
 * @details Blocks waiting for message with optional timeout.
 * Deserializes message and returns to caller.
 */
int ol_process_recv(ol_process_t* process,
                    void** out_data,
                    size_t* out_size,
                    ol_pid_t* out_sender,
                    int timeout_ms) {
    if (!process || !out_data || !out_size) {
        return OL_ERROR;
    }

    ol_deadline_t deadline = { 0 };
    if (timeout_ms > 0) {
        deadline = ol_deadline_from_ms(timeout_ms);
    } else if (timeout_ms < 0) {
        deadline.when_ns = 0; /* Infinite */
    }

    ol_mutex_lock(&process->mailbox_mutex);

    /* Wait for messages */
    while (process->mailbox_size == 0) {
        /* Check if process is still alive */
        ol_mutex_lock(&process->state_mutex);
        bool is_alive = (process->state == OL_PROCESS_RUNNING ||
                         process->state == OL_PROCESS_SUSPENDED);
        ol_mutex_unlock(&process->state_mutex);

        if (!is_alive) {
            ol_mutex_unlock(&process->mailbox_mutex);
            return -1;
        }

        /* Non-blocking mode */
        if (timeout_ms == 0) {
            ol_mutex_unlock(&process->mailbox_mutex);
            return 0;
        }

        /* Wait with timeout */
        int wait_result = ol_cond_wait_until(
            &process->mailbox_cond, &process->mailbox_mutex, deadline.when_ns);
        if (wait_result == 0) {
            /* Timeout */
            ol_mutex_unlock(&process->mailbox_mutex);
            return 0;
        } else if (wait_result < 0) {
            /* Error */
            ol_mutex_unlock(&process->mailbox_mutex);
            return -1;
        }
    }

    /* Get first message from mailbox */
    mailbox_entry_t* entry = process->mailbox_head;
    if (!entry) {
        ol_mutex_unlock(&process->mailbox_mutex);
        return 0;
    }

    /* Remove from mailbox */
    process->mailbox_head = entry->next;
    if (!process->mailbox_head) {
        process->mailbox_tail = NULL;
    }
    process->mailbox_size--;

    ol_mutex_unlock(&process->mailbox_mutex);

    /* Deserialize message */
    void* data = NULL;
    size_t size = 0;

    if (ol_deserialize(entry->msg, &data, &size) != OL_SUCCESS) {
        if (entry->msg) {
            ol_serialize_free(entry->msg);
        }
        free(entry);
        return -1;
    }

    /* Return results */
    *out_data = data;
    *out_size = size;

    if (out_sender) {
        *out_sender = entry->sender;
    }

    /* Clean up entry */
    if (entry->msg) {
        ol_serialize_free(entry->msg);
    }
    free(entry);

    return 1;
}

/**
 * @brief Set process exit handler
 *
 * @param process Process to set handler for
 * @param handler Exit handler function
 * @param user_data User data passed to handler
 */
void ol_process_set_exit_handler(ol_process_t* process,
                                 ol_exit_handler_fn handler,
                                 void* user_data) {
    if (!process)
        return;

    ol_mutex_lock(&process->state_mutex);
    process->exit_handler = handler;
    process->exit_handler_data = user_data;
    ol_mutex_unlock(&process->state_mutex);
}

/**
 * @brief Get process memory arena
 *
 * @param process Process instance
 * @return ol_arena_t* Memory arena
 */
ol_arena_t* ol_process_arena(const ol_process_t* process) {
    return process ? process->arena : NULL;
}

/**
 * @brief Get process green thread
 *
 * @param process Process instance
 * @return ol_gt_t* Green thread
 */
ol_gt_t* ol_process_green_thread(const ol_process_t* process) {
    return process ? process->green_thread : NULL;
}

/**
 * @brief Get parent process
 *
 * @param process Process instance
 * @return ol_process_t* Parent process
 */
ol_process_t* ol_process_parent(const ol_process_t* process) {
    return process ? process->parent : NULL;
}

/**
 * @brief Check if process is alive
 *
 * @param process Process instance
 * @return bool True if alive
 */
bool ol_process_is_alive(const ol_process_t* process) {
    if (!process)
        return false;

    bool alive;
    ol_mutex_lock((ol_mutex_t*)&process->state_mutex);
    alive = (process->state == OL_PROCESS_RUNNING ||
             process->state == OL_PROCESS_SUSPENDED ||
             process->state == OL_PROCESS_READY);
    ol_mutex_unlock((ol_mutex_t*)&process->state_mutex);

    return alive;
}

/**
 * @brief Crash a process with specific reason
 *
 * @param process Process to crash
 * @param reason Exit reason
 * @param exit_data Exit data
 */
void ol_process_crash(ol_process_t* process,
                      ol_exit_reason_t reason,
                      void* exit_data) {
    if (!process)
        return;

    ol_process_send_exit(process, reason, exit_data, 0);
}

/**
 * @brief Get number of linked processes
 *
 * @param process Process instance
 * @return size_t Number of linked processes
 */
size_t ol_process_link_count(const ol_process_t* process) {
    if (!process) {
        return 0;
    }

    if (ol_mutex_lock((ol_mutex_t*)&process->state_mutex) != OL_SUCCESS) {
        return 0;
    }

    size_t count = process->link_count;
    ol_mutex_unlock((ol_mutex_t*)&process->state_mutex);

    return count;
}

/**
 * @brief Get number of monitoring processes
 *
 * @param process Process instance
 * @return size_t Number of monitors
 */
size_t ol_process_monitor_count(const ol_process_t* process) {
    if (!process) {
        return 0;
    }

    if (ol_mutex_lock((ol_mutex_t*)&process->state_mutex) != OL_SUCCESS) {
        return 0;
    }

    size_t count = process->monitor_count;
    ol_mutex_unlock((ol_mutex_t*)&process->state_mutex);

    return count;
}
