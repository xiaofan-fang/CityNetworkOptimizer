#ifndef CW_ALGORITHMS_H
#define CW_ALGORITHMS_H

#include "graph.h"

typedef enum {
    ALGORITHM_KRUSKAL = 1,
    ALGORITHM_PRIM = 2
} Algorithm;

typedef enum {
    STEP_INIT = 1,
    STEP_ACCEPT = 2,
    STEP_REJECT = 3,
    STEP_RELAX = 4,
    STEP_SELECT = 5,
    STEP_DISCARD = 6,
    STEP_COMPONENT_DONE = 7,
    STEP_FINISH = 8
} AlgoStepType;

const char *algorithm_name(Algorithm algorithm);
const char *algorithm_label(Algorithm algorithm);
const char *step_type_name(AlgoStepType type);
const char *step_type_label(AlgoStepType type);

typedef struct {
    int seq;
    AlgoStepType type;
    int edge_index;      /* -1 when not related to an edge */
    int vertex_index;    /* current node, -1 when not applicable */
    int u_index;
    int v_index;
    double edge_cost;
    double cumulative_cost;
    int component_no;
    int accepted_count;
    int rejected_count;
    char reason[360];
    int *comp_labels;    /* n entries, owned by this step */
    int comp_label_count;
    int *visited;        /* Prim: n entries; Kruskal: NULL */
    int visited_count;
} AlgoStep;

typedef struct {
    int order;            /* 1-based selection order */
    int edge_index;
    int u_index;
    int v_index;
    double cost;
    int component_no;     /* 1-based */
} SelectedEdge;

typedef struct {
    int component_no;
    int city_count;
    int edge_count;
    double total_cost;
} ComponentSummary;

typedef struct {
    Algorithm algorithm;
    int start_index;      /* -1 for Kruskal or empty graph */
    int n;
    int m;
    int connected;
    int component_count;
    int selected_count;
    double total_cost;
    uint64_t elapsed_ns;
    uint64_t operation_count;
    uint64_t comparison_count;
    uint64_t sort_comparisons;
    uint64_t dsu_find_calls;
    uint64_t edge_examinations;
    uint64_t heap_pushes;
    uint64_t heap_pops;
    uint64_t heap_comparisons;
    uint64_t heap_swaps;
    uint64_t adjacency_scans;
    uint64_t relax_successes;
    uint64_t key_comparisons;
    uint64_t stale_pops;
    char result_kind[16];
    char message[400];
    ComponentSummary *components;
    int *vertex_component;
    int *visit_order;     /* Prim: vertex indices in visit order (n entries) */
    SelectedEdge *selected;
    AlgoStep *steps;
    size_t step_count;
} AlgoResult;

void algo_result_init(AlgoResult *result);
void algo_result_free(AlgoResult *result);

/* Validates graph invariants first. start_index < 0 chooses vertex 0 for Prim.
 * capture_steps != 0 records replayable backend-generated steps. */
int algorithm_run(const Graph *g, Algorithm algorithm, int start_index, int capture_steps,
                  AlgoResult *result, CwError *err);

#endif