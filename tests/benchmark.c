#include "algorithms.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Deterministic benchmark graphs: sparse (~4n edges) and dense (near-complete).
 * Weights are integers in [1,10000] (万元), so equal weights are possible.
 * Steps are not captured here: this measures the algorithm core, not JSON/SQL. */

static uint64_t rng_state = 0x9e3779b97f4a7c15ULL;
static uint32_t rnd32(void) {
    uint64_t x = rng_state;
    x ^= x << 7; x ^= x >> 9; x ^= x << 8;
    rng_state = x;
    return (uint32_t)(x >> 16);
}
static double rnd_weight(void) { return (double)(1u + rnd32() % 10000u); }

static void init_vertices(Graph *g, int n) {
    g->n = n; g->m = 0; g->cap_vertices = n; g->cap_edges = 0;
    g->vertices = (Vertex *)calloc((size_t)n, sizeof(Vertex));
    if (!g->vertices) { fprintf(stderr, "out of memory (vertices)\n"); exit(2); }
    for (int i = 0; i < n; i++) {
        Vertex *v = &g->vertices[i]; v->id = i + 1;
        snprintf(v->code, sizeof(v->code), "B%05d", i + 1);
        snprintf(v->name, sizeof(v->name), "Bench%05d", i + 1);
        v->x = 20.0 + (double)(i % 40) * 24.0;
        v->y = 20.0 + (double)((i / 40) % 24) * 24.0;
    }
}
static void put_edge(Graph *g, int idx, int u, int v, double w) {
    Edge *e = &g->edges[idx];
    e->id = idx + 1; e->u = u < v ? u : v; e->v = u < v ? v : u; e->cost = w; e->note[0] = '\0';
}
static void make_sparse(Graph *g, int n, int m) {
    init_vertices(g, n);
    g->edges = (Edge *)malloc((size_t)m * sizeof(Edge)); g->cap_edges = m;
    if (!g->edges) { fprintf(stderr, "out of memory (edges)\n"); exit(2); }
    unsigned char *adj = (unsigned char *)calloc((size_t)n * (size_t)n, 1);
    if (!adj) { fprintf(stderr, "out of memory (adj)\n"); exit(2); }
    int cnt = 0;
    for (int i = 1; i < n; i++) { int p = (int)(rnd32() % (uint32_t)i); adj[(size_t)p * n + i] = 1; adj[(size_t)i * n + p] = 1; put_edge(g, cnt++, p, i, rnd_weight()); }
    while (cnt < m) {
        int a = (int)(rnd32() % (uint32_t)n), b = (int)(rnd32() % (uint32_t)n);
        if (a == b) continue;
        if (adj[(size_t)a * n + b]) continue;
        adj[(size_t)a * n + b] = 1; adj[(size_t)b * n + a] = 1;
        put_edge(g, cnt++, a, b, rnd_weight());
    }
    free(adj); g->m = cnt;
}
static void make_dense(Graph *g, int n) {
    int m = n * (n - 1) / 2;
    init_vertices(g, n);
    g->edges = (Edge *)malloc((size_t)m * sizeof(Edge)); g->cap_edges = m;
    if (!g->edges) { fprintf(stderr, "out of memory (edges)\n"); exit(2); }
    int cnt = 0;
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) put_edge(g, cnt++, i, j, rnd_weight());
    g->m = cnt;
}
static int cmp_u64(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}
static uint64_t median_ns(uint64_t *arr, int n) {
    uint64_t tmp[64]; for (int i = 0; i < n; i++) tmp[i] = arr[i]; qsort(tmp, (size_t)n, sizeof(uint64_t), cmp_u64); return tmp[n / 2];
}

typedef struct { const char *kind; int n; int m; } BenchCase;
int main(int argc, char **argv) {
    const char *out_path = "benchmark_raw.csv"; int repeats = 7;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_path = argv[++i];
        else if (strcmp(argv[i], "--repeats") == 0 && i + 1 < argc) repeats = atoi(argv[++i]);
        else { fprintf(stderr, "usage: %s [--out file.csv] [--repeats N]\n", argv[0]); return 2; }
    }
    if (repeats < 1 || repeats > 63) { fprintf(stderr, "repeats must be 1..63\n"); return 2; }
    FILE *fp = fopen(out_path, "wb"); if (!fp) { fprintf(stderr, "cannot open %s\n", out_path); return 2; }
    fprintf(fp, "density,n,m,repeat,first_algorithm,kruskal_ns,prim_ns,kruskal_us,prim_us,kruskal_cost,prim_cost,kruskal_selected,prim_selected,kruskal_operations,prim_operations,kruskal_comparisons,prim_comparisons\n");
    BenchCase cases[] = {
        {"sparse", 100, 400}, {"sparse", 250, 1000}, {"sparse", 500, 2000}, {"sparse", 1000, 4000}, {"sparse", 2000, 8000},
        {"dense", 40, 780}, {"dense", 80, 3160}, {"dense", 120, 7140}, {"dense", 160, 12720}, {"dense", 200, 19900}
    };
    int ncases = (int)(sizeof(cases) / sizeof(cases[0]));
    for (int ci = 0; ci < ncases; ci++) {
        Graph g = {0}; rng_state = 0x9e3779b97f4a7c15ULL + (uint64_t)ci * 0x100001b3ULL;
        if (strcmp(cases[ci].kind, "sparse") == 0) make_sparse(&g, cases[ci].n, cases[ci].m); else make_dense(&g, cases[ci].n);
        CwError err; cw_error_clear(&err);
        uint64_t *k_samples = (uint64_t *)calloc((size_t)repeats, sizeof(uint64_t));
        uint64_t *p_samples = (uint64_t *)calloc((size_t)repeats, sizeof(uint64_t));
        AlgoResult r; double kcost = 0, pcost = 0;
        if (algorithm_run(&g, ALGORITHM_KRUSKAL, -1, 0, &r, &err) != 0) { fprintf(stderr, "warmup kruskal failed: %s\n", err.message); return 3; }
        kcost = r.total_cost; algo_result_free(&r);
        if (algorithm_run(&g, ALGORITHM_PRIM, 0, 0, &r, &err) != 0) { fprintf(stderr, "warmup prim failed: %s\n", err.message); return 3; }
        pcost = r.total_cost; algo_result_free(&r);
        if (fabs(kcost - pcost) > 1e-6) { fprintf(stderr, "cost mismatch on %s n=%d: %.2f vs %.2f\n", cases[ci].kind, g.n, kcost, pcost); return 4; }
        for (int rep = 1; rep <= repeats; rep++) {
            AlgoResult kr, pr; uint64_t kns = 0, pns = 0; double kc = 0, pc = 0;
            int ksel = 0, psel = 0, kcomp = 0, pcomp = 0; uint64_t kops = 0, pops = 0, kcmp = 0, pcmp = 0;
            int first_prim = (rep % 2 == 0);
            if (!first_prim) {
                if (algorithm_run(&g, ALGORITHM_KRUSKAL, -1, 0, &kr, &err) != 0) { fprintf(stderr, "kruskal failed: %s\n", err.message); return 3; }
                kns = kr.elapsed_ns; kc = kr.total_cost; ksel = kr.selected_count; kcomp = kr.component_count; kops = kr.operation_count; kcmp = kr.comparison_count; algo_result_free(&kr);
                if (algorithm_run(&g, ALGORITHM_PRIM, 0, 0, &pr, &err) != 0) { fprintf(stderr, "prim failed: %s\n", err.message); return 3; }
                pns = pr.elapsed_ns; pc = pr.total_cost; psel = pr.selected_count; pcomp = pr.component_count; pops = pr.operation_count; pcmp = pr.comparison_count; algo_result_free(&pr);
            } else {
                if (algorithm_run(&g, ALGORITHM_PRIM, 0, 0, &pr, &err) != 0) { fprintf(stderr, "prim failed: %s\n", err.message); return 3; }
                pns = pr.elapsed_ns; pc = pr.total_cost; psel = pr.selected_count; pcomp = pr.component_count; pops = pr.operation_count; pcmp = pr.comparison_count; algo_result_free(&pr);
                if (algorithm_run(&g, ALGORITHM_KRUSKAL, -1, 0, &kr, &err) != 0) { fprintf(stderr, "kruskal failed: %s\n", err.message); return 3; }
                kns = kr.elapsed_ns; kc = kr.total_cost; ksel = kr.selected_count; kcomp = kr.component_count; kops = kr.operation_count; kcmp = kr.comparison_count; algo_result_free(&kr);
            }
            if (fabs(kc - pc) > 1e-6 || ksel != psel || ksel != g.n - 1 || kcomp != 1 || pcomp != 1) { fprintf(stderr, "cross-check failed on %s n=%d m=%d\n", cases[ci].kind, g.n, g.m); return 4; }
            k_samples[rep - 1] = kns; p_samples[rep - 1] = pns;
            fprintf(fp, "%s,%d,%d,%d,%s,%llu,%llu,%.3f,%.3f,%.2f,%.2f,%d,%d,%llu,%llu,%llu,%llu\n",
                cases[ci].kind, g.n, g.m, rep, first_prim ? "prim" : "kruskal",
                (unsigned long long)kns, (unsigned long long)pns, (double)kns / 1000.0, (double)pns / 1000.0,
                kc, pc, ksel, psel, (unsigned long long)kops, (unsigned long long)pops, (unsigned long long)kcmp, (unsigned long long)pcmp);
        }
        printf("[bench] %-6s n=%4d m=%5d  median  Kruskal=%8.3f us  Prim=%8.3f us  (repeats=%d)\n",
            cases[ci].kind, g.n, g.m, (double)median_ns(k_samples, repeats) / 1000.0, (double)median_ns(p_samples, repeats) / 1000.0, repeats);
        free(k_samples); free(p_samples); graph_free(&g); fflush(stdout);
    }
    fclose(fp);
    printf("benchmark written to %s\n", out_path);
    return 0;
}