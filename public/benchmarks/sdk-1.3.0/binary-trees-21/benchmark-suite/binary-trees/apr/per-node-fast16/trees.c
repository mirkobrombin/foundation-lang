#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct node {
    struct node *left;
    struct node *right;
};

struct block {
    struct block *next;
};

struct arena {
    struct block *head;
    struct block *active;
    uint8_t *next;
    uint8_t *end;
#ifdef COUNT_NODES
    uint64_t allocations;
#endif
};

enum { block_bytes = 32768 };

static void activate(struct arena *pool, struct block *block) {
    pool->active = block;
    pool->next = (uint8_t *)(block + 1);
    pool->end = pool->next + block_bytes;
}

static struct block *new_block(size_t size) {
    if (size > PTRDIFF_MAX) _Exit(3);
    struct block *block = malloc(size);
    if (!block) _Exit(3);
    block->next = NULL;
    return block;
}

static void grow_arena(struct arena *pool) {
    if (!pool->active) {
        pool->head = new_block(sizeof(struct block) + block_bytes);
        activate(pool, pool->head);
        return;
    }
    struct block *block = pool->active->next;
    if (!block) {
        block = new_block(sizeof(struct block) + block_bytes);
        pool->active->next = block;
    }
    activate(pool, block);
}

static struct node *allocate_node(struct arena *pool) {
#ifdef COUNT_NODES
    pool->allocations++;
#endif
    if (pool->next == pool->end) grow_arena(pool);
    struct node *node = (struct node *)pool->next;
    pool->next += sizeof(*node);
    return node;
}

static struct node *take_node(uint8_t **cursor) {
    struct node *node = (struct node *)*cursor;
    *cursor += sizeof(*node);
    return node;
}

static void clear_pool(struct arena *pool) {
    if (pool->head) activate(pool, pool->head);
}

static void destroy_pool(struct arena *pool) {
    struct block *block = pool->head;
    while (block) {
        struct block *next = block->next;
        free(block);
        block = next;
    }
}

static struct node *tree_pairs(struct arena *pool, unsigned depth, struct node **pending) {
    if (depth == 0) {
        struct node *storage = allocate_node(pool);
        *storage = (struct node){NULL, NULL};
        return storage;
    }
    const uint64_t pairs = UINT64_C(1) << (depth - 1);
    for (uint64_t position = 0; position < pairs; position++) {
        struct node *left = allocate_node(pool);
        *left = (struct node){NULL, NULL};
        struct node *right = allocate_node(pool);
        *right = (struct node){NULL, NULL};
        struct node *current = allocate_node(pool);
        *current = (struct node){left, right};
        struct node **slot = pending + 1;
        for (uint64_t tail = position; (tail & 1) != 0; tail >>= 1) {
            struct node *parent = allocate_node(pool);
            *parent = (struct node){*slot, current};
            current = parent;
            slot++;
        }
        *slot = current;
    }
    return pending[depth];
}

static struct node *tree_four(struct arena *pool, unsigned depth, struct node **pending) {
    if (depth < 2) return tree_pairs(pool, depth, pending);
    const uint64_t groups = UINT64_C(1) << (depth - 2);
    for (uint64_t position = 0; position < groups; position++) {
        struct node *current;
        uint8_t *cursor = pool->next;
        if (cursor && (size_t)(pool->end - cursor) >= 7 * sizeof(struct node)) {
            struct node *left_a = take_node(&cursor);
            *left_a = (struct node){NULL, NULL};
            struct node *right_a = take_node(&cursor);
            *right_a = (struct node){NULL, NULL};
            struct node *pair_a = take_node(&cursor);
            *pair_a = (struct node){left_a, right_a};
            struct node *left_b = take_node(&cursor);
            *left_b = (struct node){NULL, NULL};
            struct node *right_b = take_node(&cursor);
            *right_b = (struct node){NULL, NULL};
            struct node *pair_b = take_node(&cursor);
            *pair_b = (struct node){left_b, right_b};
            struct node *result = take_node(&cursor);
            *result = (struct node){pair_a, pair_b};
#ifdef COUNT_NODES
            pool->allocations += 7;
#endif
            pool->next = cursor;
            current = result;
        } else {
            struct node *left_a = allocate_node(pool);
            *left_a = (struct node){NULL, NULL};
            struct node *right_a = allocate_node(pool);
            *right_a = (struct node){NULL, NULL};
            struct node *pair_a = allocate_node(pool);
            *pair_a = (struct node){left_a, right_a};
            struct node *left_b = allocate_node(pool);
            *left_b = (struct node){NULL, NULL};
            struct node *right_b = allocate_node(pool);
            *right_b = (struct node){NULL, NULL};
            struct node *pair_b = allocate_node(pool);
            *pair_b = (struct node){left_b, right_b};
            struct node *result = allocate_node(pool);
            *result = (struct node){pair_a, pair_b};
            current = result;
        }
        struct node **slot = pending + 2;
        for (uint64_t tail = position; (tail & 1) != 0; tail >>= 1) {
            struct node *parent = allocate_node(pool);
            *parent = (struct node){*slot, current};
            current = parent;
            slot++;
        }
        *slot = current;
    }
    return pending[depth];
}

static struct node *tree(struct arena *pool, unsigned depth, struct node **pending) {
    if (depth < 4) return tree_four(pool, depth, pending);
    const uint64_t groups = UINT64_C(1) << (depth - 4);
    for (uint64_t position = 0; position < groups; position++) {
        struct node *current;
        uint8_t *cursor = pool->next;
        if (cursor && (size_t)(pool->end - cursor) >= 31 * sizeof(struct node)) {
            struct node *node0 = take_node(&cursor);
            *node0 = (struct node){NULL, NULL};
            struct node *node1 = take_node(&cursor);
            *node1 = (struct node){NULL, NULL};
            struct node *node2 = take_node(&cursor);
            *node2 = (struct node){node0, node1};
            struct node *node3 = take_node(&cursor);
            *node3 = (struct node){NULL, NULL};
            struct node *node4 = take_node(&cursor);
            *node4 = (struct node){NULL, NULL};
            struct node *node5 = take_node(&cursor);
            *node5 = (struct node){node3, node4};
            struct node *node6 = take_node(&cursor);
            *node6 = (struct node){node2, node5};
            struct node *node7 = take_node(&cursor);
            *node7 = (struct node){NULL, NULL};
            struct node *node8 = take_node(&cursor);
            *node8 = (struct node){NULL, NULL};
            struct node *node9 = take_node(&cursor);
            *node9 = (struct node){node7, node8};
            struct node *node10 = take_node(&cursor);
            *node10 = (struct node){NULL, NULL};
            struct node *node11 = take_node(&cursor);
            *node11 = (struct node){NULL, NULL};
            struct node *node12 = take_node(&cursor);
            *node12 = (struct node){node10, node11};
            struct node *node13 = take_node(&cursor);
            *node13 = (struct node){node9, node12};
            struct node *node14 = take_node(&cursor);
            *node14 = (struct node){node6, node13};
            struct node *node15 = take_node(&cursor);
            *node15 = (struct node){NULL, NULL};
            struct node *node16 = take_node(&cursor);
            *node16 = (struct node){NULL, NULL};
            struct node *node17 = take_node(&cursor);
            *node17 = (struct node){node15, node16};
            struct node *node18 = take_node(&cursor);
            *node18 = (struct node){NULL, NULL};
            struct node *node19 = take_node(&cursor);
            *node19 = (struct node){NULL, NULL};
            struct node *node20 = take_node(&cursor);
            *node20 = (struct node){node18, node19};
            struct node *node21 = take_node(&cursor);
            *node21 = (struct node){node17, node20};
            struct node *node22 = take_node(&cursor);
            *node22 = (struct node){NULL, NULL};
            struct node *node23 = take_node(&cursor);
            *node23 = (struct node){NULL, NULL};
            struct node *node24 = take_node(&cursor);
            *node24 = (struct node){node22, node23};
            struct node *node25 = take_node(&cursor);
            *node25 = (struct node){NULL, NULL};
            struct node *node26 = take_node(&cursor);
            *node26 = (struct node){NULL, NULL};
            struct node *node27 = take_node(&cursor);
            *node27 = (struct node){node25, node26};
            struct node *node28 = take_node(&cursor);
            *node28 = (struct node){node24, node27};
            struct node *node29 = take_node(&cursor);
            *node29 = (struct node){node21, node28};
            struct node *node30 = take_node(&cursor);
            *node30 = (struct node){node14, node29};
            #ifdef COUNT_NODES
            pool->allocations += 31;
            #endif
            pool->next = cursor;
            current = node30;
        } else {
            struct node *node0 = allocate_node(pool);
            *node0 = (struct node){NULL, NULL};
            struct node *node1 = allocate_node(pool);
            *node1 = (struct node){NULL, NULL};
            struct node *node2 = allocate_node(pool);
            *node2 = (struct node){node0, node1};
            struct node *node3 = allocate_node(pool);
            *node3 = (struct node){NULL, NULL};
            struct node *node4 = allocate_node(pool);
            *node4 = (struct node){NULL, NULL};
            struct node *node5 = allocate_node(pool);
            *node5 = (struct node){node3, node4};
            struct node *node6 = allocate_node(pool);
            *node6 = (struct node){node2, node5};
            struct node *node7 = allocate_node(pool);
            *node7 = (struct node){NULL, NULL};
            struct node *node8 = allocate_node(pool);
            *node8 = (struct node){NULL, NULL};
            struct node *node9 = allocate_node(pool);
            *node9 = (struct node){node7, node8};
            struct node *node10 = allocate_node(pool);
            *node10 = (struct node){NULL, NULL};
            struct node *node11 = allocate_node(pool);
            *node11 = (struct node){NULL, NULL};
            struct node *node12 = allocate_node(pool);
            *node12 = (struct node){node10, node11};
            struct node *node13 = allocate_node(pool);
            *node13 = (struct node){node9, node12};
            struct node *node14 = allocate_node(pool);
            *node14 = (struct node){node6, node13};
            struct node *node15 = allocate_node(pool);
            *node15 = (struct node){NULL, NULL};
            struct node *node16 = allocate_node(pool);
            *node16 = (struct node){NULL, NULL};
            struct node *node17 = allocate_node(pool);
            *node17 = (struct node){node15, node16};
            struct node *node18 = allocate_node(pool);
            *node18 = (struct node){NULL, NULL};
            struct node *node19 = allocate_node(pool);
            *node19 = (struct node){NULL, NULL};
            struct node *node20 = allocate_node(pool);
            *node20 = (struct node){node18, node19};
            struct node *node21 = allocate_node(pool);
            *node21 = (struct node){node17, node20};
            struct node *node22 = allocate_node(pool);
            *node22 = (struct node){NULL, NULL};
            struct node *node23 = allocate_node(pool);
            *node23 = (struct node){NULL, NULL};
            struct node *node24 = allocate_node(pool);
            *node24 = (struct node){node22, node23};
            struct node *node25 = allocate_node(pool);
            *node25 = (struct node){NULL, NULL};
            struct node *node26 = allocate_node(pool);
            *node26 = (struct node){NULL, NULL};
            struct node *node27 = allocate_node(pool);
            *node27 = (struct node){node25, node26};
            struct node *node28 = allocate_node(pool);
            *node28 = (struct node){node24, node27};
            struct node *node29 = allocate_node(pool);
            *node29 = (struct node){node21, node28};
            struct node *node30 = allocate_node(pool);
            *node30 = (struct node){node14, node29};
            current = node30;
        }
        struct node **slot = pending + 4;
        for (uint64_t tail = position; (tail & 1) != 0; tail >>= 1) {
            struct node *parent = allocate_node(pool);
            *parent = (struct node){*slot, current};
            current = parent;
            slot++;
        }
        *slot = current;
    }
    return pending[depth];
}

static uint64_t count_tree(struct node *current, struct node **pending) {
    if (current == NULL) return 0;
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
    struct node *pending[23];
    if (argc != 2) {
        return 2;
    }
    if (strcmp(argv[1], "allocation-error") == 0) {
        free(new_block(SIZE_MAX));
        return 4;
    }
    const unsigned long input = strtoul(argv[1], NULL, 10);
    if (input > 21) {
        return 2;
    }
    const unsigned minimum = 4;
    const unsigned maximum = input < minimum + 2 ? minimum + 2 : (unsigned)input;
    struct arena durable = {0}, temporary = {0};
    struct arena *persistent = &durable, *transient = &temporary;
    const unsigned stretch = maximum + 1;
    printf("stretch tree of depth %u\t check: %llu\n", stretch,
           (unsigned long long)count_tree(tree(persistent, stretch, pending), pending));
    clear_pool(persistent);
    struct node *long_lived = tree(persistent, maximum, pending);
    for (unsigned depth = minimum; depth <= maximum; depth += 2) {
        const unsigned iterations = 1u << (maximum - depth + minimum);
        uint64_t check = 0;
        for (unsigned iteration = 0; iteration < iterations; ++iteration) {
            check += count_tree(tree(transient, depth, pending), pending);
            clear_pool(transient);
        }
        printf("%u\t trees of depth %u\t check: %llu\n", iterations, depth,
               (unsigned long long)check);
    }
    printf("long lived tree of depth %u\t check: %llu\n", maximum,
           (unsigned long long)count_tree(long_lived, pending));
#ifdef COUNT_NODES
    printf("%llu\n", (unsigned long long)(durable.allocations + temporary.allocations));
#endif
    destroy_pool(transient);
    destroy_pool(persistent);
}
