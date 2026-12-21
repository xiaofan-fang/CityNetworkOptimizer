#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include "mongoose.h"
#include "api.h"
#include "time_util.h"
#include <mysql.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <shellapi.h>
#else
#include <unistd.h>
#include <limits.h>
#endif

static volatile sig_atomic_t g_running = 1;
static void on_signal(int sig) { (void)sig; g_running = 0; }

static int file_exists(const char *path) { FILE *f = fopen(path, "rb"); if (!f) return 0; fclose(f); return 1; }
static int is_abs_path(const char *p) { return (p && (p[0] == '/' || p[0] == '\\' || p[1] == ':')); }
static void path_dirname(char *path) { char *a = strrchr(path, '/'); char *b = strrchr(path, '\\'); char *p = a > b ? a : b; if (p) *p = 0; else path[0] = 0; }
static int get_exe_dir(char *out, size_t cap) {
#ifdef _WIN32
    char buf[1024]; DWORD n = GetModuleFileNameA(NULL, buf, (DWORD)sizeof(buf)); if (n == 0 || n >= sizeof(buf)) return -1; snprintf(out, cap, "%s", buf); path_dirname(out); return 0;
#else
    ssize_t n = readlink("/proc/self/exe", out, cap - 1); if (n <= 0) return -1; out[n] = 0; path_dirname(out); return 0;
#endif
}
static int get_cwd(char *out, size_t cap) {
#ifdef _WIN32
    if (!_getcwd(out, (int)cap)) return -1; return 0;
#else
    if (!getcwd(out, cap)) return -1; return 0;
#endif
}
static int search_upwards(const char *start_dir, const char *rel, char *out, size_t cap) {
    char cur[1024]; snprintf(cur, sizeof(cur), "%s", start_dir); char trial[1600];
    for (int depth = 0; depth < 8 && cur[0]; depth++) {
        snprintf(trial, sizeof(trial), "%s/%s", cur, rel); if (file_exists(trial)) { snprintf(out, cap, "%s", trial); return 1; }
        char parent[1024]; snprintf(parent, sizeof(parent), "%s", cur); path_dirname(parent); if (strcmp(parent, cur) == 0 || parent[0] == 0) break; snprintf(cur, sizeof(cur), "%s", parent);
    }
    return 0;
}
static int find_config(const char *cli, char *out, size_t cap) {
    if (cli && cli[0]) { snprintf(out, cap, "%s", cli); return 1; }
    char cwd[1024], exe[1024]; cwd[0] = 0; exe[0] = 0; get_cwd(cwd, sizeof(cwd)); get_exe_dir(exe, sizeof(exe));
    if (cwd[0] && search_upwards(cwd, "config.ini", out, cap)) return 1;
    if (exe[0] && search_upwards(exe, "config.ini", out, cap)) return 1;
    if (cwd[0] && search_upwards(cwd, "config.example.ini", out, cap)) { printf("[配置] 未找到 config.ini，暂用 config.example.ini（请复制并填写真实密码）。\n"); return 1; }
    if (exe[0] && search_upwards(exe, "config.example.ini", out, cap)) { printf("[配置] 未找到 config.ini，暂用 config.example.ini（请复制并填写真实密码）。\n"); return 1; }
    return 0;
}
static int resolve_web_root(const AppConfig *cfg, const char *cli, const char *config_path, char *out, size_t cap) {
    char cwd[1024], exe[1024]; cwd[0] = 0; exe[0] = 0; get_cwd(cwd, sizeof(cwd)); get_exe_dir(exe, sizeof(exe)); char trial[1800];
    if (cli && cli[0]) { snprintf(out, cap, "%s", cli); return 1; }
    const char *candidates[5]; char confdir[1024] = ""; if (config_path && config_path[0]) { snprintf(confdir, sizeof(confdir), "%s", config_path); path_dirname(confdir); }
    candidates[0] = cfg->web_root; candidates[1] = confdir; candidates[2] = cwd; candidates[3] = exe; candidates[4] = NULL;
    for (int i = 0; i < 4; i++) {
        if (!candidates[i] || !candidates[i][0]) continue;
        if (i == 0) {
            if (is_abs_path(candidates[i])) snprintf(trial, sizeof(trial), "%s/index.html", candidates[i]);
            else snprintf(trial, sizeof(trial), "%s/%s/index.html", confdir[0] ? confdir : cwd, candidates[i]);
        } else snprintf(trial, sizeof(trial), "%s/web/index.html", candidates[i]);
        if (file_exists(trial)) {
            if (i == 0) {
                if (is_abs_path(candidates[i])) snprintf(out, cap, "%s", candidates[i]);
                else snprintf(out, cap, "%s/%s", confdir[0] ? confdir : cwd, candidates[i]);
            } else snprintf(out, cap, "%s/web", candidates[i]);
            return 1;
        }
    }
    if (cwd[0] && search_upwards(cwd, "web/index.html", trial, sizeof(trial))) { path_dirname(trial); snprintf(out, cap, "%s", trial); return 1; }
    if (exe[0] && search_upwards(exe, "web/index.html", trial, sizeof(trial))) { path_dirname(trial); snprintf(out, cap, "%s", trial); return 1; }
    snprintf(out, cap, "%s", cfg->web_root[0] ? cfg->web_root : "web"); return 0;
}

static void open_browser(const char *url) {
#ifdef _WIN32
    HINSTANCE r = ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL); if ((INT_PTR)r <= 32) printf("[提示] 自动打开浏览器失败，请手动访问：%s\n", url);
#else
    char cmd[1024]; snprintf(cmd, sizeof(cmd), "xdg-open '%s' >/dev/null 2>&1 &", url); (void)system(cmd);
#endif
}

static void on_http_event(struct mg_connection *c, int ev, void *ev_data) {
    if (ev == MG_EV_HTTP_MSG) { AppContext *app = (AppContext *)c->fn_data; api_handle(app, c, (struct mg_http_message *)ev_data); }
}

static void print_help(void) {
    printf("城市通信网络布线优化系统 - 本地服务\n");
    printf("用法: citywire_server [--config 路径] [--web-root 路径] [--port 端口] [--no-browser]\n");
    printf("配置优先级: 命令行 > 环境变量 CITYWIRE_* > config.ini > 默认值\n");
}

int main(int argc, char **argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    const char *cli_config = NULL, *cli_web = NULL; int cli_port = 0; int no_browser = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) cli_config = argv[++i];
        else if (strcmp(argv[i], "--web-root") == 0 && i + 1 < argc) cli_web = argv[++i];
        else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) cli_port = atoi(argv[++i]);
        else if (strcmp(argv[i], "--no-browser") == 0) no_browser = 1;
        else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) { print_help(); return 0; }
        else { printf("未知参数：%s\n", argv[i]); print_help(); return 2; }
    }
    if (cli_port < 0 || (cli_port > 0 && (cli_port < 1024 || cli_port > 65535))) { printf("无效端口：%d\n", cli_port); return 2; }
    AppConfig cfg; config_defaults(&cfg); char config_path[1200] = ""; char cfg_err[512] = "";
    int found_cfg = find_config(cli_config, config_path, sizeof(config_path));
    if (found_cfg) { if (config_load_file(&cfg, config_path, cfg_err, sizeof(cfg_err)) != 0) { printf("[配置错误] %s\n", cfg_err); return 2; } printf("[配置] %s\n", config_path); }
    else { printf("[配置] 未找到 config.ini，将使用环境变量/默认值。\n"); }
    if (config_apply_env(&cfg, cfg_err, sizeof(cfg_err)) != 0) { printf("[配置错误] %s\n", cfg_err); return 2; }
    if (cli_port > 0) cfg.http_port = (unsigned)cli_port;
    char web_root[1024]; if (!resolve_web_root(&cfg, cli_web, found_cfg ? config_path : NULL, web_root, sizeof(web_root))) { printf("[提示] 未定位到 web/index.html；请检查 --web-root 或 config.ini 的 web_root。\n"); }
    printf("城市通信网络布线优化系统 v1.0.0\n"); printf("[前端] %s\n", web_root);
    char index_probe[1300]; snprintf(index_probe, sizeof(index_probe), "%s/index.html", web_root); if (!file_exists(index_probe)) printf("[警告] 未找到 web/index.html，前端将返回错误提示。\n");

    mysql_library_init(0, NULL, NULL);
    Db db; memset(&db, 0, sizeof(db)); char db_err[512] = "";
    int drc = db_connect(&db, &cfg, db_err, sizeof(db_err));
    if (drc != DB_OK) { printf("[数据库] 连接/初始化失败：%s\n", db_err); printf("[数据库] 服务仍会启动；请在浏览器中查看错误提示并修复 MySQL 后重试。\n"); }
    else { printf("[数据库] 已连接 MySQL %s（%s@%s:%u/%s），5 张业务表校验通过。\n", db_server_version(&db), cfg.db_user, cfg.db_host, cfg.db_port, cfg.db_name); }
    AppContext app; memset(&app, 0, sizeof(app)); app.db = &db; app.cfg = &cfg; snprintf(app.web_root, sizeof(app.web_root), "%s", web_root);
    struct mg_mgr mgr; mg_mgr_init(&mgr); mg_log_set(MG_LL_ERROR); struct mg_connection *listener = NULL; unsigned port = cfg.http_port; char url[128];
    for (int attempt = 0; attempt < 30 && port <= 65535; attempt++, port++) { snprintf(url, sizeof(url), "http://%s:%u", cfg.browser_host[0] ? cfg.browser_host : "127.0.0.1", port); listener = mg_http_listen(&mgr, url, on_http_event, &app); if (listener) break; }
    if (!listener) { printf("[错误] 无法在 %u 起的 30 个端口中监听；请修改 config.ini 的 server.port。\n", cfg.http_port); mg_mgr_free(&mgr); db_close(&db); mysql_library_end(); return 1; }
    printf("[服务] 已监听：%s/ （仅本机访问）\n", url); printf("[提示] 按 Ctrl+C 停止服务。\n"); fflush(stdout);
    if (!no_browser) open_browser(url);
    signal(SIGINT, on_signal); signal(SIGTERM, on_signal);
    while (g_running) { mg_mgr_poll(&mgr, 100); }
    printf("\n[服务] 正在停止...\n"); mg_mgr_free(&mgr); db_close(&db); mysql_library_end(); return 0;
}
