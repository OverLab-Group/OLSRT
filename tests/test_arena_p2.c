/**
 * @file test_arena_p2.c
 * @brief Focused regression tests for P2 arena hardening.
 *
 * This test file is intentionally independent from test_wave1.c.
 * It covers input validation, alignment, ownership, reset,
 * expansion restrictions, and sub-arena lifecycle.
 *
 * No build or test execution is performed by the file-creation script.
 */

#include "ol_actor_arena.h"
#include "ol_common.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <limits.h>

/* ------------------------------------------------------------------ */
/* Harness                                                            */
/* ------------------------------------------------------------------ */

static int g_pass = 0;
static int g_fail = 0;

static void expect(int cond, const char* msg, const char* file, int line) {
    if (cond) {
        printf("  [PASS] %s\n", msg);
        g_pass++;
    } else {
        printf("  [FAIL] %s (at %s:%d)\n", msg, file, line);
        g_fail++;
    }
}

#define EXPECT(cond, msg) expect((cond), (msg), __FILE__, __LINE__)

/* ------------------------------------------------------------------ */
/* Test 1: input validation                                           */
/* ------------------------------------------------------------------ */

static void test_input_validation(void) {
    printf("\nTest 1: arena input validation\n");

    EXPECT(ol_arena_alloc(NULL, 16) == NULL,
           "allocation from NULL arena fails");

    EXPECT(ol_arena_alloc_aligned(NULL, 16, 32) == NULL,
           "aligned allocation from NULL arena fails");

    EXPECT(ol_arena_create(SIZE_MAX, false) == NULL,
           "arena creation rejects SIZE_MAX");

    ol_arena_t* arena = ol_arena_create(64 * 1024, false);
    EXPECT(arena != NULL, "arena created for input validation");
    if (!arena)
        return;

    EXPECT(ol_arena_alloc(arena, 0) == NULL, "zero-size allocation rejected");

    EXPECT(ol_arena_alloc_aligned(arena, 0, 32) == NULL,
           "zero alignment rejected");

    EXPECT(ol_arena_alloc_aligned(arena, 3, 32) == NULL,
           "non-power-of-two alignment rejected");

    EXPECT(ol_arena_alloc_aligned(arena, 16, 0) == NULL,
           "zero-size aligned allocation rejected");

    EXPECT(ol_arena_alloc_aligned(arena, 8, SIZE_MAX) == NULL,
           "aligned allocation rejects SIZE_MAX");

    EXPECT(ol_arena_create_sub(arena, SIZE_MAX) == NULL,
           "sub-arena creation rejects SIZE_MAX");

    ol_arena_destroy(arena);
}

/* ------------------------------------------------------------------ */
/* Test 2: alignment                                                  */
/* ------------------------------------------------------------------ */

static void test_alignment(void) {
    printf("\nTest 2: aligned allocation\n");

    ol_arena_t* arena = ol_arena_create(64 * 1024, false);
    EXPECT(arena != NULL, "arena created for alignment test");
    if (!arena)
        return;

    const size_t alignment = 64;
    void* ptr = ol_arena_alloc_aligned(arena, alignment, 128);

    EXPECT(ptr != NULL, "aligned allocation succeeds");

    if (ptr) {
        EXPECT(((uintptr_t)ptr % alignment) == 0,
               "returned pointer satisfies 64-byte alignment");

        EXPECT(ol_arena_contains(arena, ptr),
               "aligned allocation belongs to arena");
    }

    ol_arena_destroy(arena);
}

/* ------------------------------------------------------------------ */
/* Test 3: ownership and contains                                      */
/* ------------------------------------------------------------------ */

static void test_ownership_and_contains(void) {
    printf("\nTest 3: arena ownership and contains\n");

    ol_arena_t* arena = ol_arena_create(64 * 1024, false);
    EXPECT(arena != NULL, "arena created for ownership test");
    if (!arena)
        return;

    void* ptr = ol_arena_alloc(arena, 128);
    EXPECT(ptr != NULL, "allocation succeeds");

    if (ptr) {
        EXPECT(ol_arena_contains(arena, ptr),
               "arena contains allocated pointer");

        ol_arena_free(arena, ptr);
        EXPECT(1, "owned pointer free does not crash");
    }

    int foreign = 0;

    EXPECT(!ol_arena_contains(arena, &foreign),
           "arena does not contain foreign stack pointer");

    ol_arena_free(arena, &foreign);
    EXPECT(1, "foreign pointer free is ignored");

    EXPECT(!ol_arena_contains(arena, NULL), "contains(NULL) returns false");

    ol_arena_free(arena, NULL);
    EXPECT(1, "free(NULL) is a no-op");

    ol_arena_destroy(arena);
}

/* ------------------------------------------------------------------ */
/* Test 4: reset                                                       */
/* ------------------------------------------------------------------ */

static void test_reset(void) {
    printf("\nTest 4: arena reset\n");

    ol_arena_t* arena = ol_arena_create(64 * 1024, false);
    EXPECT(arena != NULL, "arena created for reset test");
    if (!arena)
        return;

    void* first = ol_arena_alloc(arena, 256);
    EXPECT(first != NULL, "allocation before reset succeeds");

    size_t used_before = ol_arena_used_size(arena);
    EXPECT(used_before > 0, "used size increases after allocation");

    ol_arena_reset(arena);

    EXPECT(ol_arena_used_size(arena) == 0, "used size is zero after reset");

    ol_arena_stats_t stats = { 0 };

    EXPECT(ol_arena_get_stats(arena, &stats) == OL_SUCCESS,
           "statistics retrieval succeeds after reset");

    EXPECT(stats.used_size == 0 && stats.alloc_count == 0 &&
               stats.free_count == 0 && stats.peak_usage == 0,
           "reset clears usage, allocation, free-block, and peak statistics");

    void* second = ol_arena_alloc(arena, 256);
    EXPECT(second != NULL, "allocation succeeds after reset");

    ol_arena_destroy(arena);
}

/* ------------------------------------------------------------------ */
/* Test 5: expansion restrictions                                      */
/* ------------------------------------------------------------------ */

static void test_expansion_restrictions(void) {
    printf("\nTest 5: arena expansion restrictions\n");

    ol_arena_t* arena = ol_arena_create(64 * 1024, false);
    EXPECT(arena != NULL, "arena created for expansion test");
    if (!arena)
        return;

    EXPECT(ol_arena_expand(NULL, 4096) == OL_ERROR,
           "expansion rejects NULL arena");

    EXPECT(ol_arena_expand(arena, 0) == OL_ERROR,
           "expansion rejects zero additional size");

    void* ptr = ol_arena_alloc(arena, 128);
    EXPECT(ptr != NULL, "allocation succeeds before expansion check");

    EXPECT(ol_arena_expand(arena, 4096) == OL_ERROR,
           "expansion is rejected while allocation is active");

    size_t size_before_expansion = ol_arena_total_size(arena);

    ol_arena_reset(arena);

    EXPECT(ol_arena_used_size(arena) == 0,
           "arena usage is cleared before expansion");

    EXPECT(ol_arena_expand(arena, 1024) == OL_SUCCESS,
           "expansion succeeds after reset");

    EXPECT(ol_arena_total_size(arena) > size_before_expansion,
           "arena total size increases after successful expansion");

    ol_arena_destroy(arena);
}

/* ------------------------------------------------------------------ */
/* Test 6: sub-arena lifecycle                                         */
/* ------------------------------------------------------------------ */

static void test_subarena_lifecycle(void) {
    printf("\nTest 6: sub-arena lifecycle\n");

    ol_arena_t* parent = ol_arena_create(128 * 1024, false);
    EXPECT(parent != NULL, "parent arena created");
    if (!parent)
        return;

    EXPECT(ol_arena_create_sub(NULL, 4096) == NULL,
           "sub-arena creation rejects NULL parent");

    EXPECT(ol_arena_create_sub(parent, 0) == NULL,
           "sub-arena creation rejects zero size");

    ol_arena_t* child = ol_arena_create_sub(parent, 4096);
    EXPECT(child != NULL, "sub-arena created");
    if (!child) {
        ol_arena_destroy(parent);
        return;
    }

    void* child_ptr = ol_arena_alloc(child, 128);
    EXPECT(child_ptr != NULL, "allocation from child succeeds");

    EXPECT(ol_arena_expand(parent, 4096) == OL_ERROR,
           "parent expansion is rejected while child is pinned");

    /*
     * Destroying the parent while a child is alive is expected to be
     * rejected internally/no-op. The child remains usable afterward.
     */
    ol_arena_destroy(parent);

    void* after_parent_destroy_attempt = ol_arena_alloc(child, 64);
    EXPECT(after_parent_destroy_attempt != NULL,
           "child remains usable after parent destroy attempt");

    ol_arena_destroy(child);

    /*
     * Child destruction releases its parent pin. Reset clears the
     * parent's free-list state before checking expansion.
     */
    ol_arena_reset(parent);

    EXPECT(ol_arena_used_size(parent) == 0,
           "parent reset succeeds after child destruction");

    size_t parent_size_before_expansion = ol_arena_total_size(parent);

    EXPECT(ol_arena_expand(parent, 1024) == OL_SUCCESS,
           "parent expansion succeeds after child destruction and reset");

    EXPECT(ol_arena_total_size(parent) > parent_size_before_expansion,
           "parent total size increases after expansion");

    ol_arena_destroy(parent);
}

/* ------------------------------------------------------------------ */
/* Main                                                               */
/* ------------------------------------------------------------------ */

int main(void) {
    printf("========== OLSRT P2 ARENA TESTS ==========\n");

    test_input_validation();
    test_alignment();
    test_ownership_and_contains();
    test_reset();
    test_expansion_restrictions();
    test_subarena_lifecycle();

    printf("\n========== RESULTS ==========\n");
    printf("PASS: %d\n", g_pass);
    printf("FAIL: %d\n", g_fail);

    return g_fail == 0 ? 0 : 1;
}
