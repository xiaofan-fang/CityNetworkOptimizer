#ifndef CW_JSON_H
#define CW_JSON_H
#include <stddef.h>

typedef enum { JSON_NULL, JSON_BOOL, JSON_NUMBER, JSON_STRING, JSON_ARRAY, JSON_OBJECT } JsonType;

typedef struct JsonValue JsonValue;
struct JsonValue {
    JsonType type;
    int boolean;
    double number;
    char *string;
    JsonValue **items;
    char **keys;
    size_t count;
};

JsonValue *json_parse(const char *text, size_t len, char *err, size_t errcap);
void json_free(JsonValue *v);
const JsonValue *json_object_get(const JsonValue *obj, const char *key);
const char *json_string(const JsonValue *v);
int json_number(const JsonValue *v, double *out);
int json_int(const JsonValue *v, long long *out);
int json_bool(const JsonValue *v, int *out);

#endif