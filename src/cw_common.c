#include "cw_common.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

void cw_error_clear(CwError *err) {
    if (err) { err->field[0] = '\0'; err->message[0] = '\0'; }
}

void cw_error_set(CwError *err, const char *field, const char *fmt, ...) {
    va_list ap;
    if (!err) return;
    snprintf(err->field, sizeof(err->field), "%s", field ? field : "general");
    va_start(ap, fmt);
    vsnprintf(err->message, sizeof(err->message), fmt, ap);
    va_end(ap);
}

int cw_cli_equals(const char *a, const char *b) {
    unsigned char ca, cb;
    if (!a || !b) return 0;
    for (;;) {
        ca = (unsigned char)*a++; cb = (unsigned char)*b++;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca + ('a' - 'A'));
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb + ('a' - 'A'));
        if (ca != cb) return 0;
        if (ca == 0) return 1;
    }
}

void cw_sleep_ms(int ms) {
    if (ms <= 0) return;
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
#endif
}