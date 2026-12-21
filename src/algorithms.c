#include "algorithms.h"
#include "dsu.h"
#include "minheap.h"
#include "time_util.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *algorithm_name(Algorithm a) { return a == ALGORITHM_PRIM ? "prim" : "kruskal"; }
const char *algorithm_label(Algorithm a) { return a == ALGORITHM_PRIM ? "Prim（邻接表 + 小顶堆）" : "Kruskal（边排序 + 并查集）"; }
const char *step_type_name(AlgoStepType t) {
    switch (t) {
        case STEP_INIT: return "init"; case STEP_ACCEPT: return "accept";
        case STEP_REJECT: return "reject"; case STEP_RELAX: return "relax";
        case STEP_SELECT: return "select"; case STEP_DISCARD: return "discard";
        case STEP_COMPONENT_DONE: return "component_done"; case STEP_FINISH: return "finish";
        default: return "unknown";
    }
}
const char *step_type_label(AlgoStepType t) {
    switch (t) {
        case STEP_INIT: return "初始化"; case STEP_ACCEPT: return "接纳";
        case STEP_REJECT: return "拒绝"; case STEP_RELAX: return "松弛候选";
        case STEP_SELECT: return "选择节点"; case STEP_DISCARD: return "惰性删除";
        case STEP_COMPONENT_DONE: return "分量完成"; case STEP_FINISH: return "完成";
        default: return "未知";
    }
}

void algo_result_init(AlgoResult *result) { if (result) memset(result, 0, sizeof(*result)); }

void algo_result_free(AlgoResult *result) {
    if (!result) return;
    free(result->components);
    free(result->vertex_component);
    free(result->visit_order);
    free(result->selected);
    for (size_t i = 0; i < result->step_count; i++) { free(result->steps[i].comp_labels); free(result->steps[i].visited); }
    free(result->steps);
    memset(result, 0, sizeof(*result));
}

typedef struct {
    AlgoStep *steps;
    size_t count, cap;
    int n;
    int capture;
} StepRecorder;

static void rec_init(StepRecorder *r, int n, int capture) { memset(r, 0, sizeof(*r)); r->n = n; r->capture = capture; }
static void rec_free(StepRecorder *r) {
    if (!r) return;
    for (size_t i = 0; i < r->count; i++) { free(r->steps[i].comp_labels); free(r->steps[i].visited); }
    free(r->steps); memset(r, 0, sizeof(*r));
}

static int rec_add(StepRecorder *r, AlgoStepType type, int edge_index, int vertex_index,
                   int u, int v, double edge_cost, double cumulative, int comp_no,
                   int accepted, int rejected, const int *labels, const int *visited,
                   int visited_count, const char *reason) {
    if (!r->capture) return 0;
    if (r->count == r->cap) {
        size_t nc = r->cap ? r->cap * 2 : 32;
        AlgoStep *p = (AlgoStep *)realloc(r->steps, nc * sizeof(AlgoStep));
        if (!p) return -1;
        r->steps = p; r->cap = nc;
    }
    AlgoStep *s = &r->steps[r->count];
    memset(s, 0, sizeof(*s));
    s->seq = (int)r->count + 1; s->type = type;
    s->edge_index = edge_index; s->vertex_index = vertex_index;
    s->u_index = u; s->v_index = v; s->edge_cost = edge_cost; s->cumulative_cost = cumulative;
    s->component_no = comp_no; s->accepted_count = accepted; s->rejected_count = rejected;
    snprintf(s->reason, sizeof(s->reason), "%s", reason ? reason : "");
    if (r->n > 0 && labels) {
        s->comp_labels = (int *)malloc((size_t)r->n * sizeof(int));
        if (!s->comp_labels) return -1;
        memcpy(s->comp_labels, labels, (size_t)r->n * sizeof(int)); s->comp_label_count = r->n;
    }
    if (r->n > 0 && visited) {
        s->visited = (int *)malloc((size_t)r->n * sizeof(int));
        if (!s->visited) { free(s->comp_labels); s->comp_labels = NULL; return -1; }
        memcpy(s->visited, visited, (size_t)r->n * sizeof(int)); s->visited_count = visited_count;
    }
    r->count++;
    return 0;
}

static int copy_labels(AlgoResult *res, const int *labels, int n) {
    if (n <= 0) return 0;
    res->vertex_component = (int *)malloc((size_t)n * sizeof(int));
    if (!res->vertex_component) return -1;
    memcpy(res->vertex_component, labels, (size_t)n * sizeof(int));
    return 0;
}

static int build_component_summary(AlgoResult *res, const Graph *g) {
    int k = res->component_count;
    if (k <= 0) return 0;
    res->components = (ComponentSummary *)calloc((size_t)k, sizeof(ComponentSummary));
    if (!res->components) return -1;
    for (int c = 0; c < k; c++) { res->components[c].component_no = c + 1; }
    for (int i = 0; i < g->n; i++) {
        int c = res->vertex_component[i] - 1;
        if (c >= 0 && c < k) res->components[c].city_count++;
    }
    for (int i = 0; i < res->selected_count; i++) {
        int c = res->vertex_component[res->selected[i].u_index] - 1;
        res->selected[i].component_no = c + 1;
        if (c >= 0 && c < k) { res->components[c].edge_count++; res->components[c].total_cost += res->selected[i].cost; }
    }
    return 0;
}

static void set_finish_message(AlgoResult *res) {
    const char *label = res->algorithm == ALGORITHM_PRIM ? "Prim" : "Kruskal";
    if (res->n == 0) {
        snprintf(res->result_kind, sizeof(res->result_kind), "empty");
        snprintf(res->message, sizeof(res->message), "当前没有城市，无法生成布线方案。");
    } else if (res->n == 1) {
        snprintf(res->result_kind, sizeof(res->result_kind), "trivial");
        snprintf(res->message, sizeof(res->message), "图中仅有 1 座城市，不需要铺设道路，最小生成树成本为 0.00 万元。");
    } else if (res->connected) {
        snprintf(res->result_kind, sizeof(res->result_kind), "mst");
        snprintf(res->message, sizeof(res->message), "网络连通：%s 已找到覆盖全部 %d 座城市的最小生成树，共 %d 条线路，总成本 %.2f 万元。", label, res->n, res->selected_count, res->total_cost);
    } else {
        snprintf(res->result_kind, sizeof(res->result_kind), "msf");
        snprintf(res->message, sizeof(res->message), "网络不连通：不存在覆盖全部城市的单棵最小生成树。%s 已按 %d 个连通分量生成最小生成森林，共 %d 条线路，总成本 %.2f 万元。", label, res->component_count, res->selected_count, res->total_cost);
    }
}

static int dsu_snapshot_labels(DisjointSet *dsu, int *out) {
    int n = dsu->n;
    int *root_no = (int *)calloc((size_t)(n > 0 ? n : 1), sizeof(int));
    if (!root_no) return -1;
    int count = 0;
    for (int i = 0; i < n; i++) {
        int r = dsu_find_raw(dsu, i);
        if (root_no[r] == 0) root_no[r] = ++count;
        out[i] = root_no[r];
    }
    free(root_no);
    return count;
}

static int kruskal_less(const Graph *g, int ia, int ib, uint64_t *comparisons) {
    const Edge *a = &g->edges[ia], *b = &g->edges[ib];
    (*comparisons)++;
    if (a->cost < b->cost) return 1;
    if (a->cost > b->cost) return 0;
    if (a->u != b->u) return a->u < b->u;
    if (a->v != b->v) return a->v < b->v;
    if (a->id != b->id) return a->id < b->id;
    return ia < ib;
}

static int sort_edges_for_kruskal(const Graph *g, int *order, uint64_t *comparisons) {
    int m = g->m;
    int *tmp = NULL;
    if (m <= 0) return 0;
    tmp = (int *)malloc((size_t)m * sizeof(int));
    if (!tmp) return -1;
    for (int i = 0; i < m; i++) order[i] = i;
    for (int width = 1; width < m; width *= 2) {
        for (int lo = 0; lo < m; lo += 2 * width) {
            int mid = lo + width; if (mid > m) mid = m;
            int hi = lo + 2 * width; if (hi > m) hi = m;
            int i = lo, j = mid, k = lo;
            while (i < mid && j < hi) {
                if (kruskal_less(g, order[i], order[j], comparisons)) tmp[k++] = order[i++];
                else tmp[k++] = order[j++];
            }
            while (i < mid) tmp[k++] = order[i++];
            while (j < hi) tmp[k++] = order[j++];
        }
        memcpy(order, tmp, (size_t)m * sizeof(int));
        if (width > m / 2) break;
    }
    free(tmp);
    return 0;
}

static int run_kruskal(const Graph *g, int capture, AlgoResult *res, CwError *err) {
    uint64_t t0 = cw_now_ns();
    StepRecorder rec; rec_init(&rec, g->n, capture);
    DisjointSet dsu; memset(&dsu, 0, sizeof(dsu)); int dsu_ok = 0; int *order = NULL; int *labels = NULL;
    res->algorithm = ALGORITHM_KRUSKAL; res->start_index = -1; res->n = g->n; res->m = g->m;
    if (g->n > 0 && dsu_init(&dsu, g->n) != 0) { cw_error_set(err, "general", "内存不足，无法初始化并查集。"); goto fail; }
    dsu_ok = g->n > 0;
    if (g->n > 0) { labels = (int *)malloc((size_t)g->n * sizeof(int)); if (!labels) { cw_error_set(err, "general", "内存不足，无法生成分量快照。"); goto fail; } }
    if (g->m > 0) { order = (int *)malloc((size_t)g->m * sizeof(int)); if (!order) { cw_error_set(err, "general", "内存不足，无法创建边数组。"); goto fail; } }
    res->selected = (SelectedEdge *)calloc((size_t)(g->n > 0 ? g->n : 1), sizeof(SelectedEdge));
    if (!res->selected) { cw_error_set(err, "general", "内存不足，无法创建结果数组。"); goto fail; }

    for (int i = 0; i < g->n; i++) labels[i] = i + 1;
    if (g->m > 0 && sort_edges_for_kruskal(g, order, &res->sort_comparisons) != 0) {
        cw_error_set(err, "general", "内存不足，无法排序边数组。"); goto fail;
    }
    if (g->m > 0 && capture) {
        char reason[360];
        snprintf(reason, sizeof(reason), "Kruskal 开始：对 %d 条道路按成本升序排序（成本相同按端点与编号稳定决胜），再逐条考察并用并查集判断是否成环。", g->m);
        if (rec_add(&rec, STEP_INIT, -1, -1, -1, -1, 0.0, 0.0, 0, 0, 0, labels, NULL, 0, reason) != 0) { cw_error_set(err, "general", "内存不足，无法记录算法步骤。"); goto fail; }
    } else if (capture) {
        if (rec_add(&rec, STEP_INIT, -1, -1, -1, -1, 0.0, 0.0, 0, 0, 0, labels, NULL, 0, "Kruskal 开始：当前没有道路可考察。") != 0) { cw_error_set(err, "general", "内存不足，无法记录算法步骤。"); goto fail; }
    }

    int rejected = 0; double cumulative = 0.0; uint64_t edge_exam = 0;
    for (int oi = 0; oi < g->m; oi++) {
        int ei = order[oi]; const Edge *e = &g->edges[ei];
        edge_exam++;
        int ru = dsu_find(&dsu, e->u), rv = dsu_find(&dsu, e->v);
        char reason[360];
        int accepted_after = res->selected_count;
        if (ru != rv) {
            dsu_union_roots(&dsu, ru, rv);
            cumulative += e->cost;
            SelectedEdge *se = &res->selected[res->selected_count++];
            se->order = res->selected_count; se->edge_index = ei; se->u_index = e->u; se->v_index = e->v; se->cost = e->cost;
            accepted_after = res->selected_count;
            if (capture) {
                if (dsu_snapshot_labels(&dsu, labels) < 0) { cw_error_set(err, "general", "内存不足，无法生成分量快照。"); goto fail; }
                snprintf(reason, sizeof(reason), "城市「%s」与「%s」当前属于不同的连通分量，边成本 %.2f 万元；接纳后合并两个分量，不会成环。", g->vertices[e->u].name, g->vertices[e->v].name, e->cost);
                if (rec_add(&rec, STEP_ACCEPT, ei, -1, e->u, e->v, e->cost, cumulative, labels[e->u], accepted_after, rejected, labels, NULL, 0, reason) != 0) { cw_error_set(err, "general", "内存不足，无法记录算法步骤。"); goto fail; }
            }
        } else {
            rejected++;
            if (capture) {
                if (dsu_snapshot_labels(&dsu, labels) < 0) { cw_error_set(err, "general", "内存不足，无法生成分量快照。"); goto fail; }
                snprintf(reason, sizeof(reason), "城市「%s」与「%s」已属于同一连通分量，加入该边（%.2f 万元）会形成环，因此拒绝。", g->vertices[e->u].name, g->vertices[e->v].name, e->cost);
                if (rec_add(&rec, STEP_REJECT, ei, -1, e->u, e->v, e->cost, cumulative, labels[e->u], accepted_after, rejected, labels, NULL, 0, reason) != 0) { cw_error_set(err, "general", "内存不足，无法记录算法步骤。"); goto fail; }
            }
        }
    }
    if (g->n > 0) (void)dsu_snapshot_labels(&dsu, labels);
    res->edge_examinations = edge_exam; res->total_cost = cumulative; res->dsu_find_calls = dsu.find_calls;
    res->comparison_count = res->sort_comparisons;
    res->operation_count = res->sort_comparisons + res->dsu_find_calls + res->edge_examinations;
    int comp_count = graph_components(g, NULL);
    if (comp_count < 0) { cw_error_set(err, "general", "无法计算连通分量。"); goto fail; }
    res->component_count = comp_count; res->connected = (g->n > 0 && comp_count == 1);
    if (copy_labels(res, labels, g->n) != 0) { cw_error_set(err, "general", "内存不足，无法保存分量归属。"); goto fail; }
    if (capture) {
        char reason[360];
        if (g->n == 0) snprintf(reason, sizeof(reason), "Kruskal 结束：图为空，未选出任何道路。");
        else if (g->n == 1) snprintf(reason, sizeof(reason), "Kruskal 结束：仅有 1 座城市，不需要选边，累计成本 0.00 万元。");
        else if (res->connected) snprintf(reason, sizeof(reason), "Kruskal 结束：已接纳 %d 条边，总成本 %.2f 万元，覆盖全部城市。", res->selected_count, res->total_cost);
        else snprintf(reason, sizeof(reason), "Kruskal 结束：图不连通，已按 %d 个连通分量得到最小生成森林，累计成本 %.2f 万元。", res->component_count, res->total_cost);
        if (rec_add(&rec, STEP_FINISH, -1, -1, -1, -1, 0.0, res->total_cost, 0, res->selected_count, rejected, labels, NULL, 0, reason) != 0) { cw_error_set(err, "general", "内存不足，无法记录算法步骤。"); goto fail; }
    }
    if (build_component_summary(res, g) != 0) { cw_error_set(err, "general", "内存不足，无法保存分量成本。"); goto fail; }
    set_finish_message(res);
    res->steps = rec.steps; res->step_count = rec.count; rec.steps = NULL; rec.count = rec.cap = 0;
    res->elapsed_ns = cw_now_ns() - t0;
    free(order); free(labels); if (dsu_ok) dsu_free(&dsu); rec_free(&rec);
    return 0;
fail:
    free(order); free(labels); if (dsu_ok) dsu_free(&dsu); rec_free(&rec);
    return -1;
}

typedef struct {
    const Graph *g; AlgoResult *res; StepRecorder *rec;
    int *labels; int *key_set; double *key; int *parent_edge; int *visited; unsigned char *edge_state; int *visit_order; int visited_count;
    int rejected; double cumulative; MinHeap heap; int heap_ok;
} PrimCtx;

static int prim_add_step(PrimCtx *p, AlgoStepType type, int vertex_index, int edge_index, int comp_no, const int *visited_override, int visited_count_override, const char *reason) {
    int u = -1, v = -1; double cost = 0.0;
    if (edge_index >= 0) { u = p->g->edges[edge_index].u; v = p->g->edges[edge_index].v; cost = p->g->edges[edge_index].cost; }
    const int *vis = visited_override ? visited_override : p->visited;
    int vc = visited_override ? visited_count_override : p->visited_count;
    return rec_add(p->rec, type, edge_index, vertex_index, u, v, cost, p->cumulative, comp_no,
                   p->res->selected_count, p->rejected, p->labels, vis, vc, reason);
}


static int run_prim(const Graph *g, int requested_start, int capture, AlgoResult *res, CwError *err) {
    uint64_t t0 = cw_now_ns();
    StepRecorder rec; rec_init(&rec, g->n, capture);
    AdjList adj; memset(&adj, 0, sizeof(adj)); int adj_ok = 0;
    int *labels = NULL, *parent_edge = NULL, *visited = NULL, *visit_order = NULL, *zero_vis = NULL;
    double *key = NULL; unsigned char *edge_state = NULL;
    PrimCtx ctx; memset(&ctx, 0, sizeof(ctx));
    int start = -1;
    res->algorithm = ALGORITHM_PRIM; res->n = g->n; res->m = g->m; res->start_index = -1;
    if (g->n > 0) {
        start = requested_start < 0 ? 0 : requested_start;
        if (start < 0 || start >= g->n) { cw_error_set(err, "start_city_id", "Prim 起点不存在于当前城市集合中。"); goto fail; }
    }
    res->start_index = start;
    if (g->n > 0) { labels = (int *)malloc((size_t)g->n * sizeof(int)); }
    int comp_count = g->n > 0 ? graph_components(g, labels) : 0;
    if (comp_count < 0 || (!labels && g->n > 0)) { cw_error_set(err, "general", "无法计算连通分量。"); goto fail; }
    if (adj_build(&adj, g, err) != 0) goto fail; adj_ok = 1;
    if (g->n > 0) {
        key = (double *)malloc((size_t)g->n * sizeof(double));
        parent_edge = (int *)malloc((size_t)g->n * sizeof(int));
        visited = (int *)calloc((size_t)g->n, sizeof(int));
        visit_order = (int *)calloc((size_t)g->n, sizeof(int));
        zero_vis = (int *)calloc((size_t)g->n, sizeof(int));
        if (!key || !parent_edge || !visited || !visit_order || !zero_vis) { cw_error_set(err, "general", "内存不足，无法初始化 Prim 数组。"); goto fail; }
        for (int i = 0; i < g->n; i++) { key[i] = INFINITY; parent_edge[i] = -1; }
    }
    if (g->m > 0) { edge_state = (unsigned char *)calloc((size_t)g->m, 1); if (!edge_state) { cw_error_set(err, "general", "内存不足，无法初始化边状态。"); goto fail; } }
    res->selected = (SelectedEdge *)calloc((size_t)(g->n > 0 ? g->n : 1), sizeof(SelectedEdge));
    if (!res->selected) { cw_error_set(err, "general", "内存不足，无法创建结果数组。"); goto fail; }
    if (minheap_init(&ctx.heap, (size_t)(g->m > 0 ? g->m : 1)) != 0) { cw_error_set(err, "general", "内存不足，无法创建小顶堆。"); goto fail; }
    ctx.g = g; ctx.res = res; ctx.rec = &rec; ctx.labels = labels; ctx.key = key; ctx.parent_edge = parent_edge; ctx.visited = visited; ctx.edge_state = edge_state; ctx.visit_order = visit_order; ctx.heap_ok = 1;

    if (g->n == 0) {
        if (capture) { if (rec_add(&rec, STEP_INIT, -1, -1, -1, -1, 0, 0, 0, 0, 0, labels, NULL, 0, "Prim 开始：当前没有城市，也没有可访问的节点。") != 0) { cw_error_set(err, "general", "内存不足，无法记录算法步骤。"); goto fail; } }
        res->component_count = 0; res->connected = 0;
        set_finish_message(res);
        if (capture) { if (rec_add(&rec, STEP_FINISH, -1, -1, -1, -1, 0, 0, 0, 0, 0, labels, NULL, 0, "Prim 结束：图为空，未选出任何道路。") != 0) { cw_error_set(err, "general", "内存不足，无法记录算法步骤。"); goto fail; } }
        res->steps = rec.steps; res->step_count = rec.count; rec.steps = NULL; rec.count = rec.cap = 0;
        res->elapsed_ns = cw_now_ns() - t0; goto done;
    }

    if (capture) {
        char reason[360];
        snprintf(reason, sizeof(reason), "Prim 开始：从「%s」出发，维护已访问集合 S 到未访问集合的候选边，用小顶堆选择最小跨切边；dist[%s]=0，其余为 ∞。", g->vertices[start].name, g->vertices[start].name);
        if (prim_add_step(&ctx, STEP_INIT, -1, -1, 0, zero_vis, 0, reason) != 0) { cw_error_set(err, "general", "内存不足，无法记录算法步骤。"); goto fail; }
    }

    int *comp_order = (int *)malloc((size_t)comp_count * sizeof(int));
    if (!comp_order) { cw_error_set(err, "general", "内存不足，无法确定分量顺序。"); goto fail; }
    int first_comp = labels[start], co = 0; comp_order[co++] = first_comp;
    for (int c = 1; c <= comp_count; c++) if (c != first_comp) comp_order[co++] = c;

    int scan_oom = 0;
    for (int ci = 0; ci < comp_count && !scan_oom; ci++) {
        int c = comp_order[ci];
        int root = -1;
        if (c == first_comp) root = start;
        else { for (int i = 0; i < g->n; i++) if (labels[i] == c && !visited[i]) { root = i; break; } }
        if (root < 0) { free(comp_order); cw_error_set(err, "general", "无法为连通分量选择起始节点。"); goto fail; }
        visited[root] = 1; visit_order[ctx.visited_count++] = root; key[root] = 0.0;
        if (capture) {
            char reason[360];
            snprintf(reason, sizeof(reason), "选择城市「%s」作为第 %d 个连通分量的起始节点；dist[%s]=0，将「%s」加入已访问集合 S。", g->vertices[root].name, c, g->vertices[root].name, g->vertices[root].name);
            if (prim_add_step(&ctx, STEP_SELECT, root, -1, c, NULL, 0, reason) != 0) { free(comp_order); cw_error_set(err, "general", "内存不足，无法记录算法步骤。"); goto fail; }
        }
        /* The per-component work is inline so the context stays in one place. */
        int cur_vertex = root;
        for (;;) {
            for (int ai = adj.head[cur_vertex]; ai != -1; ai = adj.arcs[ai].next) {
                int to = adj.arcs[ai].to; int ei = adj.arcs[ai].edge_index; const Edge *e = &g->edges[ei];
                res->adjacency_scans++;
                if (edge_state[ei] == 1) continue;
                if (visited[to]) {
                    if (edge_state[ei] == 0) {
                        edge_state[ei] = 2; ctx.rejected++;
                        if (capture) {
                            char reason[360];
                            snprintf(reason, sizeof(reason), "扫描城市「%s」的邻接边：城市「%s」已加入已访问集合 S，边（%.2f 万元）不能带来新的节点，拒绝。", g->vertices[cur_vertex].name, g->vertices[to].name, e->cost);
                            if (prim_add_step(&ctx, STEP_REJECT, cur_vertex, ei, c, NULL, 0, reason) != 0) { scan_oom = 1; break; }
                        }
                    }
                    continue;
                }
                res->key_comparisons++;
                if (e->cost < key[to]) {
                    double old = key[to];
                    key[to] = e->cost; parent_edge[to] = ei; res->relax_successes++;
                    HeapItem item = { e->cost, to, cur_vertex, ei };
                    if (minheap_push(&ctx.heap, item) != 0) { scan_oom = 1; break; }
                    if (capture) {
                        char oldbuf[32]; if (isinf(old)) snprintf(oldbuf, sizeof(oldbuf), "∞"); else snprintf(oldbuf, sizeof(oldbuf), "%.2f", old);
                        char reason[360];
                        snprintf(reason, sizeof(reason), "扫描城市「%s」的邻接边：道路（%.2f 万元）把城市「%s」的最低入边成本从 %s 更新为 %.2f 万元，并压入小顶堆。", g->vertices[cur_vertex].name, e->cost, g->vertices[to].name, oldbuf, e->cost);
                        if (prim_add_step(&ctx, STEP_RELAX, cur_vertex, ei, c, NULL, 0, reason) != 0) { scan_oom = 1; break; }
                    }
                } else {
                    if (edge_state[ei] == 0) {
                        edge_state[ei] = 2; ctx.rejected++;
                        if (capture) {
                            char reason[360];
                            snprintf(reason, sizeof(reason), "扫描城市「%s」的邻接边：城市「%s」已有更低的候选入边（%.2f 万元 ≤ %.2f 万元），该边不改善候选，拒绝。", g->vertices[cur_vertex].name, g->vertices[to].name, key[to], e->cost);
                            if (prim_add_step(&ctx, STEP_REJECT, cur_vertex, ei, c, NULL, 0, reason) != 0) { scan_oom = 1; break; }
                        }
                    }
                }
            }
            if (scan_oom) break;
            HeapItem item;
            if (!minheap_pop(&ctx.heap, &item)) break;
            int v = item.vertex; int ei = item.edge_index;
            if (visited[v] || item.cost != key[v]) {
                res->stale_pops++;
                if (edge_state[ei] == 0) { edge_state[ei] = 2; ctx.rejected++; }
                if (capture) {
                    char reason[360];
                    if (visited[v]) snprintf(reason, sizeof(reason), "堆顶候选边（%.2f 万元）指向的城市「%s」已加入已访问集合 S，属于失效条目，惰性删除。", item.cost, g->vertices[v].name);
                    else snprintf(reason, sizeof(reason), "堆顶候选边（%.2f 万元）已不是城市「%s」的最低入边（当前 dist=%.2f 万元），属于失效条目，惰性删除。", item.cost, g->vertices[v].name, key[v]);
                    if (prim_add_step(&ctx, STEP_DISCARD, v, ei, c, NULL, 0, reason) != 0) { scan_oom = 1; break; }
                }
                continue;
            }
            visited[v] = 1; visit_order[ctx.visited_count++] = v;
            edge_state[ei] = 1;
            const Edge *e = &g->edges[ei]; ctx.cumulative += e->cost;
            SelectedEdge *se = &res->selected[res->selected_count++];
            se->order = res->selected_count; se->edge_index = ei; se->u_index = e->u; se->v_index = e->v; se->cost = e->cost; se->component_no = c;
            if (capture) {
                char reason[360];
                snprintf(reason, sizeof(reason), "从堆中弹出当前最小候选边（%.2f 万元）：将城市「%s」加入已访问集合 S，累计成本 %.2f 万元。", e->cost, g->vertices[v].name, ctx.cumulative);
                if (prim_add_step(&ctx, STEP_ACCEPT, v, ei, c, NULL, 0, reason) != 0) { scan_oom = 1; break; }
            }
            cur_vertex = v;
        }
        if (scan_oom) { free(comp_order); cw_error_set(err, "general", "内存不足，无法继续 Prim 或记录步骤。"); goto fail; }
        if (capture) {
            int cc = 0, ec = 0; double ccost = 0.0;
            for (int i = 0; i < g->n; i++) if (labels[i] == c) cc++;
            for (int i = 0; i < res->selected_count; i++) if (res->selected[i].component_no == c) { ec++; ccost += res->selected[i].cost; }
            char reason[360];
            snprintf(reason, sizeof(reason), "第 %d 个连通分量完成：包含 %d 座城市，接纳 %d 条线路，分量成本 %.2f 万元。", c, cc, ec, ccost);
            if (prim_add_step(&ctx, STEP_COMPONENT_DONE, -1, -1, c, NULL, 0, reason) != 0) { free(comp_order); cw_error_set(err, "general", "内存不足，无法记录算法步骤。"); goto fail; }
        }
        /* Drain any stale heap items defensively; normal execution empties the heap in the loop above. */
        while (!minheap_is_empty(&ctx.heap)) { HeapItem it; minheap_pop(&ctx.heap, &it); }
    }
    free(comp_order);
    res->heap_pushes = ctx.heap.pushes; res->heap_pops = ctx.heap.pops; res->heap_comparisons = ctx.heap.comparisons; res->heap_swaps = ctx.heap.swaps;
    res->operation_count = res->adjacency_scans + res->heap_pushes + res->heap_pops + res->relax_successes;
    res->comparison_count = res->heap_comparisons + res->key_comparisons;
    res->total_cost = ctx.cumulative; res->component_count = comp_count; res->connected = (comp_count == 1);
    if (copy_labels(res, labels, g->n) != 0) { cw_error_set(err, "general", "内存不足，无法保存分量归属。"); goto fail; }
    if (visit_order) { res->visit_order = visit_order; visit_order = NULL; }
    if (build_component_summary(res, g) != 0) { cw_error_set(err, "general", "内存不足，无法保存分量成本。"); goto fail; }
    set_finish_message(res);
    if (capture) {
        char reason[360];
        if (res->connected) snprintf(reason, sizeof(reason), "Prim 结束：访问了全部 %d 座城市，选出 %d 条边，总成本 %.2f 万元。", g->n, res->selected_count, res->total_cost);
        else snprintf(reason, sizeof(reason), "Prim 结束：已在 %d 个连通分量内分别完成扩展，得到最小生成森林，累计成本 %.2f 万元。", res->component_count, res->total_cost);
        if (prim_add_step(&ctx, STEP_FINISH, -1, -1, 0, NULL, 0, reason) != 0) { cw_error_set(err, "general", "内存不足，无法记录算法步骤。"); goto fail; }
    }
    res->steps = rec.steps; res->step_count = rec.count; rec.steps = NULL; rec.count = rec.cap = 0;
    res->elapsed_ns = cw_now_ns() - t0;
    goto done;
fail:
    if (ctx.heap_ok) { /* heap memory is independent of rec steps */ }
    free(labels); free(key); free(parent_edge); free(visited); free(visit_order); free(zero_vis); free(edge_state);
    if (adj_ok) adj_free(&adj);
    if (ctx.heap_ok) minheap_free(&ctx.heap);
    rec_free(&rec);
    return -1;
done:
    free(labels); free(key); free(parent_edge); free(visited); free(zero_vis); free(edge_state);
    if (adj_ok) adj_free(&adj);
    if (ctx.heap_ok) minheap_free(&ctx.heap);
    rec_free(&rec);
    return 0;
}

int algorithm_run(const Graph *g, Algorithm algorithm, int start_index, int capture_steps, AlgoResult *result, CwError *err) {
    if (!result) { cw_error_set(err, "general", "结果对象为空。"); return -1; }
    algo_result_init(result);
    cw_error_clear(err);
    if (graph_validate(g, err) != 0) return -1;
    if (algorithm == ALGORITHM_KRUSKAL) {
        if (run_kruskal(g, capture_steps, result, err) != 0) { algo_result_free(result); return -1; }
    } else if (algorithm == ALGORITHM_PRIM) {
        if (run_prim(g, start_index, capture_steps, result, err) != 0) { algo_result_free(result); return -1; }
    } else {
        cw_error_set(err, "algorithm", "未知算法。"); return -1;
    }
    return 0;
}