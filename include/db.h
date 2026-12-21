#ifndef CW_DB_H
#define CW_DB_H
#include <mysql.h>
#include "config.h"
#include "cw_common.h"
#include "algorithms.h"
#include "sample_data.h"
#include <stddef.h>

typedef struct {
    long long id;
    char code[CW_CODE_CAP];
    char name[CW_NAME_CAP];
    double x, y;
    char description[CW_DESC_CAP];
    char created_at[40];
    char updated_at[40];
} CityRecord;

typedef struct {
    long long id;
    long long city_a_id, city_b_id;
    char a_code[CW_CODE_CAP], a_name[CW_NAME_CAP];
    char b_code[CW_CODE_CAP], b_name[CW_NAME_CAP];
    double cost;
    char note[CW_NOTE_CAP];
    char created_at[40];
    char updated_at[40];
} RoadRecord;

typedef struct {
    long long id;
    char algorithm[16];
    int has_start;
    long long start_city_id;
    char start_city_name[CW_NAME_CAP];
    int city_count;
    int road_count;
    int connected;
    int component_count;
    int selected_count;
    double total_cost;
    unsigned long long elapsed_ns;
    unsigned long long operation_count;
    unsigned long long comparison_count;
    char graph_fingerprint[17];
    char message[400];
    char created_at[40];
} RunSummary;

typedef enum {
    DB_OK = 0,
    DB_ERR_GENERIC = -1,
    DB_ERR_NOT_FOUND = -2,
    DB_ERR_CONFLICT = -3,
    DB_ERR_FK_MISSING = -4
} DbResult;

typedef struct {
    MYSQL *conn;
    AppConfig cfg;
    int has_cfg;
    unsigned last_errno;
    char last_error[512];
} Db;

int db_connect(Db *db, const AppConfig *cfg, char *err, size_t errcap);
void db_close(Db *db);
int db_ensure(Db *db, char *err, size_t errcap);
const char *db_server_version(Db *db);

int db_list_cities(Db *db, CityRecord **out, size_t *count, char *err, size_t errcap);
int db_city_exists(Db *db, long long id);
int db_create_city(Db *db, const char *code, const char *name, double x, double y, const char *description, long long *out_id, char *err, size_t errcap);
int db_update_city(Db *db, long long id, const char *code, const char *name, double x, double y, const char *description, char *err, size_t errcap);
int db_update_city_position(Db *db, long long id, double x, double y, char *err, size_t errcap);
int db_delete_city(Db *db, long long id, int *out_removed_roads, char *err, size_t errcap);

int db_list_roads(Db *db, RoadRecord **out, size_t *count, char *err, size_t errcap);
int db_create_road(Db *db, long long city_a_id, long long city_b_id, double cost, const char *note, long long *out_id, char *err, size_t errcap);
int db_update_road(Db *db, long long id, long long city_a_id, long long city_b_id, double cost, const char *note, char *err, size_t errcap);
int db_delete_road(Db *db, long long id, char *err, size_t errcap);

int db_insert_run(Db *db, const Graph *g, const AlgoResult *result, const char *result_json, long long *out_id, char *created_at, size_t created_cap, char *err, size_t errcap);
int db_list_runs(Db *db, int limit, RunSummary **out, size_t *count, char *err, size_t errcap);
int db_get_run(Db *db, long long id, RunSummary *summary, char **result_json, char *err, size_t errcap);
int db_delete_run(Db *db, long long id, char *err, size_t errcap);
int db_get_counts(Db *db, long long *cities, long long *roads, long long *runs, char *err, size_t errcap);

int db_clear_all(Db *db, char *err, size_t errcap);
int db_replace_with_sample(Db *db, int clear_history, int disconnected, char *err, size_t errcap);

#endif