#include "config.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_str(char *dst, size_t cap, const char *src) { if (cap) { snprintf(dst, cap, "%s", src ? src : ""); } }
static char *trim(char *s) { while (*s && isspace((unsigned char)*s)) s++; size_t n = strlen(s); while (n && isspace((unsigned char)s[n-1])) s[--n] = '\0'; return s; }

void config_defaults(AppConfig *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    copy_str(cfg->db_host, sizeof(cfg->db_host), "127.0.0.1");
    cfg->db_port = 3306;
    copy_str(cfg->db_user, sizeof(cfg->db_user), "citywire_app");
    cfg->db_password[0] = '\0';
    copy_str(cfg->db_name, sizeof(cfg->db_name), "citywire");
    cfg->http_port = 8080;
    copy_str(cfg->browser_host, sizeof(cfg->browser_host), "127.0.0.1");
    copy_str(cfg->web_root, sizeof(cfg->web_root), "web");
}

static int parse_uint(const char *s, unsigned *out, unsigned lo, unsigned hi) {
    char *end = NULL; errno = 0; unsigned long v = strtoul(s, &end, 10);
    if (errno || !end || *end != '\0' || v < lo || v > hi) return 0;
    *out = (unsigned)v; return 1;
}

static int parse_line(AppConfig *cfg, char *section, char *line, int line_no, char *err, size_t errcap) {
    char *p = trim(line); if (*p == '\0' || *p == '#' || *p == ';') return 0;
    if (*p == '[') {
        char *end = strchr(p, ']'); if (!end) { snprintf(err, errcap, "配置文件第 %d 行：节名缺少 ]。", line_no); return -1; } *end = '\0'; copy_str(section, 32, trim(p + 1)); return 0;
    }
    char *eq = strchr(p, '='); if (!eq) { snprintf(err, errcap, "配置文件第 %d 行：缺少 =。", line_no); return -1; } *eq = '\0';
    char *key = trim(p), *val = trim(eq + 1);
    size_t vn = strlen(val); if (vn >= 2 && ((val[0] == '"' && val[vn-1] == '"') || (val[0] == '\'' && val[vn-1] == '\''))) { val[vn-1] = '\0'; val++; }
    if (strcmp(section, "database") == 0) {
        if (strcmp(key, "host") == 0) copy_str(cfg->db_host, sizeof(cfg->db_host), val);
        else if (strcmp(key, "port") == 0) { if (!parse_uint(val, &cfg->db_port, 1, 65535)) { snprintf(err, errcap, "配置文件第 %d 行：数据库端口无效。", line_no); return -1; } }
        else if (strcmp(key, "name") == 0) copy_str(cfg->db_name, sizeof(cfg->db_name), val);
        else if (strcmp(key, "user") == 0) copy_str(cfg->db_user, sizeof(cfg->db_user), val);
        else if (strcmp(key, "password") == 0) copy_str(cfg->db_password, sizeof(cfg->db_password), val);
        else { snprintf(err, errcap, "配置文件第 %d 行：未知数据库配置项 %s。", line_no, key); return -1; }
    } else if (strcmp(section, "server") == 0) {
        if (strcmp(key, "port") == 0) { if (!parse_uint(val, &cfg->http_port, 1024, 65535)) { snprintf(err, errcap, "配置文件第 %d 行：HTTP 端口须在 1024~65535。", line_no); return -1; } }
        else if (strcmp(key, "browser_host") == 0) copy_str(cfg->browser_host, sizeof(cfg->browser_host), val);
        else if (strcmp(key, "web_root") == 0) copy_str(cfg->web_root, sizeof(cfg->web_root), val);
        else { snprintf(err, errcap, "配置文件第 %d 行：未知服务器配置项 %s。", line_no, key); return -1; }
    } else { snprintf(err, errcap, "配置文件第 %d 行：未知配置节 [%s]。", line_no, section); return -1; }
    return 0;
}

int config_load_file(AppConfig *cfg, const char *path, char *err, size_t errcap) {
    FILE *fp = fopen(path, "rb"); if (!fp) { snprintf(err, errcap, "无法打开配置文件：%s", path); return -1; }
    char section[32] = ""; char line[1024]; int line_no = 0; int rc = 0;
    while (fgets(line, sizeof(line), fp)) {
        line_no++; if (!strchr(line, '\n') && !feof(fp)) { snprintf(err, errcap, "配置文件第 %d 行过长。", line_no); rc = -1; break; }
        if (parse_line(cfg, section, line, line_no, err, errcap) != 0) { rc = -1; break; }
    }
    fclose(fp); return rc;
}

static int env_uint(const char *name, unsigned *out, unsigned lo, unsigned hi, char *err, size_t errcap) {
    const char *v = getenv(name); if (!v || !*v) return 0;
    if (!parse_uint(v, out, lo, hi)) { snprintf(err, errcap, "环境变量 %s 的值无效。", name); return -1; }
    return 1;
}

int config_apply_env(AppConfig *cfg, char *err, size_t errcap) {
    const char *v;
    if ((v = getenv("CITYWIRE_DB_HOST")) && *v) copy_str(cfg->db_host, sizeof(cfg->db_host), v);
    if ((v = getenv("CITYWIRE_DB_USER")) && *v) copy_str(cfg->db_user, sizeof(cfg->db_user), v);
    if ((v = getenv("CITYWIRE_DB_PASSWORD")) != NULL) copy_str(cfg->db_password, sizeof(cfg->db_password), v);
    if ((v = getenv("CITYWIRE_DB_NAME")) && *v) copy_str(cfg->db_name, sizeof(cfg->db_name), v);
    if ((v = getenv("CITYWIRE_WEB_ROOT")) && *v) copy_str(cfg->web_root, sizeof(cfg->web_root), v);
    int t = env_uint("CITYWIRE_DB_PORT", &cfg->db_port, 1, 65535, err, errcap); if (t < 0) return -1;
    t = env_uint("CITYWIRE_HTTP_PORT", &cfg->http_port, 1024, 65535, err, errcap); if (t < 0) return -1;
    if (!cfg->db_name[0] || !cfg->db_user[0] || !cfg->db_host[0]) { snprintf(err, errcap, "数据库主机、用户名和数据库名不能为空。"); return -1; }
    return 0;
}