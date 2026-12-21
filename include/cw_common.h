#ifndef CW_COMMON_H
#define CW_COMMON_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define CW_MAX_CITIES 3000
#define CW_MAX_ROADS  20000
#define CW_CODE_CAP   17
#define CW_NAME_CAP   241
#define CW_NOTE_CAP   1001
#define CW_DESC_CAP   1501
#define CW_ERROR_FIELD 40
#define CW_ERROR_MSG   260

typedef struct {
    char field[CW_ERROR_FIELD];
    char message[CW_ERROR_MSG];
} CwError;

void cw_error_clear(CwError *err);
void cw_error_set(CwError *err, const char *field, const char *fmt, ...);
int cw_cli_equals(const char *a, const char *b);
void cw_sleep_ms(int ms);

#endif