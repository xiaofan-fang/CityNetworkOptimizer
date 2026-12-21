#include "dsu.h"
#include <stdlib.h>
#include <string.h>

int dsu_init(DisjointSet *dsu, int n) {
    if (!dsu || n < 0) return -1;
    memset(dsu, 0, sizeof(*dsu));
    dsu->n = n;
    if (n == 0) return 0;
    dsu->parent = (int *)malloc((size_t)n * sizeof(int));
    dsu->rank = (unsigned char *)calloc((size_t)n, sizeof(unsigned char));
    if (!dsu->parent || !dsu->rank) { dsu_free(dsu); return -1; }
    for (int i = 0; i < n; i++) dsu->parent[i] = i;
    return 0;
}

void dsu_free(DisjointSet *dsu) {
    if (!dsu) return;
    free(dsu->parent); free(dsu->rank);
    memset(dsu, 0, sizeof(*dsu));
}

int dsu_find_raw(DisjointSet *dsu, int x) {
    int root = x;
    while (dsu->parent[root] != root) root = dsu->parent[root];
    while (dsu->parent[x] != x) { int next = dsu->parent[x]; dsu->parent[x] = root; x = next; }
    return root;
}

int dsu_find(DisjointSet *dsu, int x) {
    dsu->find_calls++;
    int root = x;
    while (dsu->parent[root] != root) { root = dsu->parent[root]; dsu->parent_link_steps++; }
    while (dsu->parent[x] != x) {
        int next = dsu->parent[x];
        dsu->parent[x] = root;
        dsu->parent_link_steps++;
        x = next;
    }
    return root;
}

int dsu_union_roots(DisjointSet *dsu, int root_a, int root_b) {
    dsu->union_calls++;
    if (root_a == root_b) return 0;
    if (dsu->rank[root_a] < dsu->rank[root_b]) { int t = root_a; root_a = root_b; root_b = t; }
    dsu->parent[root_b] = root_a;
    if (dsu->rank[root_a] == dsu->rank[root_b]) dsu->rank[root_a]++;
    dsu->successful_unions++;
    return 1;
}

int dsu_union(DisjointSet *dsu, int a, int b) {
    int ra = dsu_find(dsu, a);
    int rb = dsu_find(dsu, b);
    return dsu_union_roots(dsu, ra, rb);
}