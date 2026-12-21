#include "serialize.h"
#include "strbuf.h"
#include <stdio.h>
#include <string.h>

static void json_int_array(StrBuf *sb, const int *a, int n) {
    sb_append_char(sb, '[');
    for (int i = 0; i < n; i++) { if (i) sb_append_char(sb, ','); sb_appendf(sb, "%d", a[i]); }
    sb_append_char(sb, ']');
}

char *serialize_result_json(const Graph *g, const AlgoResult *r) {
    StrBuf sb; sb_init(&sb);
    char fp[17]; graph_fingerprint_hex(g, fp);
    sb_append(&sb, "{");
    sb_append(&sb, "\"algorithm\":"); sb_append_json_string(&sb, algorithm_name(r->algorithm));
    sb_append(&sb, ",\"algorithm_label\":"); sb_append_json_string(&sb, algorithm_label(r->algorithm));
    sb_append(&sb, ",\"start_index\":");
    if (r->algorithm == ALGORITHM_PRIM && r->start_index >= 0) sb_appendf(&sb, "%d", r->start_index); else sb_append(&sb, "null");
    sb_append(&sb, ",\"start_city_id\":");
    if (r->algorithm == ALGORITHM_PRIM && r->start_index >= 0 && r->start_index < g->n) sb_appendf(&sb, "%d", g->vertices[r->start_index].id); else sb_append(&sb, "null");
    sb_append(&sb, ",\"start_city_name\":");
    if (r->algorithm == ALGORITHM_PRIM && r->start_index >= 0 && r->start_index < g->n) sb_append_json_string(&sb, g->vertices[r->start_index].name); else sb_append(&sb, "null");
    sb_appendf(&sb, ",\"city_count\":%d,\"road_count\":%d,\"connected\":%s", r->n, r->m, r->connected ? "true" : "false");
    sb_appendf(&sb, ",\"component_count\":%d,\"selected_count\":%d,\"total_cost\":%.2f", r->component_count, r->selected_count, r->total_cost);
    sb_appendf(&sb, ",\"elapsed_ns\":%llu,\"elapsed_ms\":%.6f", (unsigned long long)r->elapsed_ns, (double)r->elapsed_ns / 1000000.0);
    sb_appendf(&sb, ",\"operation_count\":%llu,\"comparison_count\":%llu", (unsigned long long)r->operation_count, (unsigned long long)r->comparison_count);
    sb_appendf(&sb, ",\"metrics\":{\"sort_comparisons\":%llu,\"dsu_find_calls\":%llu,\"edge_examinations\":%llu,\"heap_pushes\":%llu,\"heap_pops\":%llu,\"heap_comparisons\":%llu,\"heap_swaps\":%llu,\"adjacency_scans\":%llu,\"relax_successes\":%llu,\"key_comparisons\":%llu,\"stale_pops\":%llu}",
        (unsigned long long)r->sort_comparisons, (unsigned long long)r->dsu_find_calls, (unsigned long long)r->edge_examinations,
        (unsigned long long)r->heap_pushes, (unsigned long long)r->heap_pops, (unsigned long long)r->heap_comparisons, (unsigned long long)r->heap_swaps,
        (unsigned long long)r->adjacency_scans, (unsigned long long)r->relax_successes, (unsigned long long)r->key_comparisons, (unsigned long long)r->stale_pops);
    sb_append(&sb, ",\"result_kind\":"); sb_append_json_string(&sb, r->result_kind);
    sb_append(&sb, ",\"message\":"); sb_append_json_string(&sb, r->message);
    sb_append(&sb, ",\"graph_fingerprint\":"); sb_append_json_string(&sb, fp);
    sb_append(&sb, ",\"vertex_component\":"); json_int_array(&sb, r->vertex_component, g->n);
    sb_append(&sb, ",\"visit_order\":"); if (r->visit_order) json_int_array(&sb, r->visit_order, g->n); else sb_append(&sb, "null");

    sb_append(&sb, ",\"components\":[");
    for (int c = 0; c < r->component_count; c++) {
        if (c) sb_append_char(&sb, ',');
        sb_appendf(&sb, "{\"component_no\":%d,\"city_count\":%d,\"edge_count\":%d,\"total_cost\":%.2f,\"city_indices\":[", r->components[c].component_no, r->components[c].city_count, r->components[c].edge_count, r->components[c].total_cost);
        int first = 1; for (int i = 0; i < g->n; i++) if (r->vertex_component && r->vertex_component[i] == c + 1) { if (!first) sb_append_char(&sb, ','); first = 0; sb_appendf(&sb, "%d", i); }
        sb_append(&sb, "]}");
    }
    sb_append(&sb, "],\"selected_edges\":[");
    for (int i = 0; i < r->selected_count; i++) {
        if (i) sb_append_char(&sb, ','); const SelectedEdge *se = &r->selected[i]; if (se->edge_index < 0 || se->edge_index >= g->m) { sb_free(&sb); return NULL; } const Edge *e = &g->edges[se->edge_index]; if (e->u < 0 || e->u >= g->n || e->v < 0 || e->v >= g->n) { sb_free(&sb); return NULL; } const Vertex *u = &g->vertices[e->u], *v = &g->vertices[e->v];
        sb_appendf(&sb, "{\"order\":%d,\"edge_index\":%d,\"road_id\":%d,\"u_index\":%d,\"v_index\":%d,\"u_id\":%d,\"v_id\":%d,", se->order, se->edge_index, e->id, e->u, e->v, u->id, v->id);
        sb_append(&sb, "\"u_code\":"); sb_append_json_string(&sb, u->code); sb_append(&sb, ",\"u_name\":"); sb_append_json_string(&sb, u->name);
        sb_append(&sb, ",\"v_code\":"); sb_append_json_string(&sb, v->code); sb_append(&sb, ",\"v_name\":"); sb_append_json_string(&sb, v->name);
        sb_appendf(&sb, ",\"cost\":%.2f,\"component_no\":%d}", e->cost, se->component_no);
    }
    sb_append(&sb, "],\"cities\":[");
    for (int i = 0; i < g->n; i++) {
        if (i) sb_append_char(&sb, ','); const Vertex *v = &g->vertices[i];
        sb_appendf(&sb, "{\"index\":%d,\"id\":%d,\"code\":", i, v->id); sb_append_json_string(&sb, v->code); sb_append(&sb, ",\"name\":"); sb_append_json_string(&sb, v->name); sb_appendf(&sb, ",\"x\":%.2f,\"y\":%.2f}", v->x, v->y);
    }
    sb_append(&sb, "],\"roads\":[");
    for (int i = 0; i < g->m; i++) {
        if (i) sb_append_char(&sb, ','); const Edge *e = &g->edges[i]; const Vertex *u = &g->vertices[e->u], *v = &g->vertices[e->v];
        sb_appendf(&sb, "{\"index\":%d,\"id\":%d,\"u_index\":%d,\"v_index\":%d,\"u_id\":%d,\"v_id\":%d,", i, e->id, e->u, e->v, u->id, v->id);
        sb_append(&sb, "\"u_code\":"); sb_append_json_string(&sb, u->code); sb_append(&sb, ",\"u_name\":"); sb_append_json_string(&sb, u->name);
        sb_append(&sb, ",\"v_code\":"); sb_append_json_string(&sb, v->code); sb_append(&sb, ",\"v_name\":"); sb_append_json_string(&sb, v->name);
        sb_appendf(&sb, ",\"cost\":%.2f,\"note\":", e->cost); sb_append_json_string(&sb, e->note); sb_append_char(&sb, '}');
    }
    sb_append(&sb, "],\"steps\":[");
    for (size_t i = 0; i < r->step_count; i++) {
        if (i) sb_append_char(&sb, ','); const AlgoStep *s = &r->steps[i];
        sb_appendf(&sb, "{\"seq\":%d,\"type\":", s->seq); sb_append_json_string(&sb, step_type_name(s->type));
        sb_append(&sb, ",\"type_label\":"); sb_append_json_string(&sb, step_type_label(s->type));
        sb_append(&sb, ",\"edge_index\":"); if (s->edge_index >= 0) sb_appendf(&sb, "%d", s->edge_index); else sb_append(&sb, "null");
        sb_append(&sb, ",\"vertex_index\":"); if (s->vertex_index >= 0) sb_appendf(&sb, "%d", s->vertex_index); else sb_append(&sb, "null");
        sb_append(&sb, ",\"u_index\":"); if (s->u_index >= 0) sb_appendf(&sb, "%d", s->u_index); else sb_append(&sb, "null");
        sb_append(&sb, ",\"v_index\":"); if (s->v_index >= 0) sb_appendf(&sb, "%d", s->v_index); else sb_append(&sb, "null");
        sb_appendf(&sb, ",\"edge_cost\":%.2f,\"cumulative_cost\":%.2f,\"component_no\":%d,\"accepted_count\":%d,\"rejected_count\":%d,\"reason\":", s->edge_cost, s->cumulative_cost, s->component_no, s->accepted_count, s->rejected_count);
        sb_append_json_string(&sb, s->reason);
        sb_append(&sb, ",\"comp_labels\":"); json_int_array(&sb, s->comp_labels, s->comp_label_count);
        sb_append(&sb, ",\"visited\":"); if (s->visited) json_int_array(&sb, s->visited, s->comp_label_count); else sb_append(&sb, "null");
        sb_appendf(&sb, ",\"visited_count\":%d}", s->visited_count);
    }
    sb_append(&sb, "]}");
    return sb_detach(&sb);
}