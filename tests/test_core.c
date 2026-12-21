#include "algorithms.h"
#include "dsu.h"
#include "minheap.h"
#include "time_util.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0, g_failures = 0;
static const char *g_current = "";
#define CHECK(cond) do { g_checks++; if (!(cond)) { g_failures++; fprintf(stderr, "FAIL [%s] %s:%d: %s\n", g_current, __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_NEAR(a,b,eps) CHECK(fabs((double)(a)-(double)(b)) <= (eps))

static int nearly(double a, double b) { return fabs(a - b) < 1e-7; }

static void make_vertex(Graph *g, const char *code, const char *name, double x, double y) {
    CwError e; cw_error_clear(&e);
    int rc = graph_add_vertex(g, g->n + 1, code, name, x, y, &e);
    if (rc != 0) { fprintf(stderr, "make_vertex: %s\n", e.message); }
}
static void make_edge(Graph *g, int u, int v, double w, const char *note) {
    CwError e; cw_error_clear(&e);
    int rc = graph_add_edge(g, g->m + 1, u, v, w, note, &e);
    if (rc != 0) { fprintf(stderr, "make_edge: %s\n", e.message); }
}
static int count_step_type(const AlgoResult *r, AlgoStepType t) {
    int c = 0; for (size_t i = 0; i < r->step_count; i++) if (r->steps[i].type == t) c++; return c;
}
static void check_steps_common(const AlgoResult *r, int n) {
    CHECK(r->step_count > 0);
    if (r->step_count == 0) return;
    CHECK(r->steps[0].seq == 1);
    CHECK(r->steps[r->step_count - 1].type == STEP_FINISH);
    for (size_t i = 0; i < r->step_count; i++) {
        const AlgoStep *s = &r->steps[i];
        CHECK(s->seq == (int)i + 1);
        CHECK(s->reason[0] != '\0');
        CHECK(s->accepted_count >= 0 && s->accepted_count <= r->selected_count);
        CHECK(s->cumulative_cost <= r->total_cost + 1e-6);
        CHECK(s->comp_label_count == n);
        if (n > 0) CHECK(s->comp_labels != NULL);
    }
    CHECK(r->steps[r->step_count - 1].cumulative_cost >= r->total_cost - 1e-6);
    CHECK(r->steps[r->step_count - 1].accepted_count == r->selected_count);
}

static void test_dsu(void) {
    g_current = "dsu";
    DisjointSet d; CHECK(dsu_init(&d, 8) == 0);
    for (int i = 0; i < 8; i++) CHECK(dsu_find(&d, i) == i);
    CHECK(dsu_union(&d, 0, 1) == 1); CHECK(dsu_union(&d, 2, 3) == 1);
    CHECK(dsu_union(&d, 1, 2) == 1); CHECK(dsu_union(&d, 0, 3) == 0);
    CHECK(dsu_find(&d, 0) == dsu_find(&d, 3)); CHECK(d.rank[dsu_find(&d, 0)] <= 2);
    CHECK(d.successful_unions == 3); CHECK(d.find_calls > 0);
    dsu_free(&d); CHECK(dsu_init(&d, 0) == 0); dsu_free(&d); CHECK(dsu_init(&d, -1) != 0);
}

static int heap_parent_order(const MinHeap *h) {
    for (size_t i = 1; i < h->size; i++) if (h->items[(i-1)/2].cost > h->items[i].cost) return 0;
    return 1;
}
static void test_heap(void) {
    g_current = "minheap";
    MinHeap h; CHECK(minheap_init(&h, 2) == 0); CHECK(minheap_is_empty(&h));
    double vals[] = {7, 3, 9, 1, 1, 5, 2};
    for (int i = 0; i < 7; i++) { HeapItem it = { vals[i], i, -1, i }; CHECK(minheap_push(&h, it) == 0); CHECK(heap_parent_order(&h)); }
    CHECK(minheap_peek(&h)->cost == 1); CHECK(h.size == 7);
    HeapItem prev = { -1, -1, -1, -1 }, cur;
    double prev_cost = -1;
    while (minheap_pop(&h, &cur)) { CHECK(cur.cost >= prev_cost); prev_cost = cur.cost; CHECK(heap_parent_order(&h)); prev = cur; }
    CHECK(prev.cost == 9); CHECK(minheap_is_empty(&h)); CHECK(minheap_pop(&h, &cur) == 0);
    CHECK(h.pushes == 7 && h.pops == 7 && h.comparisons > 0 && h.swaps > 0);
    for (int i = 0; i < 300; i++) { HeapItem it = { (double)((i * 37) % 101), (i * 13) % 17, -1, i }; CHECK(minheap_push(&h, it) == 0); }
    CHECK(heap_parent_order(&h));
    int last = -1; int count = 0;
    while (minheap_pop(&h, &cur)) { CHECK(cur.cost >= last); last = (int)cur.cost; count++; }
    CHECK(count == 300); minheap_free(&h);
}

static void test_validation(void) {
    g_current = "validation";
    Graph g; CwError e; graph_init(&g); cw_error_clear(&e);
    CHECK(graph_add_vertex(&g, 1, "", "甲", 1, 2, &e) != 0);
    CHECK(graph_add_vertex(&g, 1, "A1", "   ", 1, 2, &e) != 0);
    CHECK(graph_add_vertex(&g, 1, "A1", "甲", NAN, 2, &e) != 0);
    CHECK(graph_add_vertex(&g, 1, "A1", "甲", 1001, 2, &e) != 0);
    CHECK(graph_add_vertex(&g, 1, "A1", "甲", 100, 2, &e) == 0);
    CHECK(graph_add_vertex(&g, 2, "A1", "乙", 100, 4, &e) != 0);
    CHECK(graph_add_vertex(&g, 2, "A2", "甲", 100, 4, &e) != 0);
    CHECK(graph_add_vertex(&g, 2, "A2", "乙", 200, 4, &e) == 0);
    CHECK(graph_add_vertex(&g, 3, "A3", "丙", 300, 4, &e) == 0);
    CHECK(graph_add_edge(&g, 1, 0, 0, 5, "", &e) != 0);
    CHECK(graph_add_edge(&g, 1, 0, 1, 0, "", &e) != 0);
    CHECK(graph_add_edge(&g, 1, 0, 1, -2, "", &e) != 0);
    CHECK(graph_add_edge(&g, 1, 0, 1, INFINITY, "", &e) != 0);
    CHECK(graph_add_edge(&g, 1, 0, 1, NAN, "", &e) != 0);
    CHECK(graph_add_edge(&g, 1, 0, 1, 5, "路", &e) == 0);
    CHECK(g.edges[0].u < g.edges[0].v);
    CHECK(graph_add_edge(&g, 2, 1, 0, 7, "重复", &e) != 0);
    CHECK(graph_add_edge(&g, 2, 1, 2, 4, "路2", &e) == 0);
    CHECK(graph_validate(&g, &e) == 0);
    AdjList a; CHECK(adj_build(&a, &g, &e) == 0); CHECK(a.arc_count == 4); CHECK(a.head[0] >= 0); adj_free(&a);
    int labels[3] = {0,0,0}; CHECK(graph_components(&g, labels) == 1); CHECK(labels[0] == labels[2]);
    graph_free(&g);
}

static Graph classic_graph(void) {
    Graph g; graph_init(&g);
    make_vertex(&g,"AA","甲",100,100); make_vertex(&g,"AB","乙",200,100);
    make_vertex(&g,"AC","丙",200,200); make_vertex(&g,"AD","丁",300,200);
    make_edge(&g,0,1,1,""); make_edge(&g,0,2,4,""); make_edge(&g,1,2,2,"");
    make_edge(&g,1,3,5,""); make_edge(&g,2,3,3,"");
    return g;
}

static void test_classic(void) {
    g_current = "classic";
    Graph g = classic_graph(); AlgoResult r; CwError e;
    CHECK(algorithm_run(&g, ALGORITHM_KRUSKAL, -1, 1, &r, &e) == 0);
    CHECK(r.connected && r.component_count == 1 && r.selected_count == 3);
    CHECK(nearly(r.total_cost, 6.0)); CHECK(r.result_kind[0] != '\0');
    CHECK(r.vertex_component[0] == r.vertex_component[3]);
    CHECK(r.steps[0].type == STEP_INIT); check_steps_common(&r, 4);
    CHECK(count_step_type(&r, STEP_ACCEPT) == 3);
    CHECK(count_step_type(&r, STEP_REJECT) == 2);
    CHECK(r.steps[r.step_count - 1].cumulative_cost == 6.0);
    CHECK(r.edge_examinations == 5 && r.sort_comparisons > 0 && r.dsu_find_calls >= 10);
    CHECK(r.operation_count == r.sort_comparisons + r.dsu_find_calls + r.edge_examinations);
    double kcost = r.total_cost; algo_result_free(&r);
    for (int s = 0; s < 4; s++) {
        CHECK(algorithm_run(&g, ALGORITHM_PRIM, s, 1, &r, &e) == 0);
        CHECK(r.connected && r.selected_count == 3 && nearly(r.total_cost, kcost));
        CHECK(r.visit_order != NULL && r.visit_order[0] == s);
        check_steps_common(&r, 4);
        CHECK(count_step_type(&r, STEP_SELECT) == 1);
        CHECK(count_step_type(&r, STEP_ACCEPT) == 3);
        CHECK(r.steps[r.step_count - 1].type == STEP_FINISH);
        CHECK(r.comparison_count == r.heap_comparisons + r.key_comparisons);
        algo_result_free(&r);
    }
    CHECK(algorithm_run(&g, ALGORITHM_PRIM, 9, 0, &r, &e) != 0);
    CHECK(strstr(e.message, "起点") != NULL);
    CHECK(algorithm_run(&g, (Algorithm)99, -1, 0, &r, &e) != 0);
    graph_free(&g);
}

static void test_specials(void) {
    g_current = "specials";
    Graph g; CwError e; AlgoResult r; graph_init(&g);
    for (int a = 0; a < 2; a++) {
        Algorithm alg = a ? ALGORITHM_PRIM : ALGORITHM_KRUSKAL;
        CHECK(algorithm_run(&g, alg, -1, 1, &r, &e) == 0);
        CHECK(r.n == 0 && r.m == 0 && r.component_count == 0 && !r.connected && r.selected_count == 0);
        CHECK(strcmp(r.result_kind, "empty") == 0); CHECK(r.step_count == 2);
        check_steps_common(&r, 0); algo_result_free(&r);
    }
    make_vertex(&g,"ONLY","单城",400,300);
    for (int a = 0; a < 2; a++) {
        Algorithm alg = a ? ALGORITHM_PRIM : ALGORITHM_KRUSKAL;
        CHECK(algorithm_run(&g, alg, -1, 1, &r, &e) == 0);
        CHECK(r.n == 1 && r.connected && r.component_count == 1 && r.selected_count == 0 && r.total_cost == 0);
        CHECK(strcmp(r.result_kind, "trivial") == 0); check_steps_common(&r, 1); algo_result_free(&r);
    }
    graph_free(&g);
}

static void test_disconnected_and_ties(void) {
    g_current = "disconnected-ties";
    Graph g; graph_init(&g); CwError e; AlgoResult r;
    make_vertex(&g,"AA","甲",100,100); make_vertex(&g,"AB","乙",200,100); make_vertex(&g,"AC","丙",300,100);
    make_vertex(&g,"AD","丁",500,100); make_vertex(&g,"AE","戊",600,100);
    make_edge(&g,0,1,1,""); make_edge(&g,1,2,2,""); make_edge(&g,0,2,3,""); make_edge(&g,3,4,5,"");
    CHECK(algorithm_run(&g, ALGORITHM_KRUSKAL, -1, 1, &r, &e) == 0);
    CHECK(!r.connected && r.component_count == 2 && r.selected_count == 3 && nearly(r.total_cost, 8.0));
    CHECK(strstr(r.message, "不存在覆盖全部城市的单棵最小生成树") != NULL);
    CHECK(strcmp(r.result_kind, "msf") == 0); check_steps_common(&r, 5);
    CHECK(r.components && r.components[0].city_count == 3 && r.components[0].edge_count == 2 && nearly(r.components[0].total_cost, 3.0));
    CHECK(r.components[1].city_count == 2 && r.components[1].edge_count == 1 && nearly(r.components[1].total_cost, 5.0));
    algo_result_free(&r);
    CHECK(algorithm_run(&g, ALGORITHM_PRIM, 4, 1, &r, &e) == 0);
    CHECK(!r.connected && r.component_count == 2 && r.selected_count == 3 && nearly(r.total_cost, 8.0));
    CHECK(strstr(r.message, "不存在覆盖全部城市的单棵最小生成树") != NULL);
    CHECK(r.visit_order[0] == 4); check_steps_common(&r, 5);
    CHECK(count_step_type(&r, STEP_COMPONENT_DONE) == 2);
    CHECK(r.steps[r.step_count - 1].visited_count == 5);
    algo_result_free(&r); graph_free(&g);

    Graph k4; graph_init(&k4);
    for (int i = 0; i < 4; i++) { char c[4], n[8]; snprintf(c,sizeof(c),"V%d",i); snprintf(n,sizeof(n),"城%d",i); make_vertex(&k4,c,n,100+i*100,200); }
    for (int i = 0; i < 4; i++) for (int j = i+1; j < 4; j++) make_edge(&k4,i,j,1,"等权");
    CHECK(algorithm_run(&k4, ALGORITHM_KRUSKAL, -1, 1, &r, &e) == 0);
    CHECK(nearly(r.total_cost, 3.0) && r.selected_count == 3); check_steps_common(&r, 4);
    algo_result_free(&r);
    CHECK(algorithm_run(&k4, ALGORITHM_PRIM, 3, 1, &r, &e) == 0);
    CHECK(nearly(r.total_cost, 3.0) && r.selected_count == 3); check_steps_common(&r, 4);
    CHECK(r.visit_order[0] == 3); algo_result_free(&r); graph_free(&k4);

    Graph iso; graph_init(&iso); make_vertex(&iso,"I0","孤0",100,100); make_vertex(&iso,"I1","孤1",200,100); make_vertex(&iso,"I2","孤2",300,100); make_vertex(&iso,"I3","孤3",400,100);
    make_edge(&iso,0,1,9,"");
    CHECK(algorithm_run(&iso, ALGORITHM_PRIM, 2, 1, &r, &e) == 0);
    CHECK(!r.connected && r.component_count == 3 && r.selected_count == 1 && nearly(r.total_cost, 9.0)); check_steps_common(&r, 4); algo_result_free(&r); graph_free(&iso);
}

static uint64_t g_rng = 88172645463325252ULL;
static uint32_t rnd32(void) { g_rng ^= g_rng << 7; g_rng ^= g_rng >> 9; return (uint32_t)g_rng; }
static int rndn(int n) { return (int)(rnd32() % (uint32_t)n); }

typedef struct { int n; int *parent; } TmpDsu;
static int td_find(TmpDsu *d, int x) { while (d->parent[x] != x) { d->parent[x] = d->parent[d->parent[x]]; x = d->parent[x]; } return x; }

static void check_solution_structure(const Graph *g, const AlgoResult *r) {
    CHECK(r->n == g->n && r->m == g->m);
    CHECK(r->selected_count == g->n - r->component_count);
    TmpDsu d; d.n = g->n; d.parent = (int *)malloc((size_t)(g->n > 0 ? g->n : 1) * sizeof(int));
    for (int i = 0; i < g->n; i++) d.parent[i] = i;
    double sum = 0.0; int *per_comp = (int *)calloc((size_t)(r->component_count > 0 ? r->component_count : 1), sizeof(int));
    for (int i = 0; i < r->selected_count; i++) {
        const SelectedEdge *se = &r->selected[i]; CHECK(se->u_index >= 0 && se->u_index < g->n && se->v_index >= 0 && se->v_index < g->n);
        CHECK(td_find(&d, se->u_index) != td_find(&d, se->v_index));
        d.parent[td_find(&d, se->u_index)] = td_find(&d, se->v_index);
        sum += se->cost;
        CHECK(r->vertex_component[se->u_index] == r->vertex_component[se->v_index]);
        CHECK(se->component_no == r->vertex_component[se->u_index]);
        per_comp[se->component_no - 1]++;
    }
    CHECK(nearly(sum, r->total_cost));
    for (int c = 0; c < r->component_count; c++) {
        int count = 0; for (int i = 0; i < g->n; i++) if (r->vertex_component[i] == c + 1) count++;
        CHECK(per_comp[c] == count - 1);
        int first = -1; for (int i = 0; i < g->n; i++) if (r->vertex_component[i] == c + 1) { if (first < 0) first = i; CHECK(td_find(&d, i) == td_find(&d, first)); }
    }
    free(per_comp); free(d.parent);
}

static double brute_force_mst(const Graph *g, int comp_count) {
    int m = g->m; double best = INFINITY; unsigned long long total = 1ULL << m; int need = g->n - comp_count;
    for (unsigned long long mask = 0; mask < total; mask++) {
        { unsigned long long x = mask; int pc = 0; while (x) { x &= x - 1; pc++; } if (pc != need) continue; }
        TmpDsu d; d.parent = (int *)malloc((size_t)g->n * sizeof(int)); for (int i = 0; i < g->n; i++) d.parent[i] = i;
        double cost = 0.0; int ok = 1;
        for (int i = 0; i < m; i++) if (mask & (1ULL << i)) {
            int a = td_find(&d, g->edges[i].u), b = td_find(&d, g->edges[i].v);
            if (a == b) { ok = 0; break; } d.parent[a] = b; cost += g->edges[i].cost;
        }
        free(d.parent);
        if (ok && cost < best) best = cost;
    }
    return best;
}

static void test_random_cross_validation(void) {
    g_current = "random-cross-validation";
    int connected_cases = 0, disconnected_cases = 0, brute_cases = 0;
    for (int iter = 0; iter < 90; iter++) {
        Graph g; graph_init(&g);
        int n = 2 + rndn(9);
        for (int i = 0; i < n; i++) { char c[16], nm[32]; snprintf(c,sizeof(c),"R%02d",i); snprintf(nm,sizeof(nm),"节点%d",i); make_vertex(&g,c,nm,20.0 + i * 30.0, 40.0 + (i % 5) * 40.0); }
        int connected_target = (iter % 3 != 0);
        int tree_edges = connected_target ? n - 1 : 0;
        int max_extra = (n * (n - 1)) / 2 - tree_edges;
        int extra = rndn((unsigned)max_extra + 1); if (extra > 16) extra = 16;
        /* random spanning tree for connected cases */
        for (int i = 1; i < n && connected_target; i++) {
            int p = rndn(i); make_edge(&g, p, i, (double)(1 + rndn(20)), "随机树边");
        }
        int tries = 0; int target_m = g.m + extra;
        while (g.m < target_m && tries < 2000) { int a = rndn(n), b = rndn(n); tries++; if (a == b || graph_find_edge_between(&g, a, b) >= 0) continue; double w = (double)(1 + rndn(12)); char note[16]; snprintf(note,sizeof(note),"tie-%d",iter%3); make_edge(&g, a, b, w, note); }
        if (!connected_target) { /* may still end up connected by chance: that's okay, both must agree */ }
        AlgoResult kr, pr; CwError e;
        int ok1 = algorithm_run(&g, ALGORITHM_KRUSKAL, -1, 1, &kr, &e);
        if (ok1 != 0) { fprintf(stderr, "random K fail: %s\n", e.message); g_failures++; }
        int ok2 = algorithm_run(&g, ALGORITHM_PRIM, rndn(n), 1, &pr, &e);
        if (ok2 != 0) { fprintf(stderr, "random P fail: %s\n", e.message); g_failures++; }
        CHECK(ok1 == 0 && ok2 == 0);
        if (ok1 == 0 && ok2 == 0) {
            CHECK(kr.component_count == pr.component_count);
            CHECK(kr.connected == pr.connected);
            CHECK(kr.selected_count == pr.selected_count);
            CHECK(nearly(kr.total_cost, pr.total_cost));
            check_solution_structure(&g, &kr); check_solution_structure(&g, &pr);
            check_steps_common(&kr, n); check_steps_common(&pr, n);
            CHECK(kr.steps[kr.step_count-1].accepted_count == kr.selected_count);
            if (kr.component_count == 1) connected_cases++; else disconnected_cases++;
            if (n <= 7 && g.m <= 15) { double bf = brute_force_mst(&g, kr.component_count); CHECK(nearly(bf, kr.total_cost)); CHECK(nearly(bf, pr.total_cost)); brute_cases++; }
        }
        algo_result_free(&kr); algo_result_free(&pr); graph_free(&g);
    }
    printf("  random coverage: connected=%d disconnected=%d brute_checked=%d\n", connected_cases, disconnected_cases, brute_cases);
    CHECK(connected_cases > 10 && disconnected_cases > 5 && brute_cases > 3);
}

static void test_snapshot_independence(void) {
    g_current = "snapshot-independence";
    Graph g = classic_graph(); AlgoResult oldr, newr; CwError e;
    CHECK(algorithm_run(&g, ALGORITHM_KRUSKAL, -1, 1, &oldr, &e) == 0);
    double oldcost = oldr.total_cost; int oldn = oldr.n; int oldsteps = (int)oldr.step_count;
    char oldhash[17]; graph_fingerprint_hex(&g, oldhash);
    make_vertex(&g,"AE","新节点",500,300); make_vertex(&g,"AF","新节点2",600,300);
    make_edge(&g,3,4,0.5,"新边"); make_edge(&g,2,4,0.7,"新边2"); make_edge(&g,4,5,0.8,"新边3");
    CHECK(algorithm_run(&g, ALGORITHM_KRUSKAL, -1, 1, &newr, &e) == 0);
    CHECK(newr.n == 6 && newr.total_cost < oldcost);
    CHECK(oldr.n == oldn && nearly(oldr.total_cost, oldcost) && oldr.step_count == (size_t)oldsteps);
    CHECK(oldr.selected[0].u_index >= 0);
    char newhash[17]; graph_fingerprint_hex(&g, newhash); CHECK(strcmp(oldhash, newhash) != 0);
    algo_result_free(&oldr); algo_result_free(&newr); graph_free(&g);
}

int main(void) {
    uint64_t t0 = cw_now_ns();
    test_dsu(); test_heap(); test_validation(); test_classic(); test_specials(); test_disconnected_and_ties(); test_random_cross_validation(); test_snapshot_independence();
    double ms = (double)(cw_now_ns() - t0) / 1e6;
    printf("CITYWIRE C CORE TESTS: %s (%d checks, %d failures, %.3f ms)\n", g_failures == 0 ? "PASS" : "FAIL", g_checks, g_failures, ms);
    if (g_failures == 0) printf("  covered: DSU, min-heap, graph validation, adjacency, components, classic MST, empty/single/disconnected/equal-weight, random cross-validation, snapshot independence\n");
    return g_failures == 0 ? 0 : 1;
}