#include "db.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PL_MAX 24
typedef struct { MYSQL_BIND b[PL_MAX]; unsigned long slen[PL_MAX]; long long iv[PL_MAX]; double dv[PL_MAX]; int n; } ParamList;

static void db_copy_error(Db *db, const char *msg) { snprintf(db->last_error, sizeof(db->last_error), "%s", msg ? msg : ""); }
static void db_set_error(Db *db, char *err, size_t errcap, const char *fmt, ...) {
    char tmp[512]; va_list ap; va_start(ap, fmt); vsnprintf(tmp, sizeof(tmp), fmt, ap); va_end(ap);
    db_copy_error(db, tmp); if (err && errcap) snprintf(err, errcap, "%s", tmp);
}
static void db_copy_err(Db *db, char *err, size_t errcap) { if (err && errcap) snprintf(err, errcap, "%s", db->last_error); }

static DbResult db_mysql_failure(Db *db, MYSQL_STMT *st, char *err, size_t errcap) {
    unsigned e = st ? mysql_stmt_errno(st) : mysql_errno(db->conn);
    const char *m = st ? mysql_stmt_error(st) : mysql_error(db->conn);
    db->last_errno = e;
    db_set_error(db, err, errcap, "MySQL 错误 %u：%s", e, m ? m : "未知错误");
    if (e == 1062) return DB_ERR_CONFLICT;
    if (e == 1452) return DB_ERR_FK_MISSING;
    return DB_ERR_GENERIC;
}

static void pl_init(ParamList *pl) { memset(pl, 0, sizeof(*pl)); }
static void pl_i(ParamList *pl, long long v) { int k = pl->n++; MYSQL_BIND *p = &pl->b[k]; memset(p, 0, sizeof(*p)); pl->iv[k] = v; p->buffer_type = MYSQL_TYPE_LONGLONG; p->buffer = &pl->iv[k]; }
static void pl_u(ParamList *pl, unsigned long long v) { int k = pl->n++; MYSQL_BIND *p = &pl->b[k]; memset(p, 0, sizeof(*p)); pl->iv[k] = (long long)v; p->buffer_type = MYSQL_TYPE_LONGLONG; p->buffer = &pl->iv[k]; p->is_unsigned = 1; }
static void pl_d(ParamList *pl, double v) { int k = pl->n++; MYSQL_BIND *p = &pl->b[k]; memset(p, 0, sizeof(*p)); pl->dv[k] = v; p->buffer_type = MYSQL_TYPE_DOUBLE; p->buffer = &pl->dv[k]; }
static void pl_s(ParamList *pl, const char *s) { int k = pl->n++; MYSQL_BIND *p = &pl->b[k]; memset(p, 0, sizeof(*p)); if (!s) s = ""; pl->slen[k] = (unsigned long)strlen(s); p->buffer_type = MYSQL_TYPE_STRING; p->buffer = (void *)s; p->buffer_length = (unsigned long)strlen(s); p->length = &pl->slen[k]; }
static void pl_null(ParamList *pl) { int k = pl->n++; MYSQL_BIND *p = &pl->b[k]; memset(p, 0, sizeof(*p)); p->buffer_type = MYSQL_TYPE_NULL; }

static DbResult exec_params(Db *db, const char *sql, ParamList *pl, unsigned long long *out_affected, unsigned long long *out_insert_id, char *err, size_t errcap) {
    MYSQL_STMT *st = mysql_stmt_init(db->conn);
    if (!st) return db_mysql_failure(db, NULL, err, errcap);
    DbResult rc = DB_OK;
    if (mysql_stmt_prepare(st, sql, (unsigned long)strlen(sql)) != 0) { rc = db_mysql_failure(db, st, err, errcap); goto done; }
    if (pl && pl->n > 0 && mysql_stmt_bind_param(st, pl->b) != 0) { rc = db_mysql_failure(db, st, err, errcap); goto done; }
    if (mysql_stmt_execute(st) != 0) { rc = db_mysql_failure(db, st, err, errcap); goto done; }
    if (out_affected) *out_affected = (unsigned long long)mysql_stmt_affected_rows(st);
    if (out_insert_id) *out_insert_id = (unsigned long long)mysql_stmt_insert_id(st);
done:
    mysql_stmt_close(st); return rc;
}

static DbResult simple_query(Db *db, const char *sql, char *err, size_t errcap) {
    if (mysql_query(db->conn, sql) != 0) return db_mysql_failure(db, NULL, err, errcap);
    return DB_OK;
}

static DbResult verify_schema(Db *db, char *err, size_t errcap) {
    const char *sql = "SELECT COUNT(*) FROM information_schema.tables WHERE table_schema = DATABASE() AND table_name IN ('cities','roads','optimization_runs','run_components','run_edges')";
    MYSQL_STMT *st = mysql_stmt_init(db->conn); if (!st) return db_mysql_failure(db, NULL, err, errcap);
    long long count = 0; bool is_null = 0; unsigned long len = 0; MYSQL_BIND out; memset(&out, 0, sizeof(out));
    out.buffer_type = MYSQL_TYPE_LONGLONG; out.buffer = &count; out.is_null = &is_null; out.length = &len;
    DbResult rc = DB_OK;
    if (mysql_stmt_prepare(st, sql, (unsigned long)strlen(sql)) != 0 || mysql_stmt_execute(st) != 0 || mysql_stmt_bind_result(st, &out) != 0 || mysql_stmt_fetch(st) != 0) { rc = db_mysql_failure(db, st, err, errcap); goto done; }
    if (is_null || count != 5) { db_set_error(db, err, errcap, "数据库缺少必要的数据表（发现 %lld/5）。请先执行 database/schema.sql 与 database/seed.sql。", count); rc = DB_ERR_GENERIC; goto done; }
done: mysql_stmt_close(st); return rc;
}

void db_close(Db *db) {
    if (!db) return;
    if (db->conn) mysql_close(db->conn);
    memset(db, 0, sizeof(*db));
}

int db_connect(Db *db, const AppConfig *cfg, char *err, size_t errcap) {
    if (!db || !cfg) return DB_ERR_GENERIC;
    memset(db, 0, sizeof(*db));
    db->cfg = *cfg; db->has_cfg = 1;
    db->conn = mysql_init(NULL);
    if (!db->conn) { db_set_error(db, err, errcap, "mysql_init 失败：内存不足或客户端库初始化失败。"); return DB_ERR_GENERIC; }
    unsigned int timeout = 3;
    mysql_options(db->conn, MYSQL_OPT_CONNECT_TIMEOUT, &timeout);
    mysql_options(db->conn, MYSQL_OPT_READ_TIMEOUT, &timeout);
    mysql_options(db->conn, MYSQL_OPT_WRITE_TIMEOUT, &timeout);
    mysql_options(db->conn, MYSQL_SET_CHARSET_NAME, "utf8mb4");
    if (!mysql_real_connect(db->conn, cfg->db_host, cfg->db_user, cfg->db_password, cfg->db_name, cfg->db_port, NULL, 0)) {
        unsigned e = mysql_errno(db->conn); char detail[300]; snprintf(detail, sizeof(detail), "%s", mysql_error(db->conn));
        mysql_close(db->conn); db->conn = NULL; db->last_errno = e;
        db_set_error(db, err, errcap, "无法连接 MySQL（%s:%u，库 %s，用户 %s）：%s。请检查 MySQL 服务、config.ini 与账号授权。", cfg->db_host, cfg->db_port, cfg->db_name, cfg->db_user, detail);
        return DB_ERR_GENERIC;
    }
    if (mysql_set_character_set(db->conn, "utf8mb4") != 0) { db_mysql_failure(db, NULL, err, errcap); db_close(db); return DB_ERR_GENERIC; }
    DbResult rc = verify_schema(db, err, errcap);
    if (rc != DB_OK) { mysql_close(db->conn); db->conn = NULL; return (int)rc; }
    return DB_OK;
}

int db_ensure(Db *db, char *err, size_t errcap) {
    if (err && errcap) err[0] = '\0';
    if (db && db->conn && mysql_ping(db->conn) == 0) return DB_OK;
    if (!db || !db->has_cfg) { if (db) db_set_error(db, err, errcap, "数据库尚未配置。"); return DB_ERR_GENERIC; }
    AppConfig cfg = db->cfg;
    if (db->conn) mysql_close(db->conn);
    memset(db, 0, sizeof(*db));
    return db_connect(db, &cfg, err, errcap);
}

const char *db_server_version(Db *db) { return (db && db->conn) ? mysql_get_server_info(db->conn) : ""; }

static int realloc_rows(void **ptr, size_t *cap, size_t elem, size_t need) {
    if (need <= *cap) return 0; size_t n = *cap ? *cap * 2 : 16; while (n < need) n *= 2;
    void *p = realloc(*ptr, n * elem); if (!p) return -1; *ptr = p; *cap = n; return 0;
}

static DbResult bind_and_exec(Db *db, MYSQL_STMT *st, ParamList *pl, char *err, size_t errcap) {
    if (pl && pl->n > 0 && mysql_stmt_bind_param(st, pl->b) != 0) return db_mysql_failure(db, st, err, errcap);
    if (mysql_stmt_execute(st) != 0) return db_mysql_failure(db, st, err, errcap);
    return DB_OK;
}

int db_list_cities(Db *db, CityRecord **out, size_t *count, char *err, size_t errcap) {
    *out = NULL; *count = 0;
    const char *sql = "SELECT id, code, name, x_coord, y_coord, description, created_at, updated_at FROM cities ORDER BY id";
    MYSQL_STMT *st = mysql_stmt_init(db->conn); if (!st) return db_mysql_failure(db, NULL, err, errcap);
    DbResult rc = DB_OK; CityRecord *arr = NULL; size_t n = 0, cap = 0;
    if (mysql_stmt_prepare(st, sql, (unsigned long)strlen(sql)) != 0 || mysql_stmt_execute(st) != 0) { rc = db_mysql_failure(db, st, err, errcap); goto done; }
    long long id; char code[CW_CODE_CAP], name[CW_NAME_CAP], desc[CW_DESC_CAP], created[40], updated[40], xs[40], ys[40];
    bool nulls[8] = {0}; unsigned long lens[8] = {0}; MYSQL_BIND rb[8]; memset(rb, 0, sizeof(rb));
    rb[0].buffer_type = MYSQL_TYPE_LONGLONG; rb[0].buffer = &id; rb[0].is_null = &nulls[0]; rb[0].length = &lens[0];
    rb[1].buffer_type = MYSQL_TYPE_STRING; rb[1].buffer = code; rb[1].buffer_length = sizeof(code); rb[1].is_null = &nulls[1]; rb[1].length = &lens[1];
    rb[2].buffer_type = MYSQL_TYPE_STRING; rb[2].buffer = name; rb[2].buffer_length = sizeof(name); rb[2].is_null = &nulls[2]; rb[2].length = &lens[2];
    rb[3].buffer_type = MYSQL_TYPE_STRING; rb[3].buffer = xs; rb[3].buffer_length = sizeof(xs); rb[3].is_null = &nulls[3]; rb[3].length = &lens[3];
    rb[4].buffer_type = MYSQL_TYPE_STRING; rb[4].buffer = ys; rb[4].buffer_length = sizeof(ys); rb[4].is_null = &nulls[4]; rb[4].length = &lens[4];
    rb[5].buffer_type = MYSQL_TYPE_STRING; rb[5].buffer = desc; rb[5].buffer_length = sizeof(desc); rb[5].is_null = &nulls[5]; rb[5].length = &lens[5];
    rb[6].buffer_type = MYSQL_TYPE_STRING; rb[6].buffer = created; rb[6].buffer_length = sizeof(created); rb[6].is_null = &nulls[6]; rb[6].length = &lens[6];
    rb[7].buffer_type = MYSQL_TYPE_STRING; rb[7].buffer = updated; rb[7].buffer_length = sizeof(updated); rb[7].is_null = &nulls[7]; rb[7].length = &lens[7];
    if (mysql_stmt_bind_result(st, rb) != 0) { rc = db_mysql_failure(db, st, err, errcap); goto done; }
    for (;;) {
        int fr = mysql_stmt_fetch(st); if (fr == MYSQL_NO_DATA) break; if (fr != 0) { rc = db_mysql_failure(db, st, err, errcap); goto done; }
        if (realloc_rows((void **)&arr, &cap, sizeof(CityRecord), n + 1) != 0) { rc = DB_ERR_GENERIC; db_set_error(db, err, errcap, "内存不足，无法读取城市列表。"); goto done; }
        CityRecord *c = &arr[n]; memset(c, 0, sizeof(*c)); c->id = id;
        if (lens[1] >= sizeof(code) || lens[2] >= sizeof(name) || lens[3] >= sizeof(xs) || lens[4] >= sizeof(ys) || lens[5] >= sizeof(desc) || lens[6] >= sizeof(created) || lens[7] >= sizeof(updated)) { rc = DB_ERR_GENERIC; db_set_error(db, err, errcap, "数据库字段长度超出缓冲区。"); goto done; }
        memcpy(c->code, code, lens[1]); c->code[lens[1]] = 0; memcpy(c->name, name, lens[2]); c->name[lens[2]] = 0; memcpy(c->description, desc, lens[5]); c->description[lens[5]] = 0; memcpy(c->created_at, created, lens[6]); c->created_at[lens[6]] = 0; memcpy(c->updated_at, updated, lens[7]); c->updated_at[lens[7]] = 0;
        xs[lens[3]] = 0; ys[lens[4]] = 0; c->x = strtod(xs, NULL); c->y = strtod(ys, NULL); n++;
    }
    *out = arr; *count = n; arr = NULL; rc = DB_OK;
done: free(arr); mysql_stmt_close(st); return rc;
}

int db_city_exists(Db *db, long long id) {
    const char *sql = "SELECT 1 FROM cities WHERE id = ? LIMIT 1";
    MYSQL_STMT *st = mysql_stmt_init(db->conn); if (!st) return -1;
    ParamList pl; pl_init(&pl); pl_i(&pl, id); int ok = -1;
    if (mysql_stmt_prepare(st, sql, (unsigned long)strlen(sql)) != 0 || mysql_stmt_bind_param(st, pl.b) != 0 || mysql_stmt_execute(st) != 0) goto done;
    long long one = 0; bool is_null = 0; unsigned long len = 0; MYSQL_BIND out; memset(&out, 0, sizeof(out)); out.buffer_type = MYSQL_TYPE_LONGLONG; out.buffer = &one; out.is_null = &is_null; out.length = &len;
    if (mysql_stmt_bind_result(st, &out) != 0) goto done;
    { int fr = mysql_stmt_fetch(st); ok = (fr == 0) ? 1 : (fr == MYSQL_NO_DATA ? 0 : -1); }
done: mysql_stmt_close(st); return ok;
}

int db_create_city(Db *db, const char *code, const char *name, double x, double y, const char *description, long long *out_id, char *err, size_t errcap) {
    const char *sql = "INSERT INTO cities(code, name, x_coord, y_coord, description) VALUES (?, ?, ?, ?, ?)";
    char xs[40], ys[40]; snprintf(xs, sizeof(xs), "%.2f", x); snprintf(ys, sizeof(ys), "%.2f", y);
    ParamList pl; pl_init(&pl); pl_s(&pl, code); pl_s(&pl, name); pl_s(&pl, xs); pl_s(&pl, ys); pl_s(&pl, description ? description : "");
    unsigned long long iid = 0; DbResult rc = exec_params(db, sql, &pl, NULL, &iid, err, errcap);
    if (rc == DB_OK && out_id) *out_id = (long long)iid; return rc;
}

int db_update_city(Db *db, long long id, const char *code, const char *name, double x, double y, const char *description, char *err, size_t errcap) {
    char xs[40], ys[40]; snprintf(xs, sizeof(xs), "%.2f", x); snprintf(ys, sizeof(ys), "%.2f", y);
    const char *sql = "UPDATE cities SET code = ?, name = ?, x_coord = ?, y_coord = ?, description = ? WHERE id = ?";
    ParamList pl; pl_init(&pl); pl_s(&pl, code); pl_s(&pl, name); pl_s(&pl, xs); pl_s(&pl, ys); pl_s(&pl, description ? description : ""); pl_i(&pl, id);
    unsigned long long affected = 0; DbResult rc = exec_params(db, sql, &pl, &affected, NULL, err, errcap); if (rc != DB_OK) return rc;
    if (affected == 0) { int ex = db_city_exists(db, id); if (ex == 0) { db_set_error(db, err, errcap, "城市不存在。"); return DB_ERR_NOT_FOUND; } if (ex < 0) { db_copy_err(db, err, errcap); return DB_ERR_GENERIC; } }
    return DB_OK;
}

int db_update_city_position(Db *db, long long id, double x, double y, char *err, size_t errcap) {
    char xs[40], ys[40]; snprintf(xs, sizeof(xs), "%.2f", x); snprintf(ys, sizeof(ys), "%.2f", y);
    const char *sql = "UPDATE cities SET x_coord = ?, y_coord = ? WHERE id = ?";
    ParamList pl; pl_init(&pl); pl_s(&pl, xs); pl_s(&pl, ys); pl_i(&pl, id);
    unsigned long long affected = 0; DbResult rc = exec_params(db, sql, &pl, &affected, NULL, err, errcap); if (rc != DB_OK) return rc;
    if (affected == 0) { int ex = db_city_exists(db, id); if (ex == 0) { db_set_error(db, err, errcap, "城市不存在。"); return DB_ERR_NOT_FOUND; } if (ex < 0) { db_copy_err(db, err, errcap); return DB_ERR_GENERIC; } }
    return DB_OK;
}

int db_delete_city(Db *db, long long id, int *out_removed_roads, char *err, size_t errcap) {
    char scratch[512]; DbResult rc = simple_query(db, "START TRANSACTION", err, errcap); if (rc != DB_OK) return rc;
    unsigned long long removed = 0, affected = 0;
    { ParamList pl; pl_init(&pl); pl_i(&pl, id); pl_i(&pl, id); rc = exec_params(db, "DELETE FROM roads WHERE city_a_id = ? OR city_b_id = ?", &pl, &removed, NULL, err, errcap); if (rc != DB_OK) goto rollback; }
    { ParamList pl; pl_init(&pl); pl_i(&pl, id); rc = exec_params(db, "DELETE FROM cities WHERE id = ?", &pl, &affected, NULL, err, errcap); if (rc != DB_OK) goto rollback; }
    if (affected == 0) { db_set_error(db, err, errcap, "城市不存在。"); rc = DB_ERR_NOT_FOUND; goto rollback; }
    rc = simple_query(db, "COMMIT", err, errcap); if (rc != DB_OK) goto rollback;
    if (out_removed_roads) *out_removed_roads = (int)removed; return DB_OK;
rollback:
    (void)simple_query(db, "ROLLBACK", scratch, sizeof(scratch)); return rc;
}
static int db_road_exists(Db *db, long long id) {
    MYSQL_STMT *st = mysql_stmt_init(db->conn); if (!st) return -1;
    ParamList pl; pl_init(&pl); pl_i(&pl, id); int ok = -1;
    const char *sql = "SELECT 1 FROM roads WHERE id = ? LIMIT 1";
    if (mysql_stmt_prepare(st, sql, (unsigned long)strlen(sql)) != 0 || mysql_stmt_bind_param(st, pl.b) != 0 || mysql_stmt_execute(st) != 0) goto done;
    long long one = 0; bool is_null = 0; unsigned long len = 0; MYSQL_BIND out; memset(&out, 0, sizeof(out)); out.buffer_type = MYSQL_TYPE_LONGLONG; out.buffer = &one; out.is_null = &is_null; out.length = &len;
    if (mysql_stmt_bind_result(st, &out) != 0) goto done;
    { int fr = mysql_stmt_fetch(st); ok = (fr == 0) ? 1 : (fr == MYSQL_NO_DATA ? 0 : -1); }
done: mysql_stmt_close(st); return ok;
}

int db_list_roads(Db *db, RoadRecord **out, size_t *count, char *err, size_t errcap) {
    *out = NULL; *count = 0;
    const char *sql = "SELECT r.id, r.city_a_id, r.city_b_id, ca.code, ca.name, cb.code, cb.name, r.cost, r.note, r.created_at, r.updated_at FROM roads r JOIN cities ca ON ca.id = r.city_a_id JOIN cities cb ON cb.id = r.city_b_id ORDER BY r.id";
    MYSQL_STMT *st = mysql_stmt_init(db->conn); if (!st) return db_mysql_failure(db, NULL, err, errcap);
    DbResult rc = DB_OK; RoadRecord *arr = NULL; size_t n = 0, cap = 0;
    if (mysql_stmt_prepare(st, sql, (unsigned long)strlen(sql)) != 0 || mysql_stmt_execute(st) != 0) { rc = db_mysql_failure(db, st, err, errcap); goto done; }
    long long id, aid, bid; char ac[CW_CODE_CAP], an[CW_NAME_CAP], bc[CW_CODE_CAP], bn[CW_NAME_CAP], cost[40], note[CW_NOTE_CAP], created[40], updated[40];
    bool nulls[11] = {0}; unsigned long lens[11] = {0}; MYSQL_BIND rb[11]; memset(rb, 0, sizeof(rb));
    rb[0].buffer_type = MYSQL_TYPE_LONGLONG; rb[0].buffer = &id; rb[0].is_null = &nulls[0]; rb[0].length = &lens[0];
    rb[1].buffer_type = MYSQL_TYPE_LONGLONG; rb[1].buffer = &aid; rb[1].is_null = &nulls[1]; rb[1].length = &lens[1];
    rb[2].buffer_type = MYSQL_TYPE_LONGLONG; rb[2].buffer = &bid; rb[2].is_null = &nulls[2]; rb[2].length = &lens[2];
    rb[3].buffer_type = MYSQL_TYPE_STRING; rb[3].buffer = ac; rb[3].buffer_length = sizeof(ac); rb[3].is_null = &nulls[3]; rb[3].length = &lens[3];
    rb[4].buffer_type = MYSQL_TYPE_STRING; rb[4].buffer = an; rb[4].buffer_length = sizeof(an); rb[4].is_null = &nulls[4]; rb[4].length = &lens[4];
    rb[5].buffer_type = MYSQL_TYPE_STRING; rb[5].buffer = bc; rb[5].buffer_length = sizeof(bc); rb[5].is_null = &nulls[5]; rb[5].length = &lens[5];
    rb[6].buffer_type = MYSQL_TYPE_STRING; rb[6].buffer = bn; rb[6].buffer_length = sizeof(bn); rb[6].is_null = &nulls[6]; rb[6].length = &lens[6];
    rb[7].buffer_type = MYSQL_TYPE_STRING; rb[7].buffer = cost; rb[7].buffer_length = sizeof(cost); rb[7].is_null = &nulls[7]; rb[7].length = &lens[7];
    rb[8].buffer_type = MYSQL_TYPE_STRING; rb[8].buffer = note; rb[8].buffer_length = sizeof(note); rb[8].is_null = &nulls[8]; rb[8].length = &lens[8];
    rb[9].buffer_type = MYSQL_TYPE_STRING; rb[9].buffer = created; rb[9].buffer_length = sizeof(created); rb[9].is_null = &nulls[9]; rb[9].length = &lens[9];
    rb[10].buffer_type = MYSQL_TYPE_STRING; rb[10].buffer = updated; rb[10].buffer_length = sizeof(updated); rb[10].is_null = &nulls[10]; rb[10].length = &lens[10];
    if (mysql_stmt_bind_result(st, rb) != 0) { rc = db_mysql_failure(db, st, err, errcap); goto done; }
    for (;;) {
        int fr = mysql_stmt_fetch(st); if (fr == MYSQL_NO_DATA) break; if (fr != 0) { rc = db_mysql_failure(db, st, err, errcap); goto done; }
        if (realloc_rows((void **)&arr, &cap, sizeof(RoadRecord), n + 1) != 0) { rc = DB_ERR_GENERIC; db_set_error(db, err, errcap, "内存不足，无法读取道路列表。"); goto done; }
        RoadRecord *r = &arr[n]; memset(r, 0, sizeof(*r)); r->id = id; r->city_a_id = aid; r->city_b_id = bid;
        if (lens[3] >= sizeof(ac) || lens[4] >= sizeof(an) || lens[5] >= sizeof(bc) || lens[6] >= sizeof(bn) || lens[7] >= sizeof(cost) || lens[8] >= sizeof(note) || lens[9] >= sizeof(created) || lens[10] >= sizeof(updated)) { rc = DB_ERR_GENERIC; db_set_error(db, err, errcap, "数据库字段长度超出缓冲区。"); goto done; }
        memcpy(r->a_code, ac, lens[3]); memcpy(r->a_name, an, lens[4]); memcpy(r->b_code, bc, lens[5]); memcpy(r->b_name, bn, lens[6]); memcpy(r->note, note, lens[8]); memcpy(r->created_at, created, lens[9]); memcpy(r->updated_at, updated, lens[10]);
        cost[lens[7]] = 0; r->cost = strtod(cost, NULL); n++;
    }
    *out = arr; *count = n; arr = NULL; rc = DB_OK;
done: free(arr); mysql_stmt_close(st); return rc;
}

int db_create_road(Db *db, long long city_a_id, long long city_b_id, double cost, const char *note, long long *out_id, char *err, size_t errcap) {
    const char *sql = "INSERT INTO roads(city_a_id, city_b_id, cost, note) VALUES (?, ?, ?, ?)";
    char cb[40]; snprintf(cb, sizeof(cb), "%.2f", cost);
    ParamList pl; pl_init(&pl); pl_i(&pl, city_a_id); pl_i(&pl, city_b_id); pl_s(&pl, cb); pl_s(&pl, note ? note : "");
    unsigned long long iid = 0; DbResult rc = exec_params(db, sql, &pl, NULL, &iid, err, errcap); if (rc == DB_OK && out_id) *out_id = (long long)iid; return rc;
}

int db_update_road(Db *db, long long id, long long city_a_id, long long city_b_id, double cost, const char *note, char *err, size_t errcap) {
    char cb[40]; snprintf(cb, sizeof(cb), "%.2f", cost);
    const char *sql = "UPDATE roads SET city_a_id = ?, city_b_id = ?, cost = ?, note = ? WHERE id = ?";
    ParamList pl; pl_init(&pl); pl_i(&pl, city_a_id); pl_i(&pl, city_b_id); pl_s(&pl, cb); pl_s(&pl, note ? note : ""); pl_i(&pl, id);
    unsigned long long affected = 0; DbResult rc = exec_params(db, sql, &pl, &affected, NULL, err, errcap); if (rc != DB_OK) return rc;
    if (affected == 0) { int ex = db_road_exists(db, id); if (ex == 0) { db_set_error(db, err, errcap, "道路不存在。"); return DB_ERR_NOT_FOUND; } if (ex < 0) { db_copy_err(db, err, errcap); return DB_ERR_GENERIC; } }
    return DB_OK;
}

int db_delete_road(Db *db, long long id, char *err, size_t errcap) {
    ParamList pl; pl_init(&pl); pl_i(&pl, id); unsigned long long affected = 0;
    DbResult rc = exec_params(db, "DELETE FROM roads WHERE id = ?", &pl, &affected, NULL, err, errcap); if (rc != DB_OK) return rc;
    if (affected == 0) { db_set_error(db, err, errcap, "道路不存在。"); return DB_ERR_NOT_FOUND; }
    return DB_OK;
}

typedef struct {
    long long id; char algorithm[16]; long long start_id; char start_name[CW_NAME_CAP];
    long long city_count, road_count, connected, component_count, selected_count;
    char total_cost[40]; unsigned long long elapsed_ns, operation_count, comparison_count;
    char fingerprint[17]; char message[400]; char created_at[40]; long long json_len;
    bool nulls[17]; unsigned long lens[17]; MYSQL_BIND rb[17];
} RunRowBuf;

static void runbuf_init(RunRowBuf *b) {
    memset(b, 0, sizeof(*b));
    b->rb[0].buffer_type = MYSQL_TYPE_LONGLONG; b->rb[0].buffer = &b->id; b->rb[0].is_null = &b->nulls[0]; b->rb[0].length = &b->lens[0];
    b->rb[1].buffer_type = MYSQL_TYPE_STRING; b->rb[1].buffer = b->algorithm; b->rb[1].buffer_length = sizeof(b->algorithm); b->rb[1].is_null = &b->nulls[1]; b->rb[1].length = &b->lens[1];
    b->rb[2].buffer_type = MYSQL_TYPE_LONGLONG; b->rb[2].buffer = &b->start_id; b->rb[2].is_null = &b->nulls[2]; b->rb[2].length = &b->lens[2];
    b->rb[3].buffer_type = MYSQL_TYPE_STRING; b->rb[3].buffer = b->start_name; b->rb[3].buffer_length = sizeof(b->start_name); b->rb[3].is_null = &b->nulls[3]; b->rb[3].length = &b->lens[3];
    for (int i = 4; i <= 8; i++) { b->rb[i].buffer_type = MYSQL_TYPE_LONGLONG; b->rb[i].is_null = &b->nulls[i]; b->rb[i].length = &b->lens[i]; }
    b->rb[4].buffer = &b->city_count; b->rb[5].buffer = &b->road_count; b->rb[6].buffer = &b->connected; b->rb[7].buffer = &b->component_count; b->rb[8].buffer = &b->selected_count;
    b->rb[9].buffer_type = MYSQL_TYPE_STRING; b->rb[9].buffer = b->total_cost; b->rb[9].buffer_length = sizeof(b->total_cost); b->rb[9].is_null = &b->nulls[9]; b->rb[9].length = &b->lens[9];
    b->rb[10].buffer_type = MYSQL_TYPE_LONGLONG; b->rb[10].buffer = &b->elapsed_ns; b->rb[10].is_null = &b->nulls[10]; b->rb[10].length = &b->lens[10]; b->rb[10].is_unsigned = 1;
    b->rb[11].buffer_type = MYSQL_TYPE_LONGLONG; b->rb[11].buffer = &b->operation_count; b->rb[11].is_null = &b->nulls[11]; b->rb[11].length = &b->lens[11]; b->rb[11].is_unsigned = 1;
    b->rb[12].buffer_type = MYSQL_TYPE_LONGLONG; b->rb[12].buffer = &b->comparison_count; b->rb[12].is_null = &b->nulls[12]; b->rb[12].length = &b->lens[12]; b->rb[12].is_unsigned = 1;
    b->rb[13].buffer_type = MYSQL_TYPE_STRING; b->rb[13].buffer = b->fingerprint; b->rb[13].buffer_length = sizeof(b->fingerprint); b->rb[13].is_null = &b->nulls[13]; b->rb[13].length = &b->lens[13];
    b->rb[14].buffer_type = MYSQL_TYPE_STRING; b->rb[14].buffer = b->message; b->rb[14].buffer_length = sizeof(b->message); b->rb[14].is_null = &b->nulls[14]; b->rb[14].length = &b->lens[14];
    b->rb[15].buffer_type = MYSQL_TYPE_STRING; b->rb[15].buffer = b->created_at; b->rb[15].buffer_length = sizeof(b->created_at); b->rb[15].is_null = &b->nulls[15]; b->rb[15].length = &b->lens[15];
    b->rb[16].buffer_type = MYSQL_TYPE_LONGLONG; b->rb[16].buffer = &b->json_len; b->rb[16].is_null = &b->nulls[16]; b->rb[16].length = &b->lens[16];
}

static void runbuf_extract(const RunRowBuf *b, RunSummary *s) {
    memset(s, 0, sizeof(*s)); s->id = b->id;
    snprintf(s->algorithm, sizeof(s->algorithm), "%.*s", (int)(b->lens[1] < 15 ? b->lens[1] : 15), b->algorithm);
    s->has_start = b->nulls[2] ? 0 : 1; s->start_city_id = b->nulls[2] ? 0 : b->start_id;
    if (!b->nulls[3]) { size_t n = b->lens[3] < sizeof(s->start_city_name) - 1 ? b->lens[3] : sizeof(s->start_city_name) - 1; memcpy(s->start_city_name, b->start_name, n); s->start_city_name[n] = 0; }
    s->city_count = (int)b->city_count; s->road_count = (int)b->road_count; s->connected = (int)b->connected; s->component_count = (int)b->component_count; s->selected_count = (int)b->selected_count;
    s->total_cost = strtod(b->total_cost, NULL); s->elapsed_ns = b->elapsed_ns; s->operation_count = b->operation_count; s->comparison_count = b->comparison_count;
    snprintf(s->graph_fingerprint, sizeof(s->graph_fingerprint), "%.*s", (int)(b->lens[13] < 16 ? b->lens[13] : 16), b->fingerprint);
    { size_t n = b->lens[14] < sizeof(s->message) - 1 ? b->lens[14] : sizeof(s->message) - 1; memcpy(s->message, b->message, n); s->message[n] = 0; }
    { size_t n = b->lens[15] < sizeof(s->created_at) - 1 ? b->lens[15] : sizeof(s->created_at) - 1; memcpy(s->created_at, b->created_at, n); s->created_at[n] = 0; }
}

static const char *RUN_SELECT = "SELECT id, algorithm, start_city_id, start_city_name, city_count, road_count, connected, component_count, selected_count, total_cost, elapsed_ns, operation_count, comparison_count, graph_fingerprint, message, created_at, OCTET_LENGTH(result_json) FROM optimization_runs ";

int db_list_runs(Db *db, int limit, RunSummary **out, size_t *count, char *err, size_t errcap) {
    *out = NULL; *count = 0; if (limit < 1) limit = 1; if (limit > 200) limit = 200;
    char sql[1024]; snprintf(sql, sizeof(sql), "%sORDER BY id DESC LIMIT ?", RUN_SELECT);
    MYSQL_STMT *st = mysql_stmt_init(db->conn); if (!st) return db_mysql_failure(db, NULL, err, errcap);
    DbResult rc = DB_OK; RunSummary *arr = NULL; size_t n = 0, cap = 0; RunRowBuf b; runbuf_init(&b);
    ParamList pl; pl_init(&pl); pl_u(&pl, (unsigned long long)limit);
    if (mysql_stmt_prepare(st, sql, (unsigned long)strlen(sql)) != 0 || mysql_stmt_bind_param(st, pl.b) != 0 || mysql_stmt_execute(st) != 0 || mysql_stmt_bind_result(st, b.rb) != 0) { rc = db_mysql_failure(db, st, err, errcap); goto done; }
    for (;;) { int fr = mysql_stmt_fetch(st); if (fr == MYSQL_NO_DATA) break; if (fr != 0) { rc = db_mysql_failure(db, st, err, errcap); goto done; } if (realloc_rows((void **)&arr, &cap, sizeof(RunSummary), n + 1) != 0) { rc = DB_ERR_GENERIC; db_set_error(db, err, errcap, "内存不足，无法读取历史方案。"); goto done; } runbuf_extract(&b, &arr[n]); n++; }
    *out = arr; *count = n; arr = NULL; rc = DB_OK;
done: free(arr); mysql_stmt_close(st); return rc;
}

int db_get_run(Db *db, long long id, RunSummary *summary, char **result_json, char *err, size_t errcap) {
    *result_json = NULL; char sql[1024]; snprintf(sql, sizeof(sql), "%sWHERE id = ?", RUN_SELECT);
    MYSQL_STMT *st = mysql_stmt_init(db->conn); if (!st) return db_mysql_failure(db, NULL, err, errcap);
    DbResult rc = DB_OK; RunRowBuf b; runbuf_init(&b); long long jl = 0;
    ParamList pl; pl_init(&pl); pl_i(&pl, id);
    if (mysql_stmt_prepare(st, sql, (unsigned long)strlen(sql)) != 0 || mysql_stmt_bind_param(st, pl.b) != 0 || mysql_stmt_execute(st) != 0 || mysql_stmt_bind_result(st, b.rb) != 0) { rc = db_mysql_failure(db, st, err, errcap); goto done; }
    { int fr = mysql_stmt_fetch(st); if (fr == MYSQL_NO_DATA) { db_set_error(db, err, errcap, "历史运行不存在。"); rc = DB_ERR_NOT_FOUND; goto done; } if (fr != 0) { rc = db_mysql_failure(db, st, err, errcap); goto done; } }
    if (b.nulls[16] || b.json_len < 0) { db_set_error(db, err, errcap, "历史运行的 JSON 快照无效。"); rc = DB_ERR_GENERIC; goto done; }
    runbuf_extract(&b, summary); jl = b.json_len; mysql_stmt_close(st); st = NULL;
    if (jl > 64LL * 1024 * 1024) { db_set_error(db, err, errcap, "历史结果快照超过 64MB 限制。"); rc = DB_ERR_GENERIC; goto done; }
    char *json = (char *)malloc((size_t)jl + 1); if (!json) { db_set_error(db, err, errcap, "内存不足，无法读取历史结果。"); rc = DB_ERR_GENERIC; goto done; }
    st = mysql_stmt_init(db->conn); if (!st) { free(json); rc = db_mysql_failure(db, NULL, err, errcap); goto done; }
    ParamList p2; pl_init(&p2); pl_i(&p2, id);
    const char *jsql = "SELECT result_json FROM optimization_runs WHERE id = ?";
    if (mysql_stmt_prepare(st, jsql, (unsigned long)strlen(jsql)) != 0 || mysql_stmt_bind_param(st, p2.b) != 0 || mysql_stmt_execute(st) != 0) { free(json); rc = db_mysql_failure(db, st, err, errcap); goto done; }
    unsigned long outlen = 0; bool is_null = 0; MYSQL_BIND out; memset(&out, 0, sizeof(out)); out.buffer_type = MYSQL_TYPE_STRING; out.buffer = json; out.buffer_length = (unsigned long)(jl + 1); out.length = &outlen; out.is_null = &is_null;
    if (mysql_stmt_bind_result(st, &out) != 0) { free(json); rc = db_mysql_failure(db, st, err, errcap); goto done; }
    { int fr = mysql_stmt_fetch(st); if (fr != 0 || is_null) { free(json); rc = db_mysql_failure(db, st, err, errcap); goto done; } json[outlen < (unsigned long)jl ? outlen : (unsigned long)jl] = 0; }
    *result_json = json; rc = DB_OK;
done: if (st) mysql_stmt_close(st); return rc;
}

int db_delete_run(Db *db, long long id, char *err, size_t errcap) {
    ParamList pl; pl_init(&pl); pl_i(&pl, id); unsigned long long affected = 0;
    DbResult rc = exec_params(db, "DELETE FROM optimization_runs WHERE id = ?", &pl, &affected, NULL, err, errcap); if (rc != DB_OK) return rc;
    if (affected == 0) { db_set_error(db, err, errcap, "历史运行不存在。"); return DB_ERR_NOT_FOUND; }
    return DB_OK;
}

int db_get_counts(Db *db, long long *cities, long long *roads, long long *runs, char *err, size_t errcap) {
    const char *sql = "SELECT (SELECT COUNT(*) FROM cities), (SELECT COUNT(*) FROM roads), (SELECT COUNT(*) FROM optimization_runs)";
    MYSQL_STMT *st = mysql_stmt_init(db->conn); if (!st) return db_mysql_failure(db, NULL, err, errcap);
    long long c = 0, r = 0, n = 0; bool nul[3] = {0}; unsigned long len[3] = {0}; MYSQL_BIND rb[3]; memset(rb, 0, sizeof(rb));
    for (int i = 0; i < 3; i++) { rb[i].buffer_type = MYSQL_TYPE_LONGLONG; rb[i].is_null = &nul[i]; rb[i].length = &len[i]; } rb[0].buffer = &c; rb[1].buffer = &r; rb[2].buffer = &n;
    DbResult rc = DB_OK;
    if (mysql_stmt_prepare(st, sql, (unsigned long)strlen(sql)) != 0 || mysql_stmt_execute(st) != 0 || mysql_stmt_bind_result(st, rb) != 0 || mysql_stmt_fetch(st) != 0) { rc = db_mysql_failure(db, st, err, errcap); }
    else { if (cities) *cities = c; if (roads) *roads = r; if (runs) *runs = n; }
    mysql_stmt_close(st); return rc;
}

int db_clear_all(Db *db, char *err, size_t errcap) {
    char scratch[512]; DbResult rc = simple_query(db, "START TRANSACTION", err, errcap); if (rc != DB_OK) return rc;
    static const char *dels[] = { "DELETE FROM run_edges", "DELETE FROM run_components", "DELETE FROM optimization_runs", "DELETE FROM roads", "DELETE FROM cities" };
    for (size_t i = 0; i < sizeof(dels) / sizeof(dels[0]); i++) { rc = simple_query(db, dels[i], err, errcap); if (rc != DB_OK) { (void)simple_query(db, "ROLLBACK", scratch, sizeof(scratch)); return rc; } }
    rc = simple_query(db, "COMMIT", err, errcap); if (rc != DB_OK) { (void)simple_query(db, "ROLLBACK", scratch, sizeof(scratch)); } return rc;
}

int db_insert_run(Db *db, const Graph *g, const AlgoResult *res, const char *result_json, long long *out_id, char *created_at, size_t created_cap, char *err, size_t errcap) {
    char scratch[512]; char fp[17]; graph_fingerprint_hex(g, fp);
    char costbuf[40]; snprintf(costbuf, sizeof(costbuf), "%.2f", res->total_cost);
    DbResult rc = simple_query(db, "START TRANSACTION", err, errcap); if (rc != DB_OK) return rc;
    unsigned long long run_id = 0;
    {
        ParamList pl; pl_init(&pl); pl_s(&pl, algorithm_name(res->algorithm));
        if (res->algorithm == ALGORITHM_PRIM && res->start_index >= 0 && res->start_index < g->n) { pl_i(&pl, (long long)g->vertices[res->start_index].id); pl_s(&pl, g->vertices[res->start_index].name); } else { pl_null(&pl); pl_null(&pl); }
        pl_i(&pl, res->n); pl_i(&pl, res->m); pl_i(&pl, res->connected ? 1 : 0); pl_i(&pl, res->component_count); pl_i(&pl, res->selected_count);
        pl_s(&pl, costbuf); pl_u(&pl, res->elapsed_ns); pl_u(&pl, res->operation_count); pl_u(&pl, res->comparison_count); pl_s(&pl, fp); pl_s(&pl, res->message); pl_s(&pl, result_json);
        const char *sql = "INSERT INTO optimization_runs (algorithm, start_city_id, start_city_name, city_count, road_count, connected, component_count, selected_count, total_cost, elapsed_ns, operation_count, comparison_count, graph_fingerprint, message, result_json) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)";
        rc = exec_params(db, sql, &pl, NULL, &run_id, err, errcap); if (rc != DB_OK) goto rollback;
    }
    for (int i = 0; i < res->component_count; i++) {
        char cb[40]; snprintf(cb, sizeof(cb), "%.2f", res->components[i].total_cost);
        ParamList pl; pl_init(&pl); pl_u(&pl, run_id); pl_i(&pl, res->components[i].component_no); pl_i(&pl, res->components[i].city_count); pl_i(&pl, res->components[i].edge_count); pl_s(&pl, cb);
        rc = exec_params(db, "INSERT INTO run_components (run_id, component_no, city_count, edge_count, total_cost) VALUES (?,?,?,?,?)", &pl, NULL, NULL, err, errcap); if (rc != DB_OK) goto rollback;
    }
    for (int i = 0; i < res->selected_count; i++) {
        const SelectedEdge *se = &res->selected[i]; const Edge *e = &g->edges[se->edge_index]; const Vertex *u = &g->vertices[e->u]; const Vertex *v = &g->vertices[e->v];
        char cb[40]; snprintf(cb, sizeof(cb), "%.2f", e->cost);
        ParamList pl; pl_init(&pl); pl_u(&pl, run_id); pl_i(&pl, se->component_no); pl_i(&pl, se->order); pl_i(&pl, se->edge_index); pl_i(&pl, (long long)e->id); pl_i(&pl, (long long)u->id); pl_i(&pl, (long long)v->id); pl_s(&pl, u->code); pl_s(&pl, u->name); pl_s(&pl, v->code); pl_s(&pl, v->name); pl_s(&pl, cb);
        rc = exec_params(db, "INSERT INTO run_edges (run_id, component_no, selection_order, edge_index, road_id_snapshot, u_city_id_snapshot, v_city_id_snapshot, u_code, u_name, v_code, v_name, cost) VALUES (?,?,?,?,?,?,?,?,?,?,?,?)", &pl, NULL, NULL, err, errcap); if (rc != DB_OK) goto rollback;
    }
    {
        char ts[40] = ""; const char *sql = "SELECT created_at FROM optimization_runs WHERE id = ?";
        MYSQL_STMT *st = mysql_stmt_init(db->conn); if (!st) { rc = db_mysql_failure(db, NULL, err, errcap); goto rollback; }
        ParamList pl; pl_init(&pl); pl_i(&pl, (long long)run_id); unsigned long len = 0; bool is_null = 0; MYSQL_BIND out; memset(&out, 0, sizeof(out)); out.buffer_type = MYSQL_TYPE_STRING; out.buffer = ts; out.buffer_length = sizeof(ts); out.length = &len; out.is_null = &is_null;
        if (mysql_stmt_prepare(st, sql, (unsigned long)strlen(sql)) != 0 || mysql_stmt_bind_param(st, pl.b) != 0 || mysql_stmt_execute(st) != 0 || mysql_stmt_bind_result(st, &out) != 0 || mysql_stmt_fetch(st) != 0) { rc = db_mysql_failure(db, st, err, errcap); mysql_stmt_close(st); goto rollback; }
        ts[len < sizeof(ts) ? len : sizeof(ts)-1] = 0; mysql_stmt_close(st);
        if (created_at && created_cap) snprintf(created_at, created_cap, "%s", ts);
    }
    rc = simple_query(db, "COMMIT", err, errcap); if (rc != DB_OK) goto rollback;
    if (out_id) *out_id = (long long)run_id; return DB_OK;
rollback:
    (void)simple_query(db, "ROLLBACK", scratch, sizeof(scratch)); return rc;
}

static int sample_city_index(const SampleCity *cities, size_t n, const char *code) { for (size_t i = 0; i < n; i++) if (strcmp(cities[i].code, code) == 0) return (int)i; return -1; }

int db_replace_with_sample(Db *db, int clear_history, int disconnected, char *err, size_t errcap) {
    const SampleCity *cities = disconnected ? SAMPLE_DISCONNECTED_CITIES : SAMPLE_CONNECTED_CITIES;
    const SampleRoad *roads = disconnected ? SAMPLE_DISCONNECTED_ROADS : SAMPLE_CONNECTED_ROADS;
    size_t nc = disconnected ? SAMPLE_DISCONNECTED_CITY_COUNT : SAMPLE_CONNECTED_CITY_COUNT;
    size_t nr = disconnected ? SAMPLE_DISCONNECTED_ROAD_COUNT : SAMPLE_CONNECTED_ROAD_COUNT;
    if (nc > 200) { db_set_error(db, err, errcap, "样例城市数量超出限制。"); return DB_ERR_GENERIC; }
    long long *ids = (long long *)calloc(nc, sizeof(long long)); if (!ids) { db_set_error(db, err, errcap, "内存不足。"); return DB_ERR_GENERIC; }
    char scratch[512]; DbResult rc = simple_query(db, "START TRANSACTION", err, errcap); if (rc != DB_OK) { free(ids); return rc; }
    static const char *hist_dels[] = { "DELETE FROM run_edges", "DELETE FROM run_components", "DELETE FROM optimization_runs" };
    if (clear_history) for (size_t i = 0; i < 3; i++) { rc = simple_query(db, hist_dels[i], err, errcap); if (rc != DB_OK) goto rollback; }
    rc = simple_query(db, "DELETE FROM roads", err, errcap); if (rc != DB_OK) goto rollback;
    rc = simple_query(db, "DELETE FROM cities", err, errcap); if (rc != DB_OK) goto rollback;
    for (size_t i = 0; i < nc; i++) {
        char xs[40], ys[40]; snprintf(xs, sizeof(xs), "%.2f", cities[i].x); snprintf(ys, sizeof(ys), "%.2f", cities[i].y);
        ParamList pl; pl_init(&pl); pl_s(&pl, cities[i].code); pl_s(&pl, cities[i].name); pl_s(&pl, xs); pl_s(&pl, ys); pl_s(&pl, cities[i].description);
        unsigned long long iid = 0; rc = exec_params(db, "INSERT INTO cities(code, name, x_coord, y_coord, description) VALUES (?,?,?,?,?)", &pl, NULL, &iid, err, errcap); if (rc != DB_OK) goto rollback; ids[i] = (long long)iid;
    }
    for (size_t i = 0; i < nr; i++) {
        int ia = sample_city_index(cities, nc, roads[i].a_code), ib = sample_city_index(cities, nc, roads[i].b_code);
        if (ia < 0 || ib < 0 || ia == ib) { db_set_error(db, err, errcap, "样例道路引用了无效城市。"); rc = DB_ERR_GENERIC; goto rollback; }
        long long a = ids[ia], b = ids[ib]; if (a > b) { long long t = a; a = b; b = t; }
        char cb[40]; snprintf(cb, sizeof(cb), "%.2f", roads[i].cost);
        ParamList pl; pl_init(&pl); pl_i(&pl, a); pl_i(&pl, b); pl_s(&pl, cb); pl_s(&pl, roads[i].note);
        rc = exec_params(db, "INSERT INTO roads(city_a_id, city_b_id, cost, note) VALUES (?,?,?,?)", &pl, NULL, NULL, err, errcap); if (rc != DB_OK) goto rollback;
    }
    rc = simple_query(db, "COMMIT", err, errcap); if (rc != DB_OK) goto rollback;
    free(ids); return DB_OK;
rollback:
    (void)simple_query(db, "ROLLBACK", scratch, sizeof(scratch)); free(ids); return rc;
}
