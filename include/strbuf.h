#ifndef CW_STRBUF_H
#define CW_STRBUF_H
#include <stddef.h>

typedef struct {
    char *data;
    size_t len;
    size_t cap;
    int failed;
} StrBuf;

void sb_init(StrBuf *sb);
void sb_free(StrBuf *sb);
int sb_append_n(StrBuf *sb, const char *s, size_t n);
int sb_append(StrBuf *sb, const char *s);
int sb_append_char(StrBuf *sb, char ch);
int sb_appendf(StrBuf *sb, const char *fmt, ...);
int sb_append_json_string(StrBuf *sb, const char *s);
char *sb_detach(StrBuf *sb);

#endif