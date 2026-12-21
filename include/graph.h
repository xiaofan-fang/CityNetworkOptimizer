#ifndef CW_GRAPH_H
#define CW_GRAPH_H

#include "cw_common.h"

/* Algorithm-facing graph. Edge endpoints are zero-based indices into vertices.
 * Road ids are preserved so results can be traced back to MySQL rows. */
typedef struct {
    int id;
    char code[CW_CODE_CAP];
    char name[CW_NAME_CAP];
    double x;
    double y;
} Vertex;

typedef struct {
    int id;
    int u;
    int v;
    double cost;
    char note[CW_NOTE_CAP];
} Edge;

typedef struct {
    Vertex *vertices;
    int n;
    int cap_vertices;
    Edge *edges;
    int m;
    int cap_edges;
} Graph;

typedef struct {
    int to;
    int edge_index;
    int next;
} AdjArc;

typedef struct {
    int n;
    int *head;
    AdjArc *arcs;
    int arc_count;
} AdjList;

void graph_init(Graph *g);
void graph_free(Graph *g);
int graph_add_vertex(Graph *g, int id, const char *code, const char *name, double x, double y, CwError *err);
int graph_add_edge(Graph *g, int id, int u_idx, int v_idx, double cost, const char *note, CwError *err);
int graph_find_vertex_by_id(const Graph *g, int id);
int graph_find_edge_between(const Graph *g, int u_idx, int v_idx);
int graph_validate(const Graph *g, CwError *err);

int adj_build(AdjList *adj, const Graph *g, CwError *err);
void adj_free(AdjList *adj);

/* Returns the number of connected components, or -1 on allocation failure. */
int graph_components(const Graph *g, int *labels_out);
uint64_t graph_fingerprint_u64(const Graph *g);
void graph_fingerprint_hex(const Graph *g, char out[17]);

#endif