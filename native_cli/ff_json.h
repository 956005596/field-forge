#ifndef FF_JSON_H
#define FF_JSON_H

#include <stddef.h>

typedef enum {
    J_NULL = 0,
    J_BOOL,
    J_NUM,
    J_STR,
    J_ARR,
    J_OBJ
} JType;

typedef struct JVal JVal;

typedef struct {
    char* key;
    JVal* val;
} JKV;

struct JVal {
    JType type;
    union {
        int b;
        double num;
        char* str;
        struct { JVal** items; int count; int cap; } arr;
        struct { JKV* pairs; int count; int cap; } obj;
    } u;
};

JVal* j_parse_str(const char* src, size_t len);
JVal* j_parse_file(const char* path);
void j_free(JVal* v);

const JVal* j_obj_get(const JVal* obj, const char* key);
const char* j_str(const JVal* v, const char* def);
double j_num(const JVal* v, double def);
int j_bool(const JVal* v, int def);
int j_arr_len(const JVal* arr);
const JVal* j_arr_get(const JVal* arr, int idx);

#endif // FF_JSON_H
