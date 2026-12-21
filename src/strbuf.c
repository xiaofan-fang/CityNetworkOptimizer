#include "strbuf.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void sb_init(StrBuf *sb) { if (sb) { sb->data = NULL; sb->len = 0; sb->cap = 0; sb->failed = 0; } }
void sb_free(StrBuf *sb) { if (sb) { free(sb->data); sb->data = NULL; sb->len = sb->cap = 0; sb->failed = 0; } }

static int sb_reserve(StrBuf *sb, size_t extra) {
    if (sb->failed) return -1;
    if (extra > (size_t)-1 - sb->len - 1) { sb->failed = 1; return -1; }
    size_t need = sb->len + extra + 1;
    if (need <= sb->cap) return 0;
    size_t cap = sb->cap ? sb->cap : 128;
    while (cap < need) cap *= 2;
    char *p = (char *)realloc(sb->data, cap);
    if (!p) { sb->failed = 1; return -1; }
    sb->data = p; sb->cap = cap;
    return 0;
}

int sb_append_n(StrBuf *sb, const char *s, size_t n) {
    if (!sb || (!s && n)) return -1;
    if (sb_reserve(sb, n) != 0) return -1;
    if (n) memcpy(sb->data + sb->len, s, n);
    sb->len += n; sb->data[sb->len] = '\0';
    return 0;
}
int sb_append(StrBuf *sb, const char *s) { return sb_append_n(sb, s, s ? strlen(s) : 0); }
int sb_append_char(StrBuf *sb, char ch) { return sb_append_n(sb, &ch, 1); }

int sb_appendf(StrBuf *sb, const char *fmt, ...) {
    if (!sb || !fmt) return -1;
    char tmp[1024];
    va_list ap, ap2;
    va_start(ap, fmt); va_copy(ap2, ap);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n < 0) { va_end(ap2); sb->failed = 1; return -1; }
    if ((size_t)n < sizeof(tmp)) { va_end(ap2); return sb_append_n(sb, tmp, (size_t)n); }
    char *big = (char *)malloc((size_t)n + 1);
    if (!big) { va_end(ap2); sb->failed = 1; return -1; }
    vsnprintf(big, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    int rc = sb_append_n(sb, big, (size_t)n);
    free(big);
    return rc;
}

int sb_append_json_string(StrBuf *sb, const char *s) {
    if (sb_append_char(sb, '"') != 0) return -1;
    if (!s) s = "";
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char c = *p;
        switch (c) {
            case '"': if (sb_append_n(sb, "\\\"", 2)) return -1; break;
            case '\\': if (sb_append_n(sb, "\\\\", 2)) return -1; break;
            case '\b': if (sb_append_n(sb, "\\b", 2)) return -1; break;
            case '\f': if (sb_append_n(sb, "\\f", 2)) return -1; break;
            case '\n': if (sb_append_n(sb, "\\n", 2)) return -1; break;
            case '\r': if (sb_append_n(sb, "\\r", 2)) return -1; break;
            case '\t': if (sb_append_n(sb, "\\t", 2)) return -1; break;
            case '<': if (sb_append_n(sb, "\\u003c", 6)) return -1; break;
            case '>': if (sb_append_n(sb, "\\u003e", 6)) return -1; break;
            case '&': if (sb_append_n(sb, "\\u0026", 6)) return -1; break;
            default:
                if (c < 0x20) { if (sb_appendf(sb, "\\u%04x", (unsigned)c)) return -1; }
                else if (sb_append_char(sb, (char)c)) return -1;
        }
    }
    return sb_append_char(sb, '"');
}

char *sb_detach(StrBuf *sb) {
    if (!sb || sb->failed) { if(sb) sb_free(sb); return NULL; }
    if (!sb->data) { sb->data = (char *)malloc(1); if (sb->data) sb->data[0] = '\0'; }
    char *p = sb->data; sb->data = NULL; sb->len = sb->cap = 0;
    return p;
}