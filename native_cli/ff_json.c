#include "ff_platform.h"
#include "ff_json.h"

#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char* s;
    size_t len;
    size_t pos;
} JParser;

static JVal* j_alloc(JType t) {
    JVal* v = (JVal*)calloc(1, sizeof(JVal));
    v->type = t;
    return v;
}

static void skip_ws(JParser* p) {
    while (p->pos < p->len) {
        char c = p->s[p->pos];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') p->pos++;
        else break;
    }
}

static void append_utf8(char** buf, size_t* n, size_t* cap, uint32_t cp) {
    char tmp[4];
    size_t k = 0;
    if (cp <= 0x7F) {
        tmp[0] = (char)cp; k = 1;
    } else if (cp <= 0x7FF) {
        tmp[0] = (char)(0xC0 | (cp >> 6));
        tmp[1] = (char)(0x80 | (cp & 0x3F));
        k = 2;
    } else if (cp <= 0xFFFF) {
        tmp[0] = (char)(0xE0 | (cp >> 12));
        tmp[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[2] = (char)(0x80 | (cp & 0x3F));
        k = 3;
    } else {
        tmp[0] = (char)(0xF0 | (cp >> 18));
        tmp[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        tmp[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[3] = (char)(0x80 | (cp & 0x3F));
        k = 4;
    }
    if (*n + k + 1 >= *cap) {
        *cap = (*cap + k + 32) * 2;
        *buf = (char*)realloc(*buf, *cap);
    }
    memcpy(*buf + *n, tmp, k);
    *n += k;
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return 0;
}

static char* parse_raw_string(JParser* p) {
    if (p->pos >= p->len || p->s[p->pos] != '"') return NULL;
    p->pos++;
    size_t cap = 64, n = 0;
    char* buf = (char*)malloc(cap);
    while (p->pos < p->len) {
        char c = p->s[p->pos++];
        if (c == '"') {
            buf[n] = '\0';
            return buf;
        }
        if (c == '\\' && p->pos < p->len) {
            char e = p->s[p->pos++];
            switch (e) {
                case '"': c = '"'; break;
                case '\\': c = '\\'; break;
                case '/': c = '/'; break;
                case 'b': c = '\b'; break;
                case 'f': c = '\f'; break;
                case 'n': c = '\n'; break;
                case 'r': c = '\r'; break;
                case 't': c = '\t'; break;
                case 'u':
                    if (p->pos + 4 <= p->len) {
                        uint32_t cp = (uint32_t)((hex_val(p->s[p->pos]) << 12) |
                                                 (hex_val(p->s[p->pos + 1]) << 8) |
                                                 (hex_val(p->s[p->pos + 2]) << 4) |
                                                  hex_val(p->s[p->pos + 3]));
                        p->pos += 4;
                        append_utf8(&buf, &n, &cap, cp);
                        continue;
                    }
                    break;
                default: c = e; break;
            }
        }
        if (n + 2 >= cap) {
            cap *= 2;
            buf = (char*)realloc(buf, cap);
        }
        buf[n++] = c;
    }
    free(buf);
    return NULL;
}

static JVal* parse_value(JParser* p);

static JVal* parse_array(JParser* p) {
    p->pos++; // skip '['
    JVal* v = j_alloc(J_ARR);
    skip_ws(p);
    if (p->pos < p->len && p->s[p->pos] == ']') {
        p->pos++;
        return v;
    }
    while (p->pos < p->len) {
        JVal* item = parse_value(p);
        if (!item) break;
        if (v->u.arr.count >= v->u.arr.cap) {
            v->u.arr.cap = v->u.arr.cap ? v->u.arr.cap * 2 : 8;
            v->u.arr.items = (JVal**)realloc(v->u.arr.items, (size_t)v->u.arr.cap * sizeof(JVal*));
        }
        v->u.arr.items[v->u.arr.count++] = item;
        skip_ws(p);
        if (p->pos < p->len && p->s[p->pos] == ',') {
            p->pos++;
            skip_ws(p);
        } else if (p->pos < p->len && p->s[p->pos] == ']') {
            p->pos++;
            return v;
        } else {
            break;
        }
    }
    j_free(v);
    return NULL;
}

static JVal* parse_object(JParser* p) {
    p->pos++; // skip '{'
    JVal* v = j_alloc(J_OBJ);
    skip_ws(p);
    if (p->pos < p->len && p->s[p->pos] == '}') {
        p->pos++;
        return v;
    }
    while (p->pos < p->len) {
        skip_ws(p);
        char* key = parse_raw_string(p);
        if (!key) break;
        skip_ws(p);
        if (p->pos >= p->len || p->s[p->pos] != ':' || j_obj_get(v,key)) { free(key); break; }
        p->pos++;
        skip_ws(p);
        JVal* val = parse_value(p);
        if (!val) {
            free(key);
            break;
        }
        if (v->u.obj.count >= v->u.obj.cap) {
            v->u.obj.cap = v->u.obj.cap ? v->u.obj.cap * 2 : 8;
            v->u.obj.pairs = (JKV*)realloc(v->u.obj.pairs, (size_t)v->u.obj.cap * sizeof(JKV));
        }
        v->u.obj.pairs[v->u.obj.count].key = key;
        v->u.obj.pairs[v->u.obj.count].val = val;
        v->u.obj.count++;
        skip_ws(p);
        if (p->pos < p->len && p->s[p->pos] == ',') {
            p->pos++;
        } else if (p->pos < p->len && p->s[p->pos] == '}') {
            p->pos++;
            return v;
        } else {
            break;
        }
    }
    j_free(v);
    return NULL;
}

static JVal* parse_value(JParser* p) {
    skip_ws(p);
    if (p->pos >= p->len) return NULL;
    char c = p->s[p->pos];
    if (c == '"') {
        JVal* v = j_alloc(J_STR);
        v->u.str = parse_raw_string(p);
        if (!v->u.str) { free(v); return NULL; }
        return v;
    }
    if (c == '{') return parse_object(p);
    if (c == '[') return parse_array(p);
    if (c == 't' && p->pos + 4 <= p->len && strncmp(p->s + p->pos, "true", 4) == 0) {
        p->pos += 4;
        JVal* v = j_alloc(J_BOOL);
        v->u.b = 1;
        return v;
    }
    if (c == 'f' && p->pos + 5 <= p->len && strncmp(p->s + p->pos, "false", 5) == 0) {
        p->pos += 5;
        JVal* v = j_alloc(J_BOOL);
        v->u.b = 0;
        return v;
    }
    if (c == 'n' && p->pos + 4 <= p->len && strncmp(p->s + p->pos, "null", 4) == 0) {
        p->pos += 4;
        return j_alloc(J_NULL);
    }
    if (c == '-' || isdigit((unsigned char)c)) {
        char* end = NULL;
        errno=0;
        double num = strtod(p->s + p->pos, &end);
        if (end != p->s + p->pos && errno!=ERANGE && num>=-FLT_MAX && num<=FLT_MAX) {
            p->pos = (size_t)(end - p->s);
            JVal* v = j_alloc(J_NUM);
            v->u.num = num;
            return v;
        }
    }
    return NULL;
}

JVal* j_parse_str(const char* src, size_t len) {
    JParser p = {src, len, 0};
    JVal* root=parse_value(&p);
    skip_ws(&p);
    if (p.pos!=p.len) { j_free(root); return NULL; }
    return root;
}

JVal* j_parse_file(const char* path) {
    FILE* f = ff_open(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0) {
        fclose(f);
        return NULL;
    }
    char* buf = (char*)malloc((size_t)sz + 1);
    size_t rd = fread(buf, 1, (size_t)sz, f);
    buf[rd] = '\0';
    fclose(f);
    JVal* root = j_parse_str(buf, rd);
    free(buf);
    return root;
}

void j_free(JVal* v) {
    if (!v) return;
    if (v->type == J_STR) free(v->u.str);
    else if (v->type == J_ARR) {
        for (int i = 0; i < v->u.arr.count; ++i) j_free(v->u.arr.items[i]);
        free(v->u.arr.items);
    } else if (v->type == J_OBJ) {
        for (int i = 0; i < v->u.obj.count; ++i) {
            free(v->u.obj.pairs[i].key);
            j_free(v->u.obj.pairs[i].val);
        }
        free(v->u.obj.pairs);
    }
    free(v);
}

const JVal* j_obj_get(const JVal* obj, const char* key) {
    if (!obj || obj->type != J_OBJ || !key) return NULL;
    for (int i = 0; i < obj->u.obj.count; ++i) {
        if (strcmp(obj->u.obj.pairs[i].key, key) == 0) return obj->u.obj.pairs[i].val;
    }
    return NULL;
}

const char* j_str(const JVal* v, const char* def) {
    if (!v || v->type != J_STR || !v->u.str) return def;
    return v->u.str;
}

double j_num(const JVal* v, double def) {
    if (!v) return def;
    if (v->type == J_NUM) return v->u.num;
    if (v->type == J_BOOL) return v->u.b ? 1.0 : 0.0;
    return def;
}

int j_bool(const JVal* v, int def) {
    if (!v) return def;
    if (v->type == J_BOOL) return v->u.b;
    if (v->type == J_NUM) return v->u.num != 0.0;
    return def;
}

int j_arr_len(const JVal* arr) {
    if (!arr || arr->type != J_ARR) return 0;
    return arr->u.arr.count;
}

const JVal* j_arr_get(const JVal* arr, int idx) {
    if (!arr || arr->type != J_ARR || idx < 0 || idx >= arr->u.arr.count) return NULL;
    return arr->u.arr.items[idx];
}
