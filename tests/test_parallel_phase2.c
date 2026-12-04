/*
 * Phase 2 regression checks for the ol_parallel pool lifecycle.
 * This file is a standalone test target.
 */
#include "ol_parallel.h"

#include <assert.h>
#include <stdatomic.h>
#include <stddef.h>

static atomic_size_t completed;

static void count_task(void *arg) {
    (void)arg;
    atomic_fetch_add_explicit(&completed, 1, memory_order_relaxed);
}

static void test_drain_and_repeated_shutdown(void) {
    const size_t task_count = 1000;
    atomic_store_explicit(&completed, 0, memory_order_relaxed);

    ol_parallel_pool_t *pool = ol_parallel_create(4);
    assert(pool != NULL);

    for (size_t i = 0; i < task_count; ++i)
        assert(ol_parallel_submit(pool, count_task, NULL) == 0);

    assert(ol_parallel_shutdown(pool, true) == 0);
    assert(atomic_load_explicit(&completed, memory_order_relaxed) == task_count);

    /* Repeated shutdown must not join worker threads twice. */
    assert(ol_parallel_shutdown(pool, true) == 0);
    assert(ol_parallel_shutdown(pool, false) == 0);
    assert(ol_parallel_submit(pool, count_task, NULL) == -2);

    /* destroy() internally calls shutdown(drain=true). */
    ol_parallel_destroy(pool);
}

static void test_destroy_without_explicit_shutdown(void) {
    atomic_store_explicit(&completed, 0, memory_order_relaxed);

    ol_parallel_pool_t *pool = ol_parallel_create(2);
    assert(pool != NULL);

    for (size_t i = 0; i < 128; ++i)
        assert(ol_parallel_submit(pool, count_task, NULL) == 0);

    ol_parallel_destroy(pool);
    assert(atomic_load_explicit(&completed, memory_order_relaxed) == 128);
}

int main(void) {
    test_drain_and_repeated_shutdown();
    test_destroy_without_explicit_shutdown();
    return 0;
}
