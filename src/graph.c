#include "graph.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GRAPH_MAX_COST 999999999999.99

void graph_init(Graph *g) {
    if (g) memset(g, 0, sizeof(*g));
}

void graph_free(Graph *g) {
    if (!g) return;
    free(g->vertices);
    free(g->edges);
    memset(g, 0, sizeof(*g));
}

static int blank_name(const char *s) {
    if (!s) return 1;
    while (*s) {
        if (!isspace((unsigned char)*s)) return 0;
        s++;
    }
    return 1;
}

static int valid_code(const char *s) {
    size_t n, i;
    if (!s) return 0;
    n = strlen(s);
    if (n < 2 || n >= CW_CODE_CAP) return 0;
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (!(isalnum(c) || c == '_' || c == '-')) return 0;
    }
    return 1;
}

static int reserve_vertices(Graph *g, int want) {
    if (want <= g->cap_vertices) return 0;
    int cap = g->cap_vertices > 0 ? g->cap_vertices : 8;
    while (cap < want) cap *= 2;
    Vertex *p = (Vertex *)realloc(g->vertices, (size_t)cap * sizeof(Vertex));
    if (!p) return -1;
    g->vertices = p; g->cap_vertices = cap;
    return 0;
}

static int reserve_edges(Graph *g, int want) {
    if (want <= g->cap_edges) return 0;
    int cap = g->cap_edges > 0 ? g->cap_edges : 16;
    while (cap < want) cap *= 2;
    Edge *p = (Edge *)realloc(g->edges, (size_t)cap * sizeof(Edge));
    if (!p) return -1;
    g->edges = p; g->cap_edges = cap;
    return 0;
}

int graph_add_vertex(Graph *g, int id, const char *code, const char *name, double x, double y, CwError *err) {
    if (!g || !code || !name) { cw_error_set(err, "general", "城市数据不完整。"); return -1; }
    if (g->n >= CW_MAX_CITIES) { cw_error_set(err, "cities", "城市数量超过上限 %d。", CW_MAX_CITIES); return -1; }
    if (!valid_code(code)) { cw_error_set(err, "code", "城市编码须为 2~16 位字母、数字、下划线或连字符。"); return -1; }
    if (blank_name(name)) { cw_error_set(err, "name", "城市名称不能为空。"); return -1; }
    if (strlen(name) >= CW_NAME_CAP) { cw_error_set(err, "name", "城市名称过长（最多 %d 字节）。", CW_NAME_CAP - 1); return -1; }
    if (id < 0) { cw_error_set(err, "id", "城市编号不能为负数。"); return -1; }
    if (!isfinite(x) || !isfinite(y) || x < 0.0 || x > 1000.0 || y < 0.0 || y > 640.0) {
        cw_error_set(err, "coords", "城市坐标须为有限数：X ∈ [0,1000]，Y ∈ [0,640]。"); return -1;
    }
    for (int i = 0; i < g->n; i++) {
        if (cw_cli_equals(g->vertices[i].code, code)) { cw_error_set(err, "code", "城市编码「%s」已存在。", code); return -1; }
        if (cw_cli_equals(g->vertices[i].name, name)) { cw_error_set(err, "name", "城市名称「%s」已存在。", name); return -1; }
    }
    if (reserve_vertices(g, g->n + 1) != 0) { cw_error_set(err, "general", "内存不足，无法添加城市。"); return -1; }
    Vertex *v = &g->vertices[g->n++];
    memset(v, 0, sizeof(*v));
    v->id = id;
    snprintf(v->code, sizeof(v->code), "%s", code);
    snprintf(v->name, sizeof(v->name), "%s", name);
    v->x = x; v->y = y;
    return 0;
}

int graph_add_edge(Graph *g, int id, int u_idx, int v_idx, double cost, const char *note, CwError *err) {
    if (!g) { cw_error_set(err, "general", "图对象为空。"); return -1; }
    if (g->m >= CW_MAX_ROADS) { cw_error_set(err, "roads", "道路数量超过上限 %d。", CW_MAX_ROADS); return -1; }
    if (u_idx < 0 || u_idx >= g->n || v_idx < 0 || v_idx >= g->n) {
        cw_error_set(err, "endpoints", "道路端点必须引用已存在的城市。"); return -1;
    }
    if (u_idx == v_idx) { cw_error_set(err, "endpoints", "道路的两端不能是同一座城市（自环被拒绝）。"); return -1; }
    if (!isfinite(cost) || cost <= 0.0 || cost > GRAPH_MAX_COST) {
        cw_error_set(err, "cost", "道路成本必须是大于 0 的有限数，且不超过 %.2f 万元。", GRAPH_MAX_COST); return -1;
    }
    int a = u_idx < v_idx ? u_idx : v_idx;
    int b = u_idx < v_idx ? v_idx : u_idx;
    for (int i = 0; i < g->m; i++) {
        if ((g->edges[i].u == a && g->edges[i].v == b)) {
            cw_error_set(err, "endpoints", "同一无序城市对之间仅允许一条道路（重复边被拒绝）。"); return -1;
        }
    }
    if (note && strlen(note) >= CW_NOTE_CAP) { cw_error_set(err, "note", "道路备注过长（最多 %d 字节）。", CW_NOTE_CAP - 1); return -1; }
    if (id < 0) { cw_error_set(err, "id", "道路编号不能为负数。"); return -1; }
    if (reserve_edges(g, g->m + 1) != 0) { cw_error_set(err, "general", "内存不足，无法添加道路。"); return -1; }
    Edge *e = &g->edges[g->m++];
    memset(e, 0, sizeof(*e));
    e->id = id; e->u = a; e->v = b; e->cost = cost;
    snprintf(e->note, sizeof(e->note), "%s", note ? note : "");
    return 0;
}

int graph_find_vertex_by_id(const Graph *g, int id) {
    for (int i = 0; i < g->n; i++) if (g->vertices[i].id == id) return i;
    return -1;
}

int graph_find_edge_between(const Graph *g, int u_idx, int v_idx) {
    int a = u_idx < v_idx ? u_idx : v_idx;
    int b = u_idx < v_idx ? v_idx : u_idx;
    for (int i = 0; i < g->m; i++) if (g->edges[i].u == a && g->edges[i].v == b) return i;
    return -1;
}

int graph_validate(const Graph *g, CwError *err) {
    if (!g) { cw_error_set(err, "general", "图对象为空。"); return -1; }
    if (g->n < 0 || g->n > CW_MAX_CITIES || g->m < 0 || g->m > CW_MAX_ROADS) {
        cw_error_set(err, "general", "图规模超过允许范围。"); return -1;
    }
    for (int i = 0; i < g->n; i++) {
        const Vertex *v = &g->vertices[i];
        if (v->id < 0 || !valid_code(v->code) || blank_name(v->name) || strlen(v->name) >= CW_NAME_CAP ||
            !isfinite(v->x) || !isfinite(v->y) || v->x < 0.0 || v->x > 1000.0 || v->y < 0.0 || v->y > 640.0) {
            cw_error_set(err, "graph", "图中存在非法城市记录（编号、编码、名称或坐标无效）。"); return -1;
        }
        for (int j = 0; j < i; j++) {
            if (cw_cli_equals(g->vertices[j].code, v->code) || cw_cli_equals(g->vertices[j].name, v->name)) {
                cw_error_set(err, "graph", "图中存在重复的城市编码或名称。"); return -1;
            }
        }
    }
    /* Duplicate unordered pairs are detected with an O(m) open-addressing hash set.
     * This keeps validation linear-ish for large benchmark graphs (up to 20,000 edges). */
    size_t hcap = 16; while (hcap < (size_t)g->m * 2u + 1u) hcap <<= 1;
    uint64_t *seen = (uint64_t *)calloc(hcap, sizeof(uint64_t));
    if (!seen) { cw_error_set(err, "general", "内存不足，无法校验道路。"); return -1; }
    for (int i = 0; i < g->m; i++) {
        const Edge *e = &g->edges[i];
        if (e->id < 0 || e->u < 0 || e->u >= g->n || e->v < 0 || e->v >= g->n || e->u >= e->v ||
            !isfinite(e->cost) || e->cost <= 0.0 || e->cost > GRAPH_MAX_COST || strlen(e->note) >= CW_NOTE_CAP) {
            free(seen); cw_error_set(err, "graph", "图中存在非法道路记录（端点、正权值或规范化顺序无效）。"); return -1;
        }
        uint64_t key = ((uint64_t)(uint32_t)e->u << 32) | (uint32_t)e->v;
        size_t h = (size_t)((key * 11400714819323198485ull) >> 16) & (hcap - 1u);
        for (;;) {
            if (seen[h] == 0) { seen[h] = key; break; }
            if (seen[h] == key) { free(seen); cw_error_set(err, "graph", "图中存在重复的无序城市对道路。"); return -1; }
            h = (h + 1u) & (hcap - 1u);
        }
    }
    free(seen);
    return 0;
}

int adj_build(AdjList *adj, const Graph *g, CwError *err) {
    memset(adj, 0, sizeof(*adj));
    adj->n = g->n;
    if (g->n > 0) {
        adj->head = (int *)malloc((size_t)g->n * sizeof(int));
        if (!adj->head) { cw_error_set(err, "general", "内存不足，无法构建邻接表。"); return -1; }
        for (int i = 0; i < g->n; i++) adj->head[i] = -1;
    }
    if (g->m > 0) {
        adj->arcs = (AdjArc *)calloc((size_t)g->m * 2u, sizeof(AdjArc));
        if (!adj->arcs) { cw_error_set(err, "general", "内存不足，无法构建邻接表。"); free(adj->head); memset(adj, 0, sizeof(*adj)); return -1; }
    }
    for (int i = 0; i < g->m; i++) {
        const Edge *e = &g->edges[i];
        AdjArc *a = &adj->arcs[adj->arc_count++];
        a->to = e->v; a->edge_index = i; a->next = adj->head[e->u]; adj->head[e->u] = adj->arc_count - 1;
        a = &adj->arcs[adj->arc_count++];
        a->to = e->u; a->edge_index = i; a->next = adj->head[e->v]; adj->head[e->v] = adj->arc_count - 1;
    }
    return 0;
}

void adj_free(AdjList *adj) {
    if (!adj) return;
    free(adj->head); free(adj->arcs);
    memset(adj, 0, sizeof(*adj));
}

int graph_components(const Graph *g, int *labels_out) {
    if (!g) return -1;
    if (g->n == 0) return 0;
    AdjList adj; CwError err;
    cw_error_clear(&err);
    if (adj_build(&adj, g, &err) != 0) return -1;
    int *labels = (int *)calloc((size_t)g->n, sizeof(int));
    int *queue = (int *)malloc((size_t)g->n * sizeof(int));
    if (!labels || !queue) { free(labels); free(queue); adj_free(&adj); return -1; }
    int count = 0;
    for (int s = 0; s < g->n; s++) {
        if (labels[s] != 0) continue;
        ++count;
        int qh = 0, qt = 0;
        labels[s] = count; queue[qt++] = s;
        while (qh < qt) {
            int u = queue[qh++];
            for (int ai = adj.head[u]; ai != -1; ai = adj.arcs[ai].next) {
                int v = adj.arcs[ai].to;
                if (labels[v] == 0) { labels[v] = count; queue[qt++] = v; }
            }
        }
    }
    if (labels_out) memcpy(labels_out, labels, (size_t)g->n * sizeof(int));
    free(labels); free(queue); adj_free(&adj);
    return count;
}

static uint64_t fnv_bytes(uint64_t h, const void *data, size_t len) {
    const unsigned char *p = (const unsigned char *)data;
    for (size_t i = 0; i < len; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
}

static uint64_t fnv_i64(uint64_t h, int64_t value) {
    return fnv_bytes(h, &value, sizeof(value));
}

uint64_t graph_fingerprint_u64(const Graph *g) {
    uint64_t h = 1469598103934665603ULL;
    h = fnv_i64(h, g ? g->n : -1);
    if (!g) return h;
    for (int i = 0; i < g->n; i++) {
        const Vertex *v = &g->vertices[i];
        h = fnv_i64(h, v->id);
        h = fnv_bytes(h, v->code, strlen(v->code) + 1);
        h = fnv_bytes(h, v->name, strlen(v->name) + 1);
        h = fnv_i64(h, (int64_t)llround(v->x * 100.0));
        h = fnv_i64(h, (int64_t)llround(v->y * 100.0));
    }
    h = fnv_i64(h, g->m);
    for (int i = 0; i < g->m; i++) {
        const Edge *e = &g->edges[i];
        h = fnv_i64(h, e->id); h = fnv_i64(h, e->u); h = fnv_i64(h, e->v);
        h = fnv_i64(h, (int64_t)llround(e->cost * 100.0));
        h = fnv_bytes(h, e->note, strlen(e->note) + 1);
    }
    return h;
}

void graph_fingerprint_hex(const Graph *g, char out[17]) {
    snprintf(out, 17, "%016llx", (unsigned long long)graph_fingerprint_u64(g));
}