#include "mongoose.h"
#include "api.h"
#include "algorithms.h"
#include "json.h"
#include "serialize.h"
#include "strbuf.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define API_BODY_LIMIT 65536
#define COST_MAX 999999999999.99

static const char *API_SEC_HEADERS = "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'none'; frame-ancestors 'none'\r\n";
static const char *STATIC_SEC_HEADERS = "Cache-Control: no-cache\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; font-src 'self'; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'\r\n";

static int ms_eq(const struct mg_str s, const char *lit) { size_t n = strlen(lit); return s.len == n && memcmp(s.buf, lit, n) == 0; }
static int ms_prefix(const struct mg_str s, const char *pfx) { size_t n = strlen(pfx); return s.len >= n && memcmp(s.buf, pfx, n) == 0; }

static void respond_bytes(struct mg_connection *c, int status, const char *ctype, const char *body, size_t len, int is_static) {
    char headers[900]; snprintf(headers, sizeof(headers), "Content-Type: %s\r\n%s", ctype, is_static ? STATIC_SEC_HEADERS : API_SEC_HEADERS);
    if (len > (size_t)INT_MAX) { len = (size_t)INT_MAX; }
    mg_http_reply(c, status, headers, "%.*s", (int)len, body ? body : "");
}
static void send_json_text(struct mg_connection *c, int status, const char *body) { respond_bytes(c, status, "application/json; charset=utf-8", body, strlen(body), 0); }
static void send_error_field(struct mg_connection *c, int status, const char *code, const char *message, const char *field) {
    StrBuf sb; sb_init(&sb); sb_append(&sb, "{\"ok\":false,\"error\":{\"code\":"); sb_append_json_string(&sb, code);
    sb_append(&sb, ",\"message\":"); sb_append_json_string(&sb, message);
    if (field && field[0]) { sb_append(&sb, ",\"field\":"); sb_append_json_string(&sb, field); }
    sb_append(&sb, "}}"); char *s = sb_detach(&sb); if (!s) { mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"ok\":false,\"error\":{\"code\":\"OUT_OF_MEMORY\",\"message\":\"内存不足。\"}}"); return; } send_json_text(c, status, s); free(s);
}
static void send_error(struct mg_connection *c, int status, const char *code, const char *message) { send_error_field(c, status, code, message, NULL); }
static void send_method_not_allowed(struct mg_connection *c, const char *allow) { char h[512]; snprintf(h, sizeof(h), "Content-Type: application/json; charset=utf-8\r\nAllow: %s\r\n%s", allow, API_SEC_HEADERS); mg_http_reply(c, 405, h, "{\"ok\":false,\"error\":{\"code\":\"METHOD_NOT_ALLOWED\",\"message\":\"该资源不支持此 HTTP 方法。\"}}"); }

static int method_is(const struct mg_http_message *hm, const char *m) { return ms_eq(hm->method, m); }
static int body_is_json(const struct mg_http_message *hm) {
    struct mg_str *ct = mg_http_get_header((struct mg_http_message *)hm, "Content-Type"); if (!ct) return 0;
    char b[160]; size_t n = ct->len < sizeof(b) - 1 ? ct->len : sizeof(b) - 1; for (size_t i = 0; i < n; i++) b[i] = (char)tolower((unsigned char)ct->buf[i]); b[n] = 0; return strstr(b, "application/json") != NULL;
}

static JsonValue *parse_body_object(AppContext *app, struct mg_connection *c, struct mg_http_message *hm) {
    (void)app;
    if (!body_is_json(hm)) { send_error(c, 415, "UNSUPPORTED_MEDIA_TYPE", "请求体必须使用 application/json 编码。"); return NULL; }
    if (hm->body.len > API_BODY_LIMIT) { send_error(c, 413, "PAYLOAD_TOO_LARGE", "请求体超过 64KB 限制。"); return NULL; }
    if (hm->body.len == 0) { send_error(c, 400, "INVALID_JSON", "请求体不能为空。"); return NULL; }
    char *copy = (char *)malloc(hm->body.len + 1); if (!copy) { send_error(c, 500, "OUT_OF_MEMORY", "内存不足。"); return NULL; }
    memcpy(copy, hm->body.buf, hm->body.len); copy[hm->body.len] = 0;
    char perr[220]; JsonValue *v = json_parse(copy, hm->body.len, perr, sizeof(perr)); free(copy);
    if (!v) { char msg[320]; snprintf(msg, sizeof(msg), "请求体不是合法 JSON：%s", perr); send_error(c, 400, "INVALID_JSON", msg); return NULL; }
    if (v->type != JSON_OBJECT) { json_free(v); send_error(c, 400, "VALIDATION_ERROR", "请求体必须是 JSON 对象。"); return NULL; }
    return v;
}

static int valid_utf8(const unsigned char *s) {
    while (*s) {
        unsigned char c = *s++;
        if (c < 0x80) continue;
        if (c >= 0xC2 && c <= 0xDF) { if ((s[0] & 0xC0) != 0x80) return 0; s += 1; }
        else if (c == 0xE0) { if (s[0] < 0xA0 || s[0] > 0xBF || (s[1] & 0xC0) != 0x80) return 0; s += 2; }
        else if (c >= 0xE1 && c <= 0xEC) { if ((s[0] & 0xC0) != 0x80 || (s[1] & 0xC0) != 0x80) return 0; s += 2; }
        else if (c == 0xED) { if (s[0] < 0x80 || s[0] > 0x9F || (s[1] & 0xC0) != 0x80) return 0; s += 2; }
        else if (c >= 0xEE && c <= 0xEF) { if ((s[0] & 0xC0) != 0x80 || (s[1] & 0xC0) != 0x80) return 0; s += 2; }
        else if (c == 0xF0) { if (s[0] < 0x90 || s[0] > 0xBF || (s[1] & 0xC0) != 0x80 || (s[2] & 0xC0) != 0x80) return 0; s += 3; }
        else if (c >= 0xF1 && c <= 0xF3) { if ((s[0] & 0xC0) != 0x80 || (s[1] & 0xC0) != 0x80 || (s[2] & 0xC0) != 0x80) return 0; s += 3; }
        else if (c == 0xF4) { if (s[0] < 0x80 || s[0] > 0x8F || (s[1] & 0xC0) != 0x80 || (s[2] & 0xC0) != 0x80) return 0; s += 3; }
        else return 0;
    }
    return 1;
}
static int utf8_chars(const char *s) { int n = 0; for (const unsigned char *p = (const unsigned char *)s; *p; p++) if ((*p & 0xC0) != 0x80) n++; return n; }

static int trim_to(const char *src, char *dst, size_t cap) {
    if (!src || !valid_utf8((const unsigned char *)src)) return -1;
    const unsigned char *a = (const unsigned char *)src; while (*a && isspace(*a)) a++;
    size_t n = strlen((const char *)a); while (n > 0 && isspace(a[n - 1])) n--;
    if (n >= cap) return -1;
    memcpy(dst, a, n); dst[n] = 0; return (int)n;
}
static int code_valid(const char *s) { int n = (int)strlen(s); if (n < 2 || n > 16) return 0; for (int i = 0; i < n; i++) { unsigned char c = (unsigned char)s[i]; if (!(isalnum(c) || c == '_' || c == '-')) return 0; } return 1; }
static double quantize2(double v) { return floor(v * 100.0 + 0.5) / 100.0; }

static void log_db_failure(const char *where, Db *db) { fprintf(stderr, "[db] %s: %s\n", where, db ? db->last_error : "未知数据库错误"); }
static void send_db_failure(struct mg_connection *c, const char *what) { char msg[260]; snprintf(msg, sizeof(msg), "%s失败，请检查 MySQL 连接和服务日志后重试。", what); send_error(c, 500, "DATABASE_ERROR", msg); }

static void now_local_string(char *buf, size_t cap) {
    time_t t = time(NULL); struct tm tmv;
#ifdef _MSC_VER
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    strftime(buf, cap, "%Y-%m-%d %H:%M:%S", &tmv);
}

/* ---------- graph loading and shared JSON pieces ---------- */
static void graph_stats_free(int *labels) { free(labels); }
static int compute_graph_stats(const Graph *g, int **labels_out, int *comp_out, int *connected_out, char fingerprint[17]) {
    *labels_out = NULL; *comp_out = 0; *connected_out = 0;
    if (g->n > 0) { int *labels = (int *)calloc((size_t)g->n, sizeof(int)); if (!labels) return -1; int cc = graph_components(g, labels); if (cc < 0) { free(labels); return -1; } *labels_out = labels; *comp_out = cc; *connected_out = (cc == 1); }
    graph_fingerprint_hex(g, fingerprint); return 0;
}

static void free_graph_records(CityRecord *cities, RoadRecord *roads) { free(cities); free(roads); }
static int load_graph_records(AppContext *app, Graph *g, CityRecord **cities_out, RoadRecord **roads_out, size_t *nc_out, size_t *nr_out, char *err, size_t errcap) {
    *cities_out = NULL; *roads_out = NULL; *nc_out = *nr_out = 0; graph_init(g); CwError ce; cw_error_clear(&ce);
    CityRecord *cities = NULL; RoadRecord *roads = NULL; size_t nc = 0, nr = 0;
    DbResult rc = db_list_cities(app->db, &cities, &nc, err, errcap); if (rc != DB_OK) return -1;
    rc = db_list_roads(app->db, &roads, &nr, err, errcap); if (rc != DB_OK) { free(cities); return -1; }
    for (size_t i = 0; i < nc; i++) {
        if (cities[i].id <= 0 || cities[i].id > INT_MAX || graph_add_vertex(g, (int)cities[i].id, cities[i].code, cities[i].name, cities[i].x, cities[i].y, &ce) != 0) { snprintf(err, errcap, "城市记录无效：%s", ce.message[0] ? ce.message : "编号超出范围"); goto fail; }
    }
    for (size_t i = 0; i < nr; i++) {
        if (roads[i].id <= 0 || roads[i].id > INT_MAX || roads[i].city_a_id <= 0 || roads[i].city_a_id > INT_MAX || roads[i].city_b_id <= 0 || roads[i].city_b_id > INT_MAX) { snprintf(err, errcap, "道路记录编号无效。"); goto fail; }
        int ia = graph_find_vertex_by_id(g, (int)roads[i].city_a_id), ib = graph_find_vertex_by_id(g, (int)roads[i].city_b_id);
        if (ia < 0 || ib < 0) { snprintf(err, errcap, "道路 %lld 引用了不存在的城市。", roads[i].id); goto fail; }
        if (graph_add_edge(g, (int)roads[i].id, ia, ib, roads[i].cost, roads[i].note, &ce) != 0) { snprintf(err, errcap, "道路记录无效：%s", ce.message); goto fail; }
    }
    if (graph_validate(g, &ce) != 0) { snprintf(err, errcap, "图数据无效：%s", ce.message); goto fail; }
    *cities_out = cities; *roads_out = roads; *nc_out = nc; *nr_out = nr; return 0;
fail:
    free(cities); free(roads); graph_free(g); return -1;
}

static void append_city_record(StrBuf *sb, const CityRecord *c, int index, int include_index) {
    sb_append_char(sb, '{');
    if (include_index) sb_appendf(sb, "\"index\":%d,", index);
    sb_appendf(sb, "\"id\":%lld,\"code\":", c->id); sb_append_json_string(sb, c->code);
    sb_append(sb, ",\"name\":"); sb_append_json_string(sb, c->name);
    sb_appendf(sb, ",\"x\":%.2f,\"y\":%.2f,\"description\":", c->x, c->y); sb_append_json_string(sb, c->description);
    sb_append(sb, ",\"created_at\":"); sb_append_json_string(sb, c->created_at); sb_append(sb, ",\"updated_at\":"); sb_append_json_string(sb, c->updated_at);
    sb_append_char(sb, '}');
}
static void append_road_record(StrBuf *sb, const RoadRecord *r, const Graph *g, int include_indices) {
    sb_append_char(sb, '{');
    sb_appendf(sb, "\"id\":%lld,\"city_a_id\":%lld,\"city_b_id\":%lld,", r->id, r->city_a_id, r->city_b_id);
    if (include_indices) { int ia = g ? graph_find_vertex_by_id(g, (int)r->city_a_id) : -1, ib = g ? graph_find_vertex_by_id(g, (int)r->city_b_id) : -1; sb_appendf(sb, "\"u_index\":%d,\"v_index\":%d,", ia, ib); }
    sb_append(sb, "\"a_code\":"); sb_append_json_string(sb, r->a_code); sb_append(sb, ",\"a_name\":"); sb_append_json_string(sb, r->a_name);
    sb_append(sb, ",\"b_code\":"); sb_append_json_string(sb, r->b_code); sb_append(sb, ",\"b_name\":"); sb_append_json_string(sb, r->b_name);
    sb_appendf(sb, ",\"cost\":%.2f,\"note\":", r->cost); sb_append_json_string(sb, r->note);
    sb_append(sb, ",\"created_at\":"); sb_append_json_string(sb, r->created_at); sb_append(sb, ",\"updated_at\":"); sb_append_json_string(sb, r->updated_at); sb_append_char(sb, '}');
}
static void append_stats(StrBuf *sb, const Graph *g, const int *labels, int comp_count, int connected, const char *fingerprint) {
    sb_appendf(sb, "{\"city_count\":%d,\"road_count\":%d,\"connected\":%s,\"component_count\":%d,\"fingerprint\":", g->n, g->m, connected ? "true" : "false", comp_count);
    sb_append_json_string(sb, fingerprint); sb_append(sb, ",\"vertex_component\":[");
    for (int i = 0; i < g->n; i++) { if (i) sb_append_char(sb, ','); sb_appendf(sb, "%d", labels ? labels[i] : 0); }
    sb_append(sb, "]}");
}

static const char *kind_from_summary(const RunSummary *s) { return s->city_count == 0 ? "empty" : (s->city_count == 1 ? "trivial" : (s->connected ? "mst" : "msf")); }
static const char *algorithm_label_from_name(const char *name) { return strcmp(name, "prim") == 0 ? "Prim（邻接表 + 小顶堆）" : "Kruskal（边排序 + 并查集）"; }

static void append_summary_json(StrBuf *sb, const RunSummary *s) {
    sb_append(sb, "{"); sb_appendf(sb, "\"id\":%lld,\"algorithm\":", s->id);  sb_append_json_string(sb, s->algorithm);
    sb_append(sb, ",\"algorithm_label\":"); sb_append_json_string(sb, algorithm_label_from_name(s->algorithm));
    sb_append(sb, ",\"start_city_id\":"); if (s->has_start) sb_appendf(sb, "%lld", s->start_city_id); else sb_append(sb, "null");
    sb_append(sb, ",\"start_city_name\":"); if (s->has_start) sb_append_json_string(sb, s->start_city_name); else sb_append(sb, "null");
    sb_appendf(sb, ",\"city_count\":%d,\"road_count\":%d,\"connected\":%s,\"component_count\":%d,\"selected_count\":%d,\"total_cost\":%.2f", s->city_count, s->road_count, s->connected ? "true" : "false", s->component_count, s->selected_count, s->total_cost);
    sb_appendf(sb, ",\"elapsed_ns\":%llu,\"elapsed_ms\":%.6f,\"operation_count\":%llu,\"comparison_count\":%llu", s->elapsed_ns, (double)s->elapsed_ns / 1000000.0, s->operation_count, s->comparison_count);
    sb_append(sb, ",\"graph_fingerprint\":"); sb_append_json_string(sb, s->graph_fingerprint);
    sb_append(sb, ",\"result_kind\":"); sb_append_json_string(sb, kind_from_summary(s));
    sb_append(sb, ",\"message\":"); sb_append_json_string(sb, s->message);
    sb_append(sb, ",\"created_at\":"); sb_append_json_string(sb, s->created_at); sb_append_char(sb, '}');
}

static void summary_from_result(RunSummary *s, long long id, const char *created_at, const Graph *g, const AlgoResult *r) {
    memset(s, 0, sizeof(*s)); s->id = id; snprintf(s->algorithm, sizeof(s->algorithm), "%s", algorithm_name(r->algorithm));
    s->city_count = r->n; s->road_count = r->m; s->connected = r->connected; s->component_count = r->component_count; s->selected_count = r->selected_count;
    s->total_cost = r->total_cost; s->elapsed_ns = r->elapsed_ns; s->operation_count = r->operation_count; s->comparison_count = r->comparison_count;
    graph_fingerprint_hex(g, s->graph_fingerprint); snprintf(s->message, sizeof(s->message), "%s", r->message); snprintf(s->created_at, sizeof(s->created_at), "%s", created_at ? created_at : "");
    if (r->algorithm == ALGORITHM_PRIM && r->start_index >= 0 && r->start_index < g->n) { s->has_start = 1; s->start_city_id = g->vertices[r->start_index].id; snprintf(s->start_city_name, sizeof(s->start_city_name), "%s", g->vertices[r->start_index].name); }
}

/* ---------- input validation helpers ---------- */
static int parse_positive_id(const char *s, long long *out) {
    if (!s || !*s) return 0; for (const char *p = s; *p; p++) if (!isdigit((unsigned char)*p)) return 0;
    errno = 0; char *end = NULL; unsigned long long v = strtoull(s, &end, 10); if (errno || !end || *end || v == 0 || v > 9007199254740991ULL) return 0; *out = (long long)v; return 1;
}
static int uri_id_route(const char *path, const char *base, long long *id, const char **tail) {
    size_t bl = strlen(base); if (strncmp(path, base, bl) != 0) return 0;
    const char *p = path + bl; if (*p == '/') p++; if (!*p) return 0;
    const char *q = p; while (*q && *q != '/') q++; { size_t n = (size_t)(q - p); if (n == 0 || n > 20) return 0; char tmp[24]; memcpy(tmp, p, n); tmp[n] = 0; if (!parse_positive_id(tmp, id)) return 0; }
    if (tail) *tail = q; return 1;
}
typedef struct { char code[CW_CODE_CAP]; char name[CW_NAME_CAP]; char description[CW_DESC_CAP]; double x, y; } CityInput;
typedef struct { long long a_id, b_id; double cost; char note[CW_NOTE_CAP]; } RoadInput;

static int validate_city_input(const JsonValue *obj, CityInput *in, const char **field, char *msg, size_t msgcap) {
    memset(in, 0, sizeof(*in)); const JsonValue *v; const char *s;
    v = json_object_get(obj, "code"); s = json_string(v); if (!s) { *field = "code"; snprintf(msg, msgcap, "城市编码是必填字符串。"); return 0; }
    if (trim_to(s, in->code, sizeof(in->code)) < 0 || !code_valid(in->code)) { *field = "code"; snprintf(msg, msgcap, "城市编码须为 2~16 位字母、数字、下划线或连字符。"); return 0; }
    v = json_object_get(obj, "name"); s = json_string(v); if (!s) { *field = "name"; snprintf(msg, msgcap, "城市名称是必填字符串。"); return 0; }
    if (trim_to(s, in->name, sizeof(in->name)) < 0) { *field = "name"; snprintf(msg, msgcap, "城市名称过长或编码无效。"); return 0; }
    { int n = utf8_chars(in->name); if (n < 1 || n > 80) { *field = "name"; snprintf(msg, msgcap, "城市名称长度须为 1~80 个字符。"); return 0; } }
    v = json_object_get(obj, "x"); if (!json_number(v, &in->x) || !isfinite(in->x) || in->x < 0.0 || in->x > 1000.0) { *field = "x"; snprintf(msg, msgcap, "横坐标 X 必须是 0~1000 内的有限数。"); return 0; }
    v = json_object_get(obj, "y"); if (!json_number(v, &in->y) || !isfinite(in->y) || in->y < 0.0 || in->y > 640.0) { *field = "y"; snprintf(msg, msgcap, "纵坐标 Y 必须是 0~640 内的有限数。"); return 0; }
    in->x = quantize2(in->x); in->y = quantize2(in->y);
    v = json_object_get(obj, "description"); if (!v || v->type == JSON_NULL) in->description[0] = 0; else { s = json_string(v); if (!s) { *field = "description"; snprintf(msg, msgcap, "城市简介必须是字符串。"); return 0; } if (trim_to(s, in->description, sizeof(in->description)) < 0 || utf8_chars(in->description) > 500) { *field = "description"; snprintf(msg, msgcap, "城市简介不得超过 500 个字符。"); return 0; } }
    return 1;
}
static int validate_coords(const JsonValue *obj, double *x, double *y, const char **field, char *msg, size_t msgcap) {
    if (!json_number(json_object_get(obj, "x"), x) || !isfinite(*x) || *x < 0.0 || *x > 1000.0) { *field = "x"; snprintf(msg, msgcap, "横坐标 X 必须是 0~1000 内的有限数。"); return 0; }
    if (!json_number(json_object_get(obj, "y"), y) || !isfinite(*y) || *y < 0.0 || *y > 640.0) { *field = "y"; snprintf(msg, msgcap, "纵坐标 Y 必须是 0~640 内的有限数。"); return 0; }
    *x = quantize2(*x); *y = quantize2(*y); return 1;
}
static int validate_road_input(const JsonValue *obj, RoadInput *in, const char **field, char *msg, size_t msgcap) {
    memset(in, 0, sizeof(*in)); long long a = 0, b = 0;
    if (!json_int(json_object_get(obj, "city_a_id"), &a) || a <= 0) { *field = "city_a_id"; snprintf(msg, msgcap, "起点城市 ID 必须是正整数。"); return 0; }
    if (!json_int(json_object_get(obj, "city_b_id"), &b) || b <= 0) { *field = "city_b_id"; snprintf(msg, msgcap, "终点城市 ID 必须是正整数。"); return 0; }
    if (a == b) { *field = "endpoints"; snprintf(msg, msgcap, "道路的两端不能是同一座城市（自环被拒绝）。"); return 0; }
    if (a > b) { long long t = a; a = b; b = t; } in->a_id = a; in->b_id = b;
    if (!json_number(json_object_get(obj, "cost"), &in->cost) || !isfinite(in->cost) || in->cost <= 0.0) { *field = "cost"; snprintf(msg, msgcap, "道路成本必须是大于 0 的有限数。"); return 0; }
    if (in->cost > COST_MAX) { *field = "cost"; snprintf(msg, msgcap, "道路成本不能超过 %.2f 万元。", COST_MAX); return 0; }
    in->cost = quantize2(in->cost); if (in->cost <= 0.0) { *field = "cost"; snprintf(msg, msgcap, "道路成本按分保留两位小数后必须大于 0。"); return 0; }
    const JsonValue *v = json_object_get(obj, "note"); if (!v || v->type == JSON_NULL) in->note[0] = 0; else { const char *s = json_string(v); if (!s) { *field = "note"; snprintf(msg, msgcap, "道路备注必须是字符串。"); return 0; } if (trim_to(s, in->note, sizeof(in->note)) < 0 || utf8_chars(in->note) > 255) { *field = "note"; snprintf(msg, msgcap, "道路备注不得超过 255 个字符。"); return 0; } }
    return 1;
}

static void handle_health(AppContext *app, struct mg_connection *c) {
    char err[512]; err[0] = 0; DbResult rc = db_ensure(app->db, err, sizeof(err));
    if (rc != DB_OK) { send_error(c, 503, "DB_UNAVAILABLE", err[0] ? err : app->db->last_error); return; }
    long long ci = 0, ro = 0, ru = 0; rc = db_get_counts(app->db, &ci, &ro, &ru, err, sizeof(err)); if (rc != DB_OK) { send_error(c, 503, "DB_UNAVAILABLE", err); return; }
    StrBuf sb; sb_init(&sb); char now[40]; now_local_string(now, sizeof(now));
    sb_append(&sb, "{\"ok\":true,\"status\":\"ok\",\"service\":\"城市通信网络布线优化系统\",\"version\":\"1.0.0\",\"database\":{\"connected\":true,\"name\":"); sb_append_json_string(&sb, app->cfg->db_name);
    sb_append(&sb, ",\"server_version\":"); sb_append_json_string(&sb, db_server_version(app->db)); sb_append(&sb, ",\"schema_ok\":true,\"charset\":\"utf8mb4\"},\"counts\":");
    sb_appendf(&sb, "{\"cities\":%lld,\"roads\":%lld,\"runs\":%lld},\"server_time\":", ci, ro, ru); sb_append_json_string(&sb, now); sb_append_char(&sb, '}');
    char *out = sb_detach(&sb); if (!out) { send_error(c, 500, "OUT_OF_MEMORY", "内存不足。"); return; } send_json_text(c, 200, out); free(out);
}

static void handle_dashboard(AppContext *app, struct mg_connection *c) {
    Graph g; CityRecord *cities = NULL; RoadRecord *roads = NULL; size_t nc = 0, nr = 0; char err[512];
    if (load_graph_records(app, &g, &cities, &roads, &nc, &nr, err, sizeof(err)) != 0) { send_db_failure(c, "读取网络图"); return; }
    int *labels = NULL, cc = 0, connected = 0; char fp[17];
    if (compute_graph_stats(&g, &labels, &cc, &connected, fp) != 0) { free_graph_records(cities, roads); graph_free(&g); send_error(c, 500, "INTERNAL_ERROR", "计算连通分量失败，内存不足。"); return; }
    RunSummary *runs = NULL; size_t rcount = 0; DbResult rc = db_list_runs(app->db, 20, &runs, &rcount, err, sizeof(err));
    if (rc != DB_OK) { free(labels); free_graph_records(cities, roads); graph_free(&g); log_db_failure("dashboard runs", app->db); send_db_failure(c, "读取历史方案"); return; }
    RunSummary *latest_k = NULL, *latest_p = NULL; for (size_t i = 0; i < rcount; i++) { if (!latest_k && strcmp(runs[i].algorithm, "kruskal") == 0) latest_k = &runs[i]; if (!latest_p && strcmp(runs[i].algorithm, "prim") == 0) latest_p = &runs[i]; if (latest_k && latest_p) break; }
    StrBuf sb; sb_init(&sb); sb_append(&sb, "{\"ok\":true,\"stats\":"); append_stats(&sb, &g, labels, cc, connected, fp);
    sb_append(&sb, ",\"recent_runs\":["); for (size_t i = 0; i < rcount && i < 5; i++) { if (i) sb_append_char(&sb, ','); append_summary_json(&sb, &runs[i]); }
    sb_append(&sb, "],\"latest_by_algorithm\":{\"kruskal\":"); if (latest_k) append_summary_json(&sb, latest_k); else sb_append(&sb, "null"); sb_append(&sb, ",\"prim\":"); if (latest_p) append_summary_json(&sb, latest_p); else sb_append(&sb, "null"); sb_append(&sb, "},\"database\":{\"connected\":true,\"name\":"); sb_append_json_string(&sb, app->cfg->db_name); sb_append(&sb, ",\"server_version\":"); sb_append_json_string(&sb, db_server_version(app->db)); sb_append(&sb, "}}");
    char *out = sb_detach(&sb); free(labels); free_graph_records(cities, roads); graph_free(&g); free(runs); if (!out) { send_error(c, 500, "OUT_OF_MEMORY", "内存不足。"); return; } send_json_text(c, 200, out); free(out);
}

static void handle_get_graph(AppContext *app, struct mg_connection *c) {
    Graph g; CityRecord *cities = NULL; RoadRecord *roads = NULL; size_t nc = 0, nr = 0; char err[512];
    if (load_graph_records(app, &g, &cities, &roads, &nc, &nr, err, sizeof(err)) != 0) { send_db_failure(c, "读取网络图"); return; }
    int *labels = NULL, cc = 0, connected = 0; char fp[17];
    if (compute_graph_stats(&g, &labels, &cc, &connected, fp) != 0) { free_graph_records(cities, roads); graph_free(&g); send_error(c, 500, "INTERNAL_ERROR", "计算连通分量失败，内存不足。"); return; }
    StrBuf sb; sb_init(&sb); sb_append(&sb, "{\"ok\":true,\"cities\":["); for (size_t i = 0; i < nc; i++) { if (i) sb_append_char(&sb, ','); append_city_record(&sb, &cities[i], (int)i, 1); }
    sb_append(&sb, "],\"roads\":["); for (size_t i = 0; i < nr; i++) { if (i) sb_append_char(&sb, ','); append_road_record(&sb, &roads[i], &g, 1); }
    sb_append(&sb, "],\"stats\":"); append_stats(&sb, &g, labels, cc, connected, fp); sb_append_char(&sb, '}');
    char *out = sb_detach(&sb); free(labels); free_graph_records(cities, roads); graph_free(&g); if (!out) { send_error(c, 500, "OUT_OF_MEMORY", "内存不足。"); return; } send_json_text(c, 200, out); free(out);
}

static void handle_list_cities(AppContext *app, struct mg_connection *c) {
    CityRecord *cities = NULL; size_t n = 0; char err[512]; DbResult rc = db_list_cities(app->db, &cities, &n, err, sizeof(err));
    if (rc != DB_OK) { log_db_failure("list cities", app->db); send_db_failure(c, "读取城市"); return; }
    StrBuf sb; sb_init(&sb); sb_append(&sb, "{\"ok\":true,\"count\":"); sb_appendf(&sb, "%zu,\"cities\":[", n);
    for (size_t i = 0; i < n; i++) { if (i) sb_append_char(&sb, ','); append_city_record(&sb, &cities[i], (int)i, 0); } sb_append(&sb, "]}");
    char *out = sb_detach(&sb); free(cities); if (!out) { send_error(c, 500, "OUT_OF_MEMORY", "内存不足。"); return; } send_json_text(c, 200, out); free(out);
}

static void handle_create_city(AppContext *app, struct mg_connection *c, struct mg_http_message *hm) {
    JsonValue *body = parse_body_object(app, c, hm); if (!body) return; CityInput in; const char *field = ""; char msg[300];
    if (!validate_city_input(body, &in, &field, msg, sizeof(msg))) { json_free(body); send_error_field(c, 400, "VALIDATION_ERROR", msg, field); return; } json_free(body);
    long long id = 0; char err[512]; DbResult rc = db_create_city(app->db, in.code, in.name, in.x, in.y, in.description, &id, err, sizeof(err));
    if (rc == DB_ERR_CONFLICT) { send_error_field(c, 409, "CITY_EXISTS", "城市编码或名称已存在；两者均须唯一。", "code"); return; }
    if (rc != DB_OK) { log_db_failure("create city", app->db); send_db_failure(c, "新增城市"); return; }
    char out[256]; snprintf(out, sizeof(out), "{\"ok\":true,\"id\":%lld,\"message\":\"城市已创建并写入 MySQL。\"}", id); send_json_text(c, 201, out);
}
static void handle_update_city(AppContext *app, struct mg_connection *c, struct mg_http_message *hm, long long id) {
    JsonValue *body = parse_body_object(app, c, hm); if (!body) return; CityInput in; const char *field = ""; char msg[300];
    if (!validate_city_input(body, &in, &field, msg, sizeof(msg))) { json_free(body); send_error_field(c, 400, "VALIDATION_ERROR", msg, field); return; } json_free(body);
    char err[512]; DbResult rc = db_update_city(app->db, id, in.code, in.name, in.x, in.y, in.description, err, sizeof(err));
    if (rc == DB_ERR_NOT_FOUND) { send_error(c, 404, "CITY_NOT_FOUND", "要编辑的城市不存在。"); return; }
    if (rc == DB_ERR_CONFLICT) { send_error_field(c, 409, "CITY_EXISTS", "城市编码或名称已被其他城市使用。", "code"); return; }
    if (rc != DB_OK) { log_db_failure("update city", app->db); send_db_failure(c, "更新城市"); return; }
    send_json_text(c, 200, "{\"ok\":true,\"message\":\"城市信息已更新。\"}");
}
static void handle_update_city_position(AppContext *app, struct mg_connection *c, struct mg_http_message *hm, long long id) {
    JsonValue *body = parse_body_object(app, c, hm); if (!body) return; double x = 0, y = 0; const char *field = ""; char msg[300];
    if (!validate_coords(body, &x, &y, &field, msg, sizeof(msg))) { json_free(body); send_error_field(c, 400, "VALIDATION_ERROR", msg, field); return; } json_free(body);
    char err[512]; DbResult rc = db_update_city_position(app->db, id, x, y, err, sizeof(err));
    if (rc == DB_ERR_NOT_FOUND) { send_error(c, 404, "CITY_NOT_FOUND", "要移动的城市不存在。"); return; }
    if (rc != DB_OK) { log_db_failure("move city", app->db); send_db_failure(c, "保存城市坐标"); return; }
    char out[200]; snprintf(out, sizeof(out), "{\"ok\":true,\"message\":\"坐标已保存：X=%.2f，Y=%.2f。\",\"x\":%.2f,\"y\":%.2f}", x, y, x, y); send_json_text(c, 200, out);
}
static void handle_delete_city(AppContext *app, struct mg_connection *c, long long id) {
    char err[512]; int removed = 0; DbResult rc = db_delete_city(app->db, id, &removed, err, sizeof(err));
    if (rc == DB_ERR_NOT_FOUND) { send_error(c, 404, "CITY_NOT_FOUND", "要删除的城市不存在。"); return; }
    if (rc != DB_OK) { log_db_failure("delete city", app->db); send_db_failure(c, "删除城市"); return; }
    char out[256]; snprintf(out, sizeof(out), "{\"ok\":true,\"removed_roads\":%d,\"message\":\"城市及 %d 条关联道路已在同一事务中删除。\"}", removed, removed); send_json_text(c, 200, out);
}

static void handle_list_roads(AppContext *app, struct mg_connection *c) {
    RoadRecord *roads = NULL; size_t n = 0; char err[512]; DbResult rc = db_list_roads(app->db, &roads, &n, err, sizeof(err));
    if (rc != DB_OK) { log_db_failure("list roads", app->db); send_db_failure(c, "读取道路"); return; }
    StrBuf sb; sb_init(&sb); sb_appendf(&sb, "{\"ok\":true,\"count\":%zu,\"roads\":[", n);
    for (size_t i = 0; i < n; i++) { if (i) sb_append_char(&sb, ','); append_road_record(&sb, &roads[i], NULL, 0); } sb_append(&sb, "]}");
    char *out = sb_detach(&sb); free(roads); if (!out) { send_error(c, 500, "OUT_OF_MEMORY", "内存不足。"); return; } send_json_text(c, 200, out); free(out);
}
static void handle_create_road(AppContext *app, struct mg_connection *c, struct mg_http_message *hm) {
    JsonValue *body = parse_body_object(app, c, hm); if (!body) return; RoadInput in; const char *field = ""; char msg[300];
    if (!validate_road_input(body, &in, &field, msg, sizeof(msg))) { json_free(body); send_error_field(c, 400, "VALIDATION_ERROR", msg, field); return; } json_free(body);
    long long id = 0; char err[512]; DbResult rc = db_create_road(app->db, in.a_id, in.b_id, in.cost, in.note, &id, err, sizeof(err));
    if (rc == DB_ERR_CONFLICT) { send_error_field(c, 409, "ROAD_EXISTS", "同一无序城市对之间仅允许一条道路；请编辑已有道路或更换端点。", "endpoints"); return; }
    if (rc == DB_ERR_FK_MISSING) { send_error_field(c, 400, "CITY_NOT_FOUND", "起点或终点城市不存在。", "endpoints"); return; }
    if (rc != DB_OK) { log_db_failure("create road", app->db); send_db_failure(c, "新增道路"); return; }
    char out[256]; snprintf(out, sizeof(out), "{\"ok\":true,\"id\":%lld,\"message\":\"道路已创建；无序城市对已按城市 ID 规范化。\"}", id); send_json_text(c, 201, out);
}
static void handle_update_road(AppContext *app, struct mg_connection *c, struct mg_http_message *hm, long long id) {
    JsonValue *body = parse_body_object(app, c, hm); if (!body) return; RoadInput in; const char *field = ""; char msg[300];
    if (!validate_road_input(body, &in, &field, msg, sizeof(msg))) { json_free(body); send_error_field(c, 400, "VALIDATION_ERROR", msg, field); return; } json_free(body);
    char err[512]; DbResult rc = db_update_road(app->db, id, in.a_id, in.b_id, in.cost, in.note, err, sizeof(err));
    if (rc == DB_ERR_NOT_FOUND) { send_error(c, 404, "ROAD_NOT_FOUND", "要编辑的道路不存在。"); return; }
    if (rc == DB_ERR_CONFLICT) { send_error_field(c, 409, "ROAD_EXISTS", "修改后的无序城市对与另一条道路重复。", "endpoints"); return; }
    if (rc == DB_ERR_FK_MISSING) { send_error_field(c, 400, "CITY_NOT_FOUND", "起点或终点城市不存在。", "endpoints"); return; }
    if (rc != DB_OK) { log_db_failure("update road", app->db); send_db_failure(c, "更新道路"); return; }
    send_json_text(c, 200, "{\"ok\":true,\"message\":\"道路信息已更新。\"}");
}
static void handle_delete_road(AppContext *app, struct mg_connection *c, long long id) {
    char err[512]; DbResult rc = db_delete_road(app->db, id, err, sizeof(err));
    if (rc == DB_ERR_NOT_FOUND) { send_error(c, 404, "ROAD_NOT_FOUND", "要删除的道路不存在。"); return; }
    if (rc != DB_OK) { log_db_failure("delete road", app->db); send_db_failure(c, "删除道路"); return; }
    send_json_text(c, 200, "{\"ok\":true,\"message\":\"道路已删除。\"}");
}
/* ---------- optimization and history ---------- */
static void handle_optimize(AppContext *app, struct mg_connection *c, struct mg_http_message *hm) {
    JsonValue *body = parse_body_object(app, c, hm); if (!body) return;
    const char *alg_name = "both"; const JsonValue *av = json_object_get(body, "algorithm");
    if (av && av->type != JSON_NULL) { const char *s = json_string(av); if (!s || (strcmp(s, "kruskal") != 0 && strcmp(s, "prim") != 0 && strcmp(s, "both") != 0)) { json_free(body); send_error_field(c, 400, "VALIDATION_ERROR", "algorithm 必须是 kruskal、prim 或 both。", "algorithm"); return; } alg_name = s; }
    int has_start = 0; long long requested_start_id = 0; const JsonValue *sv = json_object_get(body, "start_city_id");
    if (sv && sv->type != JSON_NULL) { if (!json_int(sv, &requested_start_id) || requested_start_id <= 0) { json_free(body); send_error_field(c, 400, "VALIDATION_ERROR", "start_city_id 必须是正整数或 null。", "start_city_id"); return; } has_start = 1; }
    char alg_hold[16]; snprintf(alg_hold, sizeof(alg_hold), "%s", alg_name); json_free(body);
    Graph g; CityRecord *cities = NULL; RoadRecord *roads = NULL; size_t nc = 0, nr = 0; char err[512];
    if (load_graph_records(app, &g, &cities, &roads, &nc, &nr, err, sizeof(err)) != 0) { fprintf(stderr, "[graph] %s\n", err); send_db_failure(c, "读取网络图"); return; }
    int wants_prim = (strcmp(alg_hold, "both") == 0 || strcmp(alg_hold, "prim") == 0);
    int wants_kruskal = (strcmp(alg_hold, "both") == 0 || strcmp(alg_hold, "kruskal") == 0);
    int prim_start = -1;
    if (wants_prim && g.n > 0) {
        if (has_start) { prim_start = graph_find_vertex_by_id(&g, (int)requested_start_id); if (requested_start_id > INT_MAX || prim_start < 0) { free_graph_records(cities, roads); graph_free(&g); send_error_field(c, 400, "VALIDATION_ERROR", "指定的起点城市不存在于当前图中。", "start_city_id"); return; } }
        else prim_start = 0;
    }
    StrBuf out; sb_init(&out); sb_append(&out, "{\"ok\":true,\"runs\":[");
    Algorithm order[2]; int count = 0; if (wants_kruskal) order[count++] = ALGORITHM_KRUSKAL; if (wants_prim) order[count++] = ALGORITHM_PRIM;
    for (int ai = 0; ai < count; ai++) {
        AlgoResult res; CwError ce; cw_error_clear(&ce); int arc = algorithm_run(&g, order[ai], order[ai] == ALGORITHM_PRIM ? prim_start : -1, 1, &res, &ce);
        if (arc != 0) { char m[300]; snprintf(m, sizeof(m), "算法执行失败：%s", ce.message); sb_free(&out); free_graph_records(cities, roads); graph_free(&g); send_error(c, 500, "ALGORITHM_FAILED", m); return; }
        char *rjson = serialize_result_json(&g, &res); if (!rjson) { algo_result_free(&res); sb_free(&out); free_graph_records(cities, roads); graph_free(&g); send_error(c, 500, "OUT_OF_MEMORY", "生成算法结果 JSON 时内存不足。"); return; }
        long long run_id = 0; char created[40] = ""; char derr[512]; DbResult drc = db_insert_run(app->db, &g, &res, rjson, &run_id, created, sizeof(created), derr, sizeof(derr));
        if (drc != DB_OK) { log_db_failure("insert run", app->db); free(rjson); algo_result_free(&res); sb_free(&out); free_graph_records(cities, roads); graph_free(&g); send_db_failure(c, "保存优化运行"); return; }
        RunSummary sum; summary_from_result(&sum, run_id, created, &g, &res);
        if (ai) sb_append_char(&out, ','); sb_appendf(&out, "{\"run_id\":%lld,\"created_at\":", run_id); sb_append_json_string(&out, created); sb_append(&out, ",\"summary\":"); append_summary_json(&out, &sum); sb_append(&out, ",\"result\":"); sb_append(&out, rjson); sb_append_char(&out, '}');
        free(rjson); algo_result_free(&res);
    }
    sb_append(&out, "]}"); char *text = sb_detach(&out); free_graph_records(cities, roads); graph_free(&g);
    if (!text) { send_error(c, 500, "OUT_OF_MEMORY", "生成响应时内存不足。"); return; } send_json_text(c, 200, text); free(text);
}

static void handle_list_runs(AppContext *app, struct mg_connection *c, struct mg_http_message *hm) {
    int limit = 50; char lb[32]; memset(lb, 0, sizeof(lb)); int g = mg_http_get_var(&hm->query, "limit", lb, sizeof(lb));
    if (g > 0) { char *end = NULL; errno = 0; long v = strtol(lb, &end, 10); if (errno || !end || *end || v < 1 || v > 200) { send_error_field(c, 400, "VALIDATION_ERROR", "limit 必须是 1~200 的整数。", "limit"); return; } limit = (int)v; }
    RunSummary *runs = NULL; size_t count = 0; char err[512]; DbResult rc = db_list_runs(app->db, limit, &runs, &count, err, sizeof(err)); if (rc != DB_OK) { log_db_failure("list runs", app->db); send_db_failure(c, "读取历史方案"); return; }
    StrBuf sb; sb_init(&sb); sb_append(&sb, "{\"ok\":true,\"count\":"); sb_appendf(&sb, "%zu,\"runs\":[", count); for (size_t i = 0; i < count; i++) { if (i) sb_append_char(&sb, ','); append_summary_json(&sb, &runs[i]); } sb_append(&sb, "]}");
    char *out = sb_detach(&sb); free(runs); if (!out) { send_error(c, 500, "OUT_OF_MEMORY", "内存不足。"); return; } send_json_text(c, 200, out); free(out);
}
static void handle_get_run(AppContext *app, struct mg_connection *c, long long id) {
    RunSummary sum; char *result_json = NULL; char err[512]; DbResult rc = db_get_run(app->db, id, &sum, &result_json, err, sizeof(err));
    if (rc == DB_ERR_NOT_FOUND) { send_error(c, 404, "RUN_NOT_FOUND", "历史运行不存在。"); return; }
    if (rc != DB_OK) { log_db_failure("get run", app->db); send_db_failure(c, "读取历史快照"); return; }
    StrBuf sb; sb_init(&sb); sb_append(&sb, "{\"ok\":true,\"run\":"); append_summary_json(&sb, &sum); sb_append(&sb, ",\"result\":"); sb_append(&sb, result_json); sb_append_char(&sb, '}');
    char *out = sb_detach(&sb); free(result_json); if (!out) { send_error(c, 500, "OUT_OF_MEMORY", "内存不足。"); return; } send_json_text(c, 200, out); free(out);
}
static void handle_delete_run(AppContext *app, struct mg_connection *c, long long id) {
    char err[512]; DbResult rc = db_delete_run(app->db, id, err, sizeof(err));
    if (rc == DB_ERR_NOT_FOUND) { send_error(c, 404, "RUN_NOT_FOUND", "要删除的历史运行不存在。"); return; }
    if (rc != DB_OK) { log_db_failure("delete run", app->db); send_db_failure(c, "删除历史运行"); return; }
    send_json_text(c, 200, "{\"ok\":true,\"message\":\"历史运行记录及其选中边快照已删除。\"}");
}

static int require_confirm(AppContext *app, struct mg_connection *c, struct mg_http_message *hm, const char *expected, const char *purpose, JsonValue **out_body) {
    JsonValue *body = parse_body_object(app, c, hm); if (!body) return 0;
    const char *confirm = json_string(json_object_get(body, "confirm"));
    if (!confirm || strcmp(confirm, expected) != 0) { json_free(body); send_error_field(c, 400, "CONFIRMATION_REQUIRED", purpose, "confirm"); return 0; }
    *out_body = body; return 1;
}

static void handle_admin_clear(AppContext *app, struct mg_connection *c, struct mg_http_message *hm) {
    JsonValue *body = NULL; if (!require_confirm(app, c, hm, "CLEAR", "清空全部数据需要确认令牌 CLEAR。", &body)) return; json_free(body); char err[512];
    DbResult rc = db_clear_all(app->db, err, sizeof(err)); if (rc != DB_OK) { log_db_failure("clear all", app->db); send_db_failure(c, "清空数据"); return; }
    send_json_text(c, 200, "{\"ok\":true,\"message\":\"城市、道路、历史运行与结果快照已全部清空。\",\"counts\":{\"cities\":0,\"roads\":0,\"runs\":0}}");
}
static void handle_admin_reset(AppContext *app, struct mg_connection *c, struct mg_http_message *hm) {
    JsonValue *body = NULL; if (!require_confirm(app, c, hm, "RESET", "恢复初始样例需要确认令牌 RESET。", &body)) return; json_free(body); char err[512];
    DbResult rc = db_replace_with_sample(app->db, 1, 0, err, sizeof(err)); if (rc != DB_OK) { log_db_failure("reset sample", app->db); send_db_failure(c, "恢复初始样例"); return; }
    long long ci = 0, ro = 0, ru = 0; rc = db_get_counts(app->db, &ci, &ro, &ru, err, sizeof(err)); if (rc != DB_OK) { send_db_failure(c, "读取数据统计"); return; }
    char out[512]; snprintf(out, sizeof(out), "{\"ok\":true,\"message\":\"已清空历史并恢复 12 城市 / 25 道路的连通样例。\",\"counts\":{\"cities\":%lld,\"roads\":%lld,\"runs\":%lld}}", ci, ro, ru); send_json_text(c, 200, out);
}
static void handle_sample_load(AppContext *app, struct mg_connection *c, struct mg_http_message *hm) {
    JsonValue *body = NULL; if (!require_confirm(app, c, hm, "LOAD", "导入样例会替换当前城市与道路，需要确认令牌 LOAD。", &body)) return;
    const char *kind = json_string(json_object_get(body, "kind")); int dis = -1; if (kind && strcmp(kind, "connected") == 0) dis = 0; else if (kind && strcmp(kind, "disconnected") == 0) dis = 1; if (dis < 0) { json_free(body); send_error_field(c, 400, "VALIDATION_ERROR", "kind 必须是 connected 或 disconnected。", "kind"); return; } json_free(body);
    char err[512]; DbResult rc = db_replace_with_sample(app->db, 0, dis, err, sizeof(err)); if (rc != DB_OK) { log_db_failure("load sample", app->db); send_db_failure(c, "导入样例数据"); return; }
    long long ci = 0, ro = 0, ru = 0; rc = db_get_counts(app->db, &ci, &ro, &ru, err, sizeof(err)); if (rc != DB_OK) { send_db_failure(c, "读取数据统计"); return; }
    StrBuf sb; sb_init(&sb); sb_append(&sb, "{\"ok\":true,\"message\":"); sb_append_json_string(&sb, dis ? "已导入非连通样例（10 城市 / 12 道路，2 个连通分量），历史运行快照保持不变。" : "已导入连通样例（12 城市 / 25 道路），历史运行快照保持不变。"); sb_appendf(&sb, ",\"counts\":{\"cities\":%lld,\"roads\":%lld,\"runs\":%lld},\"kind\":", ci, ro, ru); sb_append_json_string(&sb, dis ? "disconnected" : "connected"); sb_append_char(&sb, '}');
    char *out = sb_detach(&sb); if (!out) { send_error(c, 500, "OUT_OF_MEMORY", "内存不足。"); return; } send_json_text(c, 200, out); free(out);
}

static void handle_get_city(AppContext *app, struct mg_connection *c, long long id) {
    CityRecord *arr = NULL; size_t n = 0; char err[512]; DbResult rc = db_list_cities(app->db, &arr, &n, err, sizeof(err)); if (rc != DB_OK) { log_db_failure("get city", app->db); send_db_failure(c, "读取城市"); return; }
    int found = 0; for (size_t i = 0; i < n; i++) if (arr[i].id == id) { StrBuf sb; sb_init(&sb); sb_append(&sb, "{\"ok\":true,\"city\":"); append_city_record(&sb, &arr[i], (int)i, 1); sb_append_char(&sb, '}'); char *out = sb_detach(&sb); free(arr); if (!out) { send_error(c, 500, "OUT_OF_MEMORY", "内存不足。"); return; } send_json_text(c, 200, out); free(out); found = 1; break; }
    if (!found) { free(arr); send_error(c, 404, "CITY_NOT_FOUND", "城市不存在。"); }
}
static void handle_get_road(AppContext *app, struct mg_connection *c, long long id) {
    RoadRecord *arr = NULL; size_t n = 0; char err[512]; DbResult rc = db_list_roads(app->db, &arr, &n, err, sizeof(err)); if (rc != DB_OK) { log_db_failure("get road", app->db); send_db_failure(c, "读取道路"); return; }
    int found = 0; for (size_t i = 0; i < n; i++) if (arr[i].id == id) { StrBuf sb; sb_init(&sb); sb_append(&sb, "{\"ok\":true,\"road\":"); append_road_record(&sb, &arr[i], NULL, 0); sb_append_char(&sb, '}'); char *out = sb_detach(&sb); free(arr); if (!out) { send_error(c, 500, "OUT_OF_MEMORY", "内存不足。"); return; } send_json_text(c, 200, out); free(out); found = 1; break; }
    if (!found) { free(arr); send_error(c, 404, "ROAD_NOT_FOUND", "道路不存在。"); }
}

/* ---------- static web application ---------- */
static char *read_static_file(const char *root, const char *name, size_t *out_len) {
    char path[1400]; int n = snprintf(path, sizeof(path), "%s/%s", root && root[0] ? root : "web", name); if (n < 0 || (size_t)n >= sizeof(path)) return NULL;
    FILE *fp = fopen(path, "rb"); if (!fp) return NULL; if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; } long sz = ftell(fp); if (sz < 0 || sz > 8 * 1024 * 1024) { fclose(fp); return NULL; } rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1); if (!buf) { fclose(fp); return NULL; } size_t got = fread(buf, 1, (size_t)sz, fp); fclose(fp); if (got != (size_t)sz) { free(buf); return NULL; } buf[got] = 0; *out_len = got; return buf;
}
static void handle_static(AppContext *app, struct mg_connection *c, struct mg_http_message *hm) {
    if (!method_is(hm, "GET")) { send_method_not_allowed(c, "GET"); return; }
    char path[512]; if (hm->uri.len >= sizeof(path)) { send_error(c, 414, "URI_TOO_LONG", "请求路径过长。"); return; } memcpy(path, hm->uri.buf, hm->uri.len); path[hm->uri.len] = 0;
    const char *name = NULL, *ctype = NULL;
    if (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0) { name = "index.html"; ctype = "text/html; charset=utf-8"; }
    else if (strcmp(path, "/styles.css") == 0) { name = "styles.css"; ctype = "text/css; charset=utf-8"; }
    else if (strcmp(path, "/app.js") == 0) { name = "app.js"; ctype = "application/javascript; charset=utf-8"; }
    else if (strcmp(path, "/favicon.svg") == 0) { name = "favicon.svg"; ctype = "image/svg+xml"; }
    if (!name) { respond_bytes(c, 404, "text/plain; charset=utf-8", "404 Not Found\n", 14, 1); return; }
    size_t len = 0; char *body = read_static_file(app->web_root, name, &len); if (!body) { respond_bytes(c, 500, "text/plain; charset=utf-8", "Static file is missing. Check config.ini web_root / --web-root.\n", 66, 1); return; }
    respond_bytes(c, 200, ctype, body, len, 1); free(body);
}

static int local_host_ok(const struct mg_str *host) { if (!host || host->len == 0) return 1; const char *a = "127.0.0.1", *b = "localhost"; size_t al = 9, bl = 9; if (host->len >= al && memcmp(host->buf, a, al) == 0 && (host->len == al || host->buf[al] == ':')) return 1; if (host->len >= bl && memcmp(host->buf, b, bl) == 0 && (host->len == bl || host->buf[bl] == ':')) return 1; return 0; }
static int local_origin_ok(const struct mg_str *origin) { if (!origin || origin->len == 0) return 1; const char *a = "http://127.0.0.1", *b = "http://localhost"; size_t al = strlen(a), bl = strlen(b); if (origin->len >= al && memcmp(origin->buf, a, al) == 0 && (origin->len == al || origin->buf[al] == ':')) return 1; if (origin->len >= bl && memcmp(origin->buf, b, bl) == 0 && (origin->len == bl || origin->buf[bl] == ':')) return 1; return 0; }

void api_handle(AppContext *app, struct mg_connection *c, struct mg_http_message *hm) {
    char path[512]; if (hm->uri.len >= sizeof(path)) { send_error(c, 414, "URI_TOO_LONG", "请求路径过长。"); return; } memcpy(path, hm->uri.buf, hm->uri.len); path[hm->uri.len] = 0;
    size_t pl = strlen(path); if (pl > 1 && path[pl - 1] == '/') path[pl - 1] = 0;
    if (!local_host_ok(mg_http_get_header(hm, "Host"))) { send_error(c, 403, "FORBIDDEN_HOST", "仅允许通过 127.0.0.1 或 localhost 访问本系统。"); return; }
    if (!local_origin_ok(mg_http_get_header(hm, "Origin"))) { send_error(c, 403, "FORBIDDEN_ORIGIN", "仅允许本机同源页面调用 API。"); return; }
    if (strncmp(path, "/api/", 5) != 0) { handle_static(app, c, hm); return; }
    if (strcmp(path, "/api/health") == 0) { if (!method_is(hm, "GET")) { send_method_not_allowed(c, "GET"); return; } handle_health(app, c); return; }
    { char derr[512]; DbResult erc = db_ensure(app->db, derr, sizeof(derr)); if (erc != DB_OK) { send_error(c, 503, "DB_UNAVAILABLE", derr[0] ? derr : app->db->last_error); return; } }

    if (strcmp(path, "/api/dashboard") == 0) { if (!method_is(hm, "GET")) { send_method_not_allowed(c, "GET"); return; } handle_dashboard(app, c); return; }
    if (strcmp(path, "/api/graph") == 0) { if (!method_is(hm, "GET")) { send_method_not_allowed(c, "GET"); return; } handle_get_graph(app, c); return; }
    if (strcmp(path, "/api/cities") == 0) {
        if (method_is(hm, "GET")) { handle_list_cities(app, c); return; }
        if (method_is(hm, "POST")) { handle_create_city(app, c, hm); return; }
        send_method_not_allowed(c, "GET, POST"); return;
    }
    if (strcmp(path, "/api/roads") == 0) {
        if (method_is(hm, "GET")) { handle_list_roads(app, c); return; }
        if (method_is(hm, "POST")) { handle_create_road(app, c, hm); return; }
        send_method_not_allowed(c, "GET, POST"); return;
    }
    if (strcmp(path, "/api/optimize") == 0) { if (!method_is(hm, "POST")) { send_method_not_allowed(c, "POST"); return; } handle_optimize(app, c, hm); return; }
    if (strcmp(path, "/api/runs") == 0) { if (!method_is(hm, "GET")) { send_method_not_allowed(c, "GET"); return; } handle_list_runs(app, c, hm); return; }
    if (strcmp(path, "/api/admin/clear") == 0) { if (!method_is(hm, "POST")) { send_method_not_allowed(c, "POST"); return; } handle_admin_clear(app, c, hm); return; }
    if (strcmp(path, "/api/admin/reset") == 0) { if (!method_is(hm, "POST")) { send_method_not_allowed(c, "POST"); return; } handle_admin_reset(app, c, hm); return; }
    if (strcmp(path, "/api/samples/load") == 0) { if (!method_is(hm, "POST")) { send_method_not_allowed(c, "POST"); return; } handle_sample_load(app, c, hm); return; }

    long long id = 0; const char *tail = NULL;
    if (uri_id_route(path, "/api/runs", &id, &tail) && tail[0] == 0) {
        if (method_is(hm, "GET")) { handle_get_run(app, c, id); return; }
        if (method_is(hm, "DELETE")) { handle_delete_run(app, c, id); return; }
        send_method_not_allowed(c, "GET, DELETE"); return;
    }
    if (uri_id_route(path, "/api/cities", &id, &tail)) {
        if (strcmp(tail, "/position") == 0) { if (method_is(hm, "PATCH") || method_is(hm, "PUT")) { handle_update_city_position(app, c, hm, id); return; } send_method_not_allowed(c, "PATCH"); return; }        if (tail[0] == 0) { if (method_is(hm, "GET")) { handle_get_city(app, c, id); return; } if (method_is(hm, "PUT")) { handle_update_city(app, c, hm, id); return; } if (method_is(hm, "DELETE")) { handle_delete_city(app, c, id); return; } send_method_not_allowed(c, "GET, PUT, DELETE"); return; }
    }
    if (uri_id_route(path, "/api/roads", &id, &tail) && tail[0] == 0) {
        if (method_is(hm, "GET")) { handle_get_road(app, c, id); return; }
        if (method_is(hm, "PUT")) { handle_update_road(app, c, hm, id); return; }
        if (method_is(hm, "DELETE")) { handle_delete_road(app, c, id); return; }
        send_method_not_allowed(c, "GET, PUT, DELETE"); return;
    }
    send_error(c, 404, "NOT_FOUND", "API 接口不存在。");
}
