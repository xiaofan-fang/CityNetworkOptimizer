#ifndef CW_API_H
#define CW_API_H
#include "db.h"
#include "config.h"
struct mg_connection;
struct mg_http_message;
typedef struct {
    Db *db;
    const AppConfig *cfg;
    char web_root[1024];
} AppContext;
void api_handle(AppContext *app, struct mg_connection *c, struct mg_http_message *hm);
#endif