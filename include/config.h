#ifndef CW_CONFIG_H
#define CW_CONFIG_H
#include <stddef.h>

typedef struct {
    char db_host[128];
    unsigned db_port;
    char db_user[65];
    char db_password[193];
    char db_name[65];
    unsigned http_port;
    char browser_host[64];
    char web_root[512];
} AppConfig;

void config_defaults(AppConfig *cfg);
int config_load_file(AppConfig *cfg, const char *path, char *err, size_t errcap);
int config_apply_env(AppConfig *cfg, char *err, size_t errcap);

#endif