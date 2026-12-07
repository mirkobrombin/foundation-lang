#include <apr_general.h>
#include <apr_pools.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct node {
    struct node *left;
    struct node *right;
};

static int allocation_failed(int status) {
    (void)status;
    _Exit(3);
}

static struct node *tree_pairs(apr_pool_t *pool, unsigned depth) {
    if (depth == 0) {
        struct node *storage = apr_palloc(pool, sizeof(*storage));
        *storage = (struct node){NULL, NULL};
        return storage;
    }
    struct node *pending[23];
    const uint64_t pairs = UINT64_C(1) << (depth - 1);
    for (uint64_t position = 0; position < pairs; position++) {
        struct node *left = apr_palloc(pool, sizeof(*left));
        *left = (struct node){NULL, NULL};
        struct node *right = apr_palloc(pool, sizeof(*right));
        *right = (struct node){NULL, NULL};
        struct node *current = apr_palloc(pool, sizeof(*current));
        *current = (struct node){left, right};
        struct node **slot = pending + 1;
        for (uint64_t tail = position; (tail & 1) != 0; tail >>= 1) {
            struct node *parent = apr_palloc(pool, sizeof(*parent));
            *parent = (struct node){*slot, current};
            current = parent;
            slot++;
        }
        *slot = current;
    }
    return pending[depth];
}

static struct node *tree(apr_pool_t *pool, unsigned depth) {
    if (depth < 2) return tree_pairs(pool, depth);
    struct node *pending[23];
    const uint64_t groups = UINT64_C(1) << (depth - 2);
    for (uint64_t position = 0; position < groups; position++) {
        struct node *left_a = apr_palloc(pool, sizeof(*left_a));
        *left_a = (struct node){NULL, NULL};
        struct node *right_a = apr_palloc(pool, sizeof(*right_a));
        *right_a = (struct node){NULL, NULL};
        struct node *pair_a = apr_palloc(pool, sizeof(*pair_a));
        *pair_a = (struct node){left_a, right_a};
        struct node *left_b = apr_palloc(pool, sizeof(*left_b));
        *left_b = (struct node){NULL, NULL};
        struct node *right_b = apr_palloc(pool, sizeof(*right_b));
        *right_b = (struct node){NULL, NULL};
        struct node *pair_b = apr_palloc(pool, sizeof(*pair_b));
        *pair_b = (struct node){left_b, right_b};
        struct node *current = apr_palloc(pool, sizeof(*current));
        *current = (struct node){pair_a, pair_b};
        struct node **slot = pending + 2;
        for (uint64_t tail = position; (tail & 1) != 0; tail >>= 1) {
            struct node *parent = apr_palloc(pool, sizeof(*parent));
            *parent = (struct node){*slot, current};
            current = parent;
            slot++;
        }
        *slot = current;
    }
    return pending[depth];
}

static uint64_t count_tree(struct node *current) {
    if (current == NULL) return 0;
    struct node *pending[23];
    struct node **top = pending;
    uint64_t count = 0;
    for (;;) {
        count = (count & 16777215) + 1;
        struct node *left = current->left;
        if (left != NULL) {
            struct node *right = current->right;
            const uintptr_t left_branch = (uintptr_t)left->left;
            const uintptr_t right_branch = (uintptr_t)right->left;
            if ((left_branch | right_branch) == 0) {
                count = (count & 16777215) + 2;
            } else {
                *top++ = right;
                current = left;
                continue;
            }
        }
        if (top == pending) return count;
        current = *--top;
    }
}

int main(int argc, char **argv) {
    if (argc != 2) {
        return 2;
    }
    if (strcmp(argv[1], "allocation-error") == 0) {
        if (apr_initialize() != APR_SUCCESS) return 2;
        apr_pool_t *pool;
        if (apr_pool_create_unmanaged_ex(&pool, allocation_failed, NULL) != APR_SUCCESS) abort();
        (void)apr_palloc(pool, SIZE_MAX);
        return 4;
    }
    const unsigned long input = strtoul(argv[1], NULL, 10);
    if (input > 21) {
        return 2;
    }
    const unsigned minimum = 4;
    const unsigned maximum = input < minimum + 2 ? minimum + 2 : (unsigned)input;
    if (apr_initialize() != APR_SUCCESS) return 3;
    apr_pool_t *persistent, *transient;
    if (apr_pool_create_unmanaged_ex(&persistent, allocation_failed, NULL) != APR_SUCCESS ||
        apr_pool_create_unmanaged_ex(&transient, allocation_failed, NULL) != APR_SUCCESS) abort();
    const unsigned stretch = maximum + 1;
    printf("stretch tree of depth %u\t check: %llu\n", stretch,
           (unsigned long long)count_tree(tree(persistent, stretch)));
    apr_pool_clear(persistent);
    struct node *long_lived = tree(persistent, maximum);
    for (unsigned depth = minimum; depth <= maximum; depth += 2) {
        const unsigned iterations = 1u << (maximum - depth + minimum);
        uint64_t check = 0;
        for (unsigned iteration = 0; iteration < iterations; ++iteration) {
            check += count_tree(tree(transient, depth));
            apr_pool_clear(transient);
        }
        printf("%u\t trees of depth %u\t check: %llu\n", iterations, depth,
               (unsigned long long)check);
    }
    printf("long lived tree of depth %u\t check: %llu\n", maximum,
           (unsigned long long)count_tree(long_lived));
    apr_pool_destroy(transient);
    apr_pool_destroy(persistent);
    apr_terminate();
}
