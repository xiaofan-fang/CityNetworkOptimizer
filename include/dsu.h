#ifndef CW_DSU_H
#define CW_DSU_H

#include "cw_common.h"

typedef struct {
    int n;
    int *parent;
    unsigned char *rank;
    uint64_t find_calls;
    uint64_t parent_link_steps;
    uint64_t union_calls;
    uint64_t successful_unions;
} DisjointSet;

int dsu_init(DisjointSet *dsu, int n);
void dsu_free(DisjointSet *dsu);
int dsu_find(DisjointSet *dsu, int x);            /* path compression, instrumented */
int dsu_find_raw(DisjointSet *dsu, int x);        /* path compression, no counter changes */
int dsu_union(DisjointSet *dsu, int a, int b);   /* union by rank; returns 1 if merged */
int dsu_union_roots(DisjointSet *dsu, int root_a, int root_b);

#endif