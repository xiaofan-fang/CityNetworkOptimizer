#ifndef CW_MINHEAP_H
#define CW_MINHEAP_H

#include "cw_common.h"

typedef struct {
    double cost;
    int vertex;
    int parent;
    int edge_index;
} HeapItem;

typedef struct {
    HeapItem *items;
    size_t size;
    size_t cap;
    uint64_t comparisons;
    uint64_t swaps;
    uint64_t pushes;
    uint64_t pops;
} MinHeap;

int minheap_init(MinHeap *heap, size_t initial_cap);
void minheap_free(MinHeap *heap);
int minheap_push(MinHeap *heap, HeapItem item);
int minheap_pop(MinHeap *heap, HeapItem *out);
const HeapItem *minheap_peek(const MinHeap *heap);
int minheap_is_empty(const MinHeap *heap);

#endif