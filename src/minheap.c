#include "minheap.h"
#include <stdlib.h>
#include <string.h>

int minheap_init(MinHeap *heap, size_t initial_cap) {
    if (!heap) return -1;
    memset(heap, 0, sizeof(*heap));
    if (initial_cap < 16) initial_cap = 16;
    heap->items = (HeapItem *)malloc(initial_cap * sizeof(HeapItem));
    if (!heap->items) return -1;
    heap->cap = initial_cap;
    return 0;
}

void minheap_free(MinHeap *heap) {
    if (!heap) return;
    free(heap->items);
    memset(heap, 0, sizeof(*heap));
}

static int item_less(MinHeap *heap, const HeapItem *a, const HeapItem *b) {
    heap->comparisons++;
    if (a->cost < b->cost) return 1;
    if (a->cost > b->cost) return 0;
    if (a->vertex != b->vertex) return a->vertex < b->vertex;
    if (a->edge_index != b->edge_index) return a->edge_index < b->edge_index;
    return a->parent < b->parent;
}

static void swap_items(MinHeap *heap, size_t i, size_t j) {
    if (i == j) return;
    HeapItem t = heap->items[i]; heap->items[i] = heap->items[j]; heap->items[j] = t;
    heap->swaps++;
}

static void sift_up(MinHeap *heap, size_t i) {
    while (i > 0) {
        size_t parent = (i - 1) / 2;
        if (!item_less(heap, &heap->items[i], &heap->items[parent])) break;
        swap_items(heap, i, parent);
        i = parent;
    }
}

static void sift_down(MinHeap *heap, size_t i) {
    for (;;) {
        size_t left = i * 2 + 1, right = left + 1, smallest = i;
        if (left < heap->size && item_less(heap, &heap->items[left], &heap->items[smallest])) smallest = left;
        if (right < heap->size && item_less(heap, &heap->items[right], &heap->items[smallest])) smallest = right;
        if (smallest == i) break;
        swap_items(heap, i, smallest);
        i = smallest;
    }
}

int minheap_push(MinHeap *heap, HeapItem item) {
    if (!heap) return -1;
    if (heap->size == heap->cap) {
        size_t new_cap = heap->cap ? heap->cap * 2 : 16;
        HeapItem *p = (HeapItem *)realloc(heap->items, new_cap * sizeof(HeapItem));
        if (!p) return -1;
        heap->items = p; heap->cap = new_cap;
    }
    heap->items[heap->size] = item;
    heap->pushes++;
    sift_up(heap, heap->size);
    heap->size++;
    return 0;
}

int minheap_pop(MinHeap *heap, HeapItem *out) {
    if (!heap || heap->size == 0) return 0;
    if (out) *out = heap->items[0];
    heap->size--;
    heap->pops++;
    if (heap->size > 0) {
        heap->items[0] = heap->items[heap->size];
        sift_down(heap, 0);
    }
    return 1;
}

const HeapItem *minheap_peek(const MinHeap *heap) {
    if (!heap || heap->size == 0) return NULL;
    return &heap->items[0];
}

int minheap_is_empty(const MinHeap *heap) { return !heap || heap->size == 0; }