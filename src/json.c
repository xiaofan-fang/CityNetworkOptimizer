#include "json.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *s; size_t len, pos; char *err; size_t errcap; int depth; } Parser;

static void set_err(Parser *p, const char *msg) { if (p->err && p->errcap) snprintf(p->err, p->errcap, "%s（位置 %zu）", msg, p->pos); }
static void skip_ws(Parser *p) { while (p->pos < p->len && (p->s[p->pos] == ' ' || p->s[p->pos] == '\n' || p->s[p->pos] == '\r' || p->s[p->pos] == '\t')) p->pos++; }
static JsonValue *new_value(JsonType t) { JsonValue *v = (JsonValue *)calloc(1, sizeof(JsonValue)); if (v) v->type = t; return v; }

void json_free(JsonValue *v) {
    if (!v) return;
    free(v->string);
    if (v->type == JSON_ARRAY) { for (size_t i = 0; i < v->count; i++) json_free(v->items[i]); free(v->items); }
    if (v->type == JSON_OBJECT) { for (size_t i = 0; i < v->count; i++) { free(v->keys[i]); json_free(v->items[i]); } free(v->keys); free(v->items); }
    free(v);
}

static void utf8_append(char *buf, size_t *len, unsigned cp) {
    if (cp <= 0x7F) buf[(*len)++] = (char)cp;
    else if (cp <= 0x7FF) { buf[(*len)++] = (char)(0xC0 | (cp >> 6)); buf[(*len)++] = (char)(0x80 | (cp & 0x3F)); }
    else if (cp <= 0xFFFF) { buf[(*len)++] = (char)(0xE0 | (cp >> 12)); buf[(*len)++] = (char)(0x80 | ((cp >> 6) & 0x3F)); buf[(*len)++] = (char)(0x80 | (cp & 0x3F)); }
    else { buf[(*len)++] = (char)(0xF0 | (cp >> 18)); buf[(*len)++] = (char)(0x80 | ((cp >> 12) & 0x3F)); buf[(*len)++] = (char)(0x80 | ((cp >> 6) & 0x3F)); buf[(*len)++] = (char)(0x80 | (cp & 0x3F)); }
}
static int hex4(Parser *p, unsigned *out) {
    if (p->pos + 4 > p->len) { set_err(p, "Unicode 转义不完整"); return -1; }
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p->s[p->pos++]; v <<= 4;
        if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
        else { set_err(p, "非法的 Unicode 转义"); return -1; }
    }
    *out = v; return 0;
}

static int parse_string(Parser *p, char **out) {
    if (p->pos >= p->len || p->s[p->pos] != '"') { set_err(p, "期望字符串"); return -1; }
    p->pos++;
    size_t cap = 64, n = 0; char *buf = (char *)malloc(cap);
    if (!buf) { set_err(p, "内存不足"); return -1; }
    while (p->pos < p->len) {
        unsigned char c = (unsigned char)p->s[p->pos++];
        if (c == '"') { buf[n] = '\0'; *out = buf; return 0; }
        if (c < 0x20) { free(buf); set_err(p, "字符串中含未转义控制字符"); return -1; }
        if (c == '\\') {
            if (p->pos >= p->len) { free(buf); set_err(p, "转义序列不完整"); return -1; }
            unsigned char e = (unsigned char)p->s[p->pos++];
            if (n + 8 >= cap) { cap *= 2; char *nb = (char *)realloc(buf, cap); if (!nb) { free(buf); set_err(p, "内存不足"); return -1; } buf = nb; }
            switch (e) {
                case '"': case '\\': case '/': buf[n++] = (char)e; break;
                case 'b': buf[n++] = '\b'; break; case 'f': buf[n++] = '\f'; break;
                case 'n': buf[n++] = '\n'; break; case 'r': buf[n++] = '\r'; break; case 't': buf[n++] = '\t'; break;
                case 'u': {
                    unsigned cp = 0; if (hex4(p, &cp) != 0) { free(buf); return -1; }
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (p->pos + 2 > p->len || p->s[p->pos] != '\\' || p->s[p->pos + 1] != 'u') { free(buf); set_err(p, "高位代理项后缺少低位代理项"); return -1; }
                        p->pos += 2; unsigned lo = 0; if (hex4(p, &lo) != 0 || lo < 0xDC00 || lo > 0xDFFF) { free(buf); set_err(p, "非法低位代理项"); return -1; }
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) { free(buf); set_err(p, "孤立的低位代理项"); return -1; }
                    if (cp == 0) { free(buf); set_err(p, "字符串不能包含 NUL 字符"); return -1; }
                    utf8_append(buf, &n, cp);
                    break;
                }
                default: free(buf); set_err(p, "未知转义字符"); return -1;
            }
        } else {
            if (n + 2 >= cap) { cap *= 2; char *nb = (char *)realloc(buf, cap); if (!nb) { free(buf); set_err(p, "内存不足"); return -1; } buf = nb; }
            buf[n++] = (char)c;
        }
    }
    free(buf); set_err(p, "字符串没有结束引号"); return -1;
}

static JsonValue *parse_value(Parser *p);

static JsonValue *parse_array(Parser *p) {
    JsonValue *arr = new_value(JSON_ARRAY); if (!arr) return NULL; p->pos++; skip_ws(p);
    if (p->pos < p->len && p->s[p->pos] == ']') { p->pos++; return arr; }
    size_t cap = 0;
    for (;;) {
        JsonValue *item = parse_value(p); if (!item) { json_free(arr); return NULL; }
        if (arr->count == cap) { cap = cap ? cap * 2 : 4; JsonValue **ni = (JsonValue **)realloc(arr->items, cap * sizeof(JsonValue *)); if (!ni) { json_free(item); json_free(arr); set_err(p, "内存不足"); return NULL; } arr->items = ni; }
        arr->items[arr->count++] = item; skip_ws(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; skip_ws(p); continue; }
        if (p->pos < p->len && p->s[p->pos] == ']') { p->pos++; return arr; }
        json_free(arr); set_err(p, "数组缺少逗号或右方括号"); return NULL;
    }
}

static JsonValue *parse_object(Parser *p) {
    JsonValue *obj = new_value(JSON_OBJECT); if (!obj) return NULL; p->pos++; skip_ws(p);
    if (p->pos < p->len && p->s[p->pos] == '}') { p->pos++; return obj; }
    size_t cap = 0;
    for (;;) {
        char *key = NULL; if (parse_string(p, &key) != 0) { json_free(obj); return NULL; }
        skip_ws(p); if (p->pos >= p->len || p->s[p->pos] != ':') { free(key); json_free(obj); set_err(p, "对象键后缺少冒号"); return NULL; } p->pos++;
        JsonValue *val = parse_value(p); if (!val) { free(key); json_free(obj); return NULL; }
        if (obj->count == cap) { cap = cap ? cap * 2 : 4; char **nk = (char **)realloc(obj->keys, cap * sizeof(char *)); if (!nk) { free(key); json_free(val); json_free(obj); set_err(p, "内存不足"); return NULL; } obj->keys = nk; JsonValue **nv = (JsonValue **)realloc(obj->items, cap * sizeof(JsonValue *)); if (!nv) { free(key); json_free(val); json_free(obj); set_err(p, "内存不足"); return NULL; } obj->items = nv; }
        obj->keys[obj->count] = key; obj->items[obj->count] = val; obj->count++; skip_ws(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; skip_ws(p); continue; }
        if (p->pos < p->len && p->s[p->pos] == '}') { p->pos++; return obj; }
        json_free(obj); set_err(p, "对象缺少逗号或右花括号"); return NULL;
    }
}

static JsonValue *parse_number(Parser *p) {
    size_t start = p->pos; int digits = 0;
    if (p->pos < p->len && p->s[p->pos] == '-') p->pos++;
    if (p->pos >= p->len) { set_err(p, "数字格式错误"); return NULL; }
    if (p->s[p->pos] == '0') { p->pos++; digits = 1; if (p->pos < p->len && isdigit((unsigned char)p->s[p->pos])) { set_err(p, "数字不能有前导零"); return NULL; } }
    else if (p->s[p->pos] >= '1' && p->s[p->pos] <= '9') { while (p->pos < p->len && isdigit((unsigned char)p->s[p->pos])) { p->pos++; digits++; } }
    else { set_err(p, "数字格式错误"); return NULL; }
    if (p->pos < p->len && p->s[p->pos] == '.') { p->pos++; if (p->pos >= p->len || !isdigit((unsigned char)p->s[p->pos])) { set_err(p, "小数点后缺少数字"); return NULL; } while (p->pos < p->len && isdigit((unsigned char)p->s[p->pos])) p->pos++; }
    if (p->pos < p->len && (p->s[p->pos] == 'e' || p->s[p->pos] == 'E')) { p->pos++; if (p->pos < p->len && (p->s[p->pos] == '+' || p->s[p->pos] == '-')) p->pos++; if (p->pos >= p->len || !isdigit((unsigned char)p->s[p->pos])) { set_err(p, "指数缺少数字"); return NULL; } while (p->pos < p->len && isdigit((unsigned char)p->s[p->pos])) p->pos++; }
    size_t n = p->pos - start; if (n > 128) { set_err(p, "数字过长"); return NULL; }
    char tmp[129]; memcpy(tmp, p->s + start, n); tmp[n] = '\0'; errno = 0; char *end = NULL; double d = strtod(tmp, &end);
    if (errno == ERANGE || !end || *end != '\0' || !isfinite(d)) { set_err(p, "数字不是有限数或超出范围"); return NULL; }
    JsonValue *v = new_value(JSON_NUMBER); if (!v) { set_err(p, "内存不足"); return NULL; } v->number = d; (void)digits; return v;
}

static JsonValue *parse_value(Parser *p) {
    skip_ws(p); if (p->pos >= p->len) { set_err(p, "JSON 不完整"); return NULL; }
    if (++p->depth > 32) { set_err(p, "JSON 嵌套过深"); return NULL; }
    char c = p->s[p->pos]; JsonValue *v = NULL;
    if (c == '{') v = parse_object(p);
    else if (c == '[') v = parse_array(p);
    else if (c == '"') { char *s = NULL; if (parse_string(p, &s) == 0) { v = new_value(JSON_STRING); if (v) v->string = s; else { free(s); set_err(p, "内存不足"); } } }
    else if (c == '-' || (c >= '0' && c <= '9')) v = parse_number(p);
    else if (p->pos + 4 <= p->len && memcmp(p->s + p->pos, "true", 4) == 0) { p->pos += 4; v = new_value(JSON_BOOL); if (v) v->boolean = 1; }
    else if (p->pos + 5 <= p->len && memcmp(p->s + p->pos, "false", 5) == 0) { p->pos += 5; v = new_value(JSON_BOOL); if (v) v->boolean = 0; }
    else if (p->pos + 4 <= p->len && memcmp(p->s + p->pos, "null", 4) == 0) { p->pos += 4; v = new_value(JSON_NULL); }
    else { set_err(p, "非法的 JSON 值"); }
    p->depth--; if (!v && p->err && p->err[0] == '\0') set_err(p, "内存不足");
    return v;
}

JsonValue *json_parse(const char *text, size_t len, char *err, size_t errcap) {
    Parser p = { text, len, 0, err, errcap, 0 }; if (err && errcap) err[0] = '\0';
    if (!text) { set_err(&p, "请求体为空"); return NULL; }
    JsonValue *v = parse_value(&p); if (!v) return NULL;
    skip_ws(&p); if (p.pos != p.len) { set_err(&p, "JSON 末尾存在多余内容"); json_free(v); return NULL; }
    return v;
}

const JsonValue *json_object_get(const JsonValue *obj, const char *key) {
    if (!obj || obj->type != JSON_OBJECT || !key) return NULL;
    for (size_t i = 0; i < obj->count; i++) if (strcmp(obj->keys[i], key) == 0) return obj->items[i];
    return NULL;
}
const char *json_string(const JsonValue *v) { return (v && v->type == JSON_STRING) ? v->string : NULL; }
int json_number(const JsonValue *v, double *out) { if (!v || v->type != JSON_NUMBER || !out) return 0; *out = v->number; return 1; }
int json_int(const JsonValue *v, long long *out) { if (!v || v->type != JSON_NUMBER || !out) return 0; double d = v->number; if (!isfinite(d) || floor(d) != d || d < -9007199254740991.0 || d > 9007199254740991.0) return 0; *out = (long long)d; return 1; }
int json_bool(const JsonValue *v, int *out) { if (!v || v->type != JSON_BOOL || !out) return 0; *out = v->boolean; return 1; }