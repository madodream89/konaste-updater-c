#include "kbin.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KBIN_SIGNATURE   0xA0
#define KBIN_COMPRESSED  0x42
#define KBIN_UNCOMPRESSED 0x45
#define KBIN_ENCODING_CP932 0x80

#define T_VOID     1
#define T_S8       2
#define T_U8       3
#define T_S16      4
#define T_U16      5
#define T_S32      6
#define T_U32      7
#define T_S64      8
#define T_U64      9
#define T_BIN      10
#define T_STR      11
#define T_IP4      12
#define T_TIME     13
#define T_FLOAT    14
#define T_DOUBLE   15
#define T_BOOL     52
#define T_ATTR     46
#define T_NODE_END 190
#define T_SECTION_END 191
#define T_ARRAY_FLAG 64

static const char *sixbit_chars =
    "0123456789:ABCDEFGHIJKLMNOPQRSTUVWXYZ_abcdefghijklmnopqrstuvwxyz";

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
} Blob;

static int blob_reserve(Blob *b, size_t extra) {
    if (b->len + extra <= b->cap) return 0;
    size_t cap = b->cap ? b->cap : 256;
    while (cap < b->len + extra) cap *= 2;
    uint8_t *p = realloc(b->data, cap);
    if (!p) return -1;
    b->data = p;
    b->cap = cap;
    return 0;
}

static int blob_put(Blob *b, const void *src, size_t n) {
    if (blob_reserve(b, n)) return -1;
    memcpy(b->data + b->len, src, n);
    b->len += n;
    return 0;
}

static int blob_byte(Blob *b, uint8_t v) { return blob_put(b, &v, 1); }

static int blob_u32be(Blob *b, uint32_t v) {
    uint8_t t[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
    return blob_put(b, t, 4);
}

static uint32_t rd_u32be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

/* ------------------------------------------------------------------ */
/* Decoder                                                             */
/* ------------------------------------------------------------------ */

typedef struct {
    const uint8_t *buf;
    size_t len;
    size_t np;          /* position in the node buffer */
    size_t node_end;
    size_t data_start;
    size_t data_end;
    size_t d, b, w;     /* three independent cursors into the data buffer */
} Reader;

static int r_ok(const Reader *r, size_t off, size_t n) {
    return off <= r->len && n <= r->len - off;
}

static int read_auto(Reader *r, const uint8_t **out, size_t *out_len) {
    if (!r_ok(r, r->data_start + r->d, 4)) return -1;
    uint32_t n = rd_u32be(r->buf + r->data_start + r->d);
    r->d += 4;
    if (!r_ok(r, r->data_start + r->d, n)) return -1;
    *out = r->buf + r->data_start + r->d;
    *out_len = n;
    r->d += n;
    r->d = (r->d + 3) & ~(size_t)3;
    return 0;
}

static int read_aligned(Reader *r, size_t elem, size_t count,
                        const uint8_t **out, size_t *out_len) {
    size_t total = elem * count;
    if (r->b % 4 == 0) r->b = r->d;
    if (r->w % 4 == 0) r->w = r->d;
    if (total == 1) {
        if (!r_ok(r, r->data_start + r->b, 1)) return -1;
        *out = r->buf + r->data_start + r->b;
        r->b += 1;
    } else if (total == 2) {
        if (!r_ok(r, r->data_start + r->w, 2)) return -1;
        *out = r->buf + r->data_start + r->w;
        r->w += 2;
    } else {
        if (!r_ok(r, r->data_start + r->d, total)) return -1;
        *out = r->buf + r->data_start + r->d;
        r->d += total;
        r->d = (r->d + 3) & ~(size_t)3;
    }
    size_t trailing = r->b > r->w ? r->b : r->w;
    if (r->d < trailing) {
        r->d = trailing;
        r->d = (r->d + 3) & ~(size_t)3;
    }
    *out_len = total;
    return 0;
}

static int sixbit_decode(const uint8_t *p, size_t avail, char *out, size_t out_cap) {
    if (!avail) return -1;
    size_t n = p[0];
    size_t nbytes = (n * 6 + 7) / 8;
    if (nbytes > avail - 1 || n >= out_cap) return -1;
    const uint8_t *bits = p + 1;
    for (size_t i = 0; i < n; i++) {
        unsigned v = 0;
        size_t bit = i * 6;
        for (int j = 0; j < 6; j++, bit++)
            v = (v << 1) | ((bits[bit / 8] >> (7 - (bit % 8))) & 1u);
        out[i] = sixbit_chars[v];
    }
    out[n] = '\0';
    return (int)(nbytes + 1);
}

static int doc_push(KBinDoc *doc, int parent, const char *name,
                    const char *type, const char *value) {
    if (doc->count == doc->cap) {
        size_t cap = doc->cap ? doc->cap * 2 : 128;
        KBinNode *p = realloc(doc->nodes, cap * sizeof(*p));
        if (!p) return -1;
        doc->nodes = p;
        doc->cap = cap;
    }
    KBinNode *n = &doc->nodes[doc->count];
    n->name = strdup(name ? name : "");
    n->type = strdup(type ? type : "void");
    n->value = strdup(value ? value : "");
    n->parent = parent;
    if (!n->name || !n->type || !n->value) return -1;
    return (int)doc->count++;
}

static const char *type_name(uint8_t t) {
    switch (t) {
    case T_VOID: return "void";
    case T_S8: return "s8";
    case T_U8: return "u8";
    case T_S16: return "s16";
    case T_U16: return "u16";
    case T_S32: return "s32";
    case T_U32: return "u32";
    case T_S64: return "s64";
    case T_U64: return "u64";
    case T_BIN: return "bin";
    case T_STR: return "str";
    case T_IP4: return "ip4";
    case T_TIME: return "time";
    case T_FLOAT: return "float";
    case T_DOUBLE: return "double";
    case T_BOOL: return "bool";
    default: return "unknown";
    }
}

static size_t type_elem_size(uint8_t t) {
    switch (t) {
    case T_S8: case T_U8: case T_BOOL: return 1;
    case T_S16: case T_U16: return 2;
    case T_S32: case T_U32: case T_IP4: case T_TIME: case T_FLOAT: return 4;
    case T_S64: case T_U64: case T_DOUBLE: return 8;
    case T_BIN: case T_STR: return 1;
    default: return 0;
    }
}

static size_t type_count(uint8_t t) {
    switch (t) {
    case T_BIN: case T_STR: return (size_t)-1;
    default: return 1;
    }
}

static void scalar_to_string(uint8_t t, const uint8_t *p, size_t n, char *out, size_t cap) {
    long long v = 0;
    unsigned long long u = 0;
    switch (t) {
    case T_S8:  v = (signed char)p[0]; break;
    case T_U8:  u = p[0]; break;
    case T_BOOL: v = (signed char)p[0]; break;
    case T_S16: v = (int16_t)((p[0] << 8) | p[1]); break;
    case T_U16: u = (uint16_t)((p[0] << 8) | p[1]); break;
    case T_S32: v = (int32_t)rd_u32be(p); break;
    case T_U32: case T_TIME:
    case T_IP4: u = rd_u32be(p); break;
    case T_S64:
        for (size_t i = 0; i < 8; i++) u = (u << 8) | p[i];
        v = (int64_t)u;
        break;
    case T_U64:
        for (size_t i = 0; i < 8; i++) u = (u << 8) | p[i];
        break;
    default: break;
    }
    if (t == T_S8 || t == T_S16 || t == T_S32 || t == T_S64 || t == T_BOOL)
        snprintf(out, cap, "%lld", v);
    else if (t == T_IP4)
        snprintf(out, cap, "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
    else
        snprintf(out, cap, "%llu", u);
    (void)n;
}

int kbin_decode(const uint8_t *buf, size_t len, KBinDoc *doc) {
    if (!buf || !doc || len < 8) return -1;
    memset(doc, 0, sizeof(*doc));
    Reader r;
    memset(&r, 0, sizeof(r));
    r.buf = buf;
    r.len = len;
    if (buf[0] != KBIN_SIGNATURE) return -1;
    int compressed = buf[1];
    if (compressed != KBIN_COMPRESSED && compressed != KBIN_UNCOMPRESSED) return -1;
    if ((uint8_t)(buf[2] ^ 0xFF) != buf[3]) return -1;
    uint32_t nl = rd_u32be(buf + 4);
    r.node_end = 8 + nl;
    if (r.node_end > len || r.node_end + 4 > len) return -1;
    r.np = 8;
    r.data_start = r.node_end + 4;
    r.data_end = len;
    (void)r.data_end;

    int stack[512];
    int sp = 0;
    int last = -1;
    char name[256];

    while (r.np < r.node_end) {
        while (r.np < r.node_end && buf[r.np] == 0) r.np++;
        if (r.np >= r.node_end) break;
        uint8_t raw = buf[r.np++];
        uint8_t t = raw & ~T_ARRAY_FLAG;
        int is_array = (raw & T_ARRAY_FLAG) != 0;
#ifdef KBIN_DEBUG
        fprintf(stderr, "node off=%zu raw=%02x type=%d array=%d\n",
                r.np - 1, raw, t, is_array);
#endif

        if (t == T_SECTION_END) break;

        if (t == T_NODE_END) {
            if (sp > 0) sp--;
            continue;
        }

        name[0] = '\0';
        {
            if (compressed == KBIN_COMPRESSED) {
                int used = sixbit_decode(buf + r.np, r.node_end - r.np, name, sizeof(name));
                if (used < 0) return -1;
                r.np += (size_t)used;
            } else {
                if (r.np >= r.node_end) return -1;
                size_t n = (buf[r.np++] & ~T_ARRAY_FLAG) + 1u;
                if (n >= sizeof(name) || n > r.node_end - r.np) return -1;
                memcpy(name, buf + r.np, n);
                name[n] = '\0';
                r.np += n;
            }
        }

        if (t == T_ATTR) {
            const uint8_t *v;
            size_t vn;
            char tmp[4096];
            if (read_auto(&r, &v, &vn)) return -1;
            size_t copy = vn ? vn - 1 : 0;
            if (copy >= sizeof(tmp)) copy = sizeof(tmp) - 1;
            memcpy(tmp, v, copy);
            tmp[copy] = '\0';
            if (sp > 0 && doc_push(doc, stack[sp - 1], name, "attr", tmp) < 0) return -1;
            continue;
        }

        int idx = doc_push(doc, sp > 0 ? stack[sp - 1] : -1, name, type_name(t), NULL);
        if (idx < 0) return -1;
        last = idx;
        if (sp < (int)(sizeof(stack) / sizeof(stack[0]))) stack[sp++] = idx;

        if (t == T_VOID) continue;
        if (t == T_ATTR) continue;

        size_t elem = type_elem_size(t);
        size_t count = type_count(t);
        const uint8_t *v = NULL;
        size_t vn = 0;
        char text[8192];

#ifdef KBIN_DEBUG
        fprintf(stderr, "  name=%s elem=%zu count=%zu type=%d d=%zu b=%zu w=%zu\n",
                name, elem, count, t, r.d, r.b, r.w);
#endif
        if (count == (size_t)-1) {
            if (!r_ok(&r, r.data_start + r.d, 4)) return -1;
            uint32_t n = rd_u32be(r.buf + r.data_start + r.d);
            r.d += 4;
            count = n;
            is_array = 1;
        } else if (is_array) {
            if (!r_ok(&r, r.data_start + r.d, 4)) return -1;
            uint32_t n = rd_u32be(r.buf + r.data_start + r.d);
            r.d += 4;
            if (elem && count) count = n / (elem * count);
        }

        if (is_array) {
            if (!r_ok(&r, r.data_start + r.d, elem * count)) return -1;
            v = r.buf + r.data_start + r.d;
            vn = elem * count;
            r.d += vn;
            r.d = (r.d + 3) & ~(size_t)3;
        } else {
            if (read_aligned(&r, elem, count, &v, &vn)) return -1;
        }

        text[0] = '\0';
        if (t == T_STR) {
            size_t n = vn ? vn - 1 : 0;
            if (n >= sizeof(text)) n = sizeof(text) - 1;
            memcpy(text, v, n);
            text[n] = '\0';
        } else if (t == T_BIN) {
            size_t n = vn < (sizeof(text) / 2) ? vn : (sizeof(text) / 2);
            for (size_t i = 0; i < n; i++) snprintf(text + i * 2, 3, "%02x", v[i]);
        } else {
            scalar_to_string(t, v, vn, text, sizeof(text));
        }
        free(doc->nodes[idx].value);
        doc->nodes[idx].value = strdup(text);
        if (!doc->nodes[idx].value) return -1;
        (void)last;
    }
    return 0;
}

void kbin_doc_free(KBinDoc *doc) {
    if (!doc) return;
    for (size_t i = 0; i < doc->count; i++) {
        free(doc->nodes[i].name);
        free(doc->nodes[i].type);
        free(doc->nodes[i].value);
    }
    free(doc->nodes);
    memset(doc, 0, sizeof(*doc));
}

int kbin_find_child(const KBinDoc *doc, int parent, const char *name) {
    if (!doc) return -1;
    for (size_t i = 0; i < doc->count; i++)
        if (doc->nodes[i].parent == parent && strcmp(doc->nodes[i].name, name) == 0)
            return (int)i;
    return -1;
}

int kbin_find_path(const KBinDoc *doc, const char *path) {
    if (!doc || !path) return -1;
    int idx = -1;
    char copy[512];
    if (strlen(path) >= sizeof(copy)) return -1;
    strcpy(copy, path);
    char *save = NULL;
    for (char *part = strtok_r(copy, "/", &save); part;
         part = strtok_r(NULL, "/", &save)) {
        idx = kbin_find_child(doc, idx, part);
        if (idx < 0) return -1;
    }
    return idx;
}

const char *kbin_value(const KBinDoc *doc, int idx) {
    if (!doc || idx < 0 || (size_t)idx >= doc->count) return NULL;
    return doc->nodes[idx].value;
}

/* ------------------------------------------------------------------ */
/* Encoder                                                             */
/* ------------------------------------------------------------------ */

typedef struct {
    Blob nodes;
    Blob data;
    size_t db, dw;
} Writer;

static void wr_init(Writer *w) { memset(w, 0, sizeof(*w)); w->db = w->dw = 0; }
static void wr_free(Writer *w) { free(w->nodes.data); free(w->data.data); }

static int wr_align_data(Writer *w) {
    while (w->data.len % 4)
        if (blob_byte(&w->data, 0)) return -1;
    w->db = w->data.len;
    return 0;
}

static int wr_string(Writer *w, const char *s) {
    if (!s) s = "";
    size_t n = strlen(s) + 1;
    if (blob_u32be(&w->data, (uint32_t)n) || blob_put(&w->data, s, n)) return -1;
    return wr_align_data(w);
}

static int wr_scalar(Writer *w, const uint8_t *p, size_t n) {
    if (w->db % 4 == 0) w->db = w->data.len;
    if (w->dw % 4 == 0) w->dw = w->data.len;
    if (n == 1) {
        if (w->db % 4 == 0 && blob_u32be(&w->data, 0)) return -1;
        if (blob_reserve(&w->data, 1)) return -1;
        w->data.data[w->db] = p[0];
        w->db++;
    } else if (n == 2) {
        if (w->dw % 4 == 0 && blob_u32be(&w->data, 0)) return -1;
        if (blob_reserve(&w->data, 2)) return -1;
        memcpy(w->data.data + w->dw, p, 2);
        w->dw += 2;
    } else {
        if (blob_put(&w->data, p, n)) return -1;
        return wr_align_data(w);
    }
    return 0;
}

static int sixbit_encode(const char *s, Blob *out) {
    size_t n = strlen(s);
    if (n > 255) return -1;
    size_t nbits = n * 6;
    unsigned pad = (unsigned)((8 - (nbits % 8)) % 8);
    size_t nbytes = (nbits + pad) / 8;
    if (blob_byte(out, (uint8_t)n)) return -1;
    if (blob_reserve(out, nbytes)) return -1;
    memset(out->data + out->len, 0, nbytes);
    out->len += nbytes;
    /* Write each six-bit character MSB-first into the packed bit stream. */
    for (size_t i = 0; i < n; i++) {
        const char *p = strchr(sixbit_chars, s[i]);
        if (!p || !s[i]) return -1;
        unsigned v = (unsigned)(p - sixbit_chars);
        for (int b = 5; b >= 0; b--) {
            size_t bit = i * 6 + (size_t)(5 - b);
            if ((v >> b) & 1)
                out->data[out->len - nbytes + bit / 8] |= (uint8_t)(1u << (7 - (bit % 8)));
        }
    }
    return 0;
}

static int wr_node(Writer *w, const char *name, uint8_t type) {
    if (blob_byte(&w->nodes, type)) return -1;
    return sixbit_encode(name, &w->nodes);
}

static int wr_end(Writer *w) { return blob_byte(&w->nodes, T_NODE_END | T_ARRAY_FLAG); }

static int wr_finish(Writer *w, uint8_t **out, size_t *out_len) {
    if (blob_byte(&w->nodes, T_SECTION_END | T_ARRAY_FLAG)) return -1;
    while (w->nodes.len % 4)
        if (blob_byte(&w->nodes, 0)) return -1;
    size_t total = 8 + w->nodes.len + 4 + w->data.len;
    uint8_t *r = malloc(total);
    if (!r) return -1;
    size_t p = 0;
    r[p++] = KBIN_SIGNATURE;
    r[p++] = KBIN_COMPRESSED;
    r[p++] = KBIN_ENCODING_CP932;
    r[p++] = (uint8_t)~KBIN_ENCODING_CP932;
    uint32_t nl = (uint32_t)w->nodes.len;
    r[p++] = (uint8_t)(nl >> 24); r[p++] = (uint8_t)(nl >> 16);
    r[p++] = (uint8_t)(nl >> 8);  r[p++] = (uint8_t)nl;
    memcpy(r + p, w->nodes.data, w->nodes.len); p += w->nodes.len;
    uint32_t dl = (uint32_t)w->data.len;
    r[p++] = (uint8_t)(dl >> 24); r[p++] = (uint8_t)(dl >> 16);
    r[p++] = (uint8_t)(dl >> 8);  r[p++] = (uint8_t)dl;
    memcpy(r + p, w->data.data, w->data.len);
    *out = r;
    *out_len = total;
    return 0;
}

/* Konami's writer appends a nodeEnd after *every* node, including leaves. */
static int wr_scalar_node(Writer *w, const char *name, uint8_t type) {
    if (wr_node(w, name, type)) return -1;
    return wr_end(w);
}

static int wr_str_node(Writer *w, const char *name, const char *value) {
    if (wr_string(w, value)) return -1;
    return wr_scalar_node(w, name, T_STR);
}

static int wr_u8_node(Writer *w, const char *name, uint8_t value) {
    if (wr_scalar(w, &value, 1)) return -1;
    return wr_scalar_node(w, name, T_U8);
}

static int wr_s32_node(Writer *w, const char *name, int32_t value) {
    uint8_t t[4] = {(uint8_t)(value >> 24), (uint8_t)(value >> 16),
                    (uint8_t)(value >> 8), (uint8_t)value};
    if (wr_scalar(w, t, 4)) return -1;
    return wr_scalar_node(w, name, T_S32);
}

static int wr_bool_node(Writer *w, const char *name, uint8_t value) {
    if (wr_scalar(w, &value, 1)) return -1;
    return wr_scalar_node(w, name, T_BOOL);
}

int kbin_encode_resource_request(const char *flavour,
                                 const char *game_id,
                                 const char *soft_version,
                                 int full_bool,
                                 uint8_t **out,
                                 size_t *out_len) {
    if (!out || !out_len) return -1;
    *out = NULL;
    *out_len = 0;
    Writer w;
    wr_init(&w);
    int rc = -1;

    if (!flavour || strcmp(flavour, "p2d") == 0) {
        if (wr_node(&w, "p2d", T_VOID)) goto done;
        if (wr_str_node(&w, "method", "getResourceInfo")) goto done;
        if (wr_node(&w, "params", T_VOID)) goto done;
        if (wr_bool_node(&w, "full", full_bool ? 1 : 0)) goto done;
        if (wr_end(&w)) goto done;   /* params */
        if (wr_end(&w)) goto done;   /* p2d */
    } else {
        if (wr_node(&w, "eacnet", T_VOID)) goto done;
        if (wr_node(&w, "request", T_VOID)) goto done;
        if (wr_str_node(&w, "method", "getResourceInfo")) goto done;
        if (wr_node(&w, "data", T_VOID)) goto done;
        if (wr_u8_node(&w, "dummy", 0)) goto done;
        if (wr_end(&w)) goto done;   /* data */
        if (wr_end(&w)) goto done;   /* request */
        if (wr_node(&w, "info", T_VOID)) goto done;
        if (wr_str_node(&w, "game_id", game_id ? game_id : "")) goto done;
        if (wr_str_node(&w, "soft_version", soft_version ? soft_version : "")) goto done;
        if (wr_str_node(&w, "token", "")) goto done;
        if (wr_s32_node(&w, "retry_count", 0)) goto done;
        if (wr_end(&w)) goto done;   /* info */
        if (wr_end(&w)) goto done;   /* eacnet */
    }
    rc = wr_finish(&w, out, out_len);

done:
    wr_free(&w);
    return rc;
}

int kbin_encode_p2d_request(const char *method, int with_dummy,
                            uint8_t **out, size_t *out_len) {
    if (!out || !out_len || !method) return -1;
    *out = NULL;
    *out_len = 0;
    Writer w;
    wr_init(&w);
    int rc = -1;
    if (wr_node(&w, "p2d", T_VOID)) goto done;
    if (wr_str_node(&w, "method", method)) goto done;
    if (with_dummy) {
        if (wr_node(&w, "params", T_VOID)) goto done;
        if (wr_u8_node(&w, "dummy", 0)) goto done;
        if (wr_end(&w)) goto done;
    }
    if (wr_end(&w)) goto done;
    rc = wr_finish(&w, out, out_len);
done:
    wr_free(&w);
    return rc;
}
