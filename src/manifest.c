#include "manifest.h"
#include "i18n.h"
#include "kbin.h"
#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void manifest_init(Manifest *m) { memset(m, 0, sizeof(*m)); }

void manifest_free(Manifest *m) {
    if (!m) return;
    for (size_t i = 0; i < m->count; i++) {
        free(m->items[i].path);
        free(m->items[i].url);
        free(m->items[i].sum);
    }
    free(m->items);
    memset(m, 0, sizeof(*m));
}

int manifest_add(Manifest *m, const char *path, const char *url,
                 const char *sum, long long size, long long version) {
    if (!m || !path || !*path || !url || !*url) return -1;
    if (m->count == m->cap) {
        size_t cap = m->cap ? m->cap * 2 : 256;
        Asset *p = realloc(m->items, cap * sizeof(*p));
        if (!p) return -1;
        m->items = p;
        m->cap = cap;
    }
    Asset *a = &m->items[m->count];
    a->path = strdup(path);
    a->url = strdup(url);
    a->sum = strdup(sum ? sum : "");
    a->size = size;
    a->version = version;
    if (!a->path || !a->url || !a->sum) return -1;
    m->count++;
    return 0;
}

/* Pull text out of "<tag ...>value</tag>" found at or after *cursor. */
static char *xml_tag_text(const char *buf, size_t len, const char *tag,
                          size_t *cursor) {
    char open[128];
    snprintf(open, sizeof(open), "<%s", tag);
    const char *p = buf + (*cursor < len ? *cursor : 0);
    while (p < buf + len) {
        p = strstr(p, open);
        if (!p) return NULL;
        /* Make sure this is the exact tag, not e.g. "sum2". */
        const char *q = p + strlen(open);
        if (*q != '>' && *q != ' ' && *q != '\t' && *q != '\r' && *q != '\n') {
            p++;
            continue;
        }
        q = strchr(q, '>');
        if (!q || q >= buf + len) return NULL;
        const char *endtag = NULL;
        char close[128];
        snprintf(close, sizeof(close), "</%s>", tag);
        endtag = strstr(q + 1, close);
        if (!endtag || endtag >= buf + len) return NULL;
        size_t n = (size_t)(endtag - (q + 1));
        char *out = malloc(n + 1);
        if (!out) return NULL;
        memcpy(out, q + 1, n);
        out[n] = '\0';
        trim(out);
        *cursor = (size_t)(endtag + strlen(close) - buf);
        return out;
    }
    return NULL;
}

static int parse_plain_xml(const char *buf, size_t len, Manifest *m) {
    size_t cur = 0;
    while (cur < len) {
        size_t start = cur;
        char *path = xml_tag_text(buf, len, "path", &start);
        if (!path) break;
        size_t c = cur;
        char *url = xml_tag_text(buf, len, "url", &c);
        char *sum = xml_tag_text(buf, len, "sum", &c);
        char *ver = xml_tag_text(buf, len, "version", &c);
        char *sz = xml_tag_text(buf, len, "size", &c);
        long long size = sz ? strtoll(sz, NULL, 10) : -1;
        long long version = ver ? strtoll(ver, NULL, 10) : 0;
        if (url && *url)
            manifest_add(m, path, url, sum ? sum : "", size, version);
        free(path); free(url); free(sum); free(ver); free(sz);
        cur = c > cur ? c : cur + 1;
    }
    return m->count > 0 ? 0 : -1;
}

/* Fallback used when the kbin decoder cannot handle a manifest variant:
 * scan for CloudFront URLs and take the closest preceding SHA-256. */
static int scan_binary_urls(const uint8_t *buf, size_t len, Manifest *m) {
    for (size_t i = 0; i + 8 < len; i++) {
        if (memcmp(buf + i, "https://", 8) != 0) continue;
        size_t j = i;
        while (j < len && buf[j] > 0x20 && buf[j] != 0x7F) j++;
        if (j == i) continue;
        char *url = malloc(j - i + 1);
        if (!url) return -1;
        memcpy(url, buf + i, j - i);
        url[j - i] = '\0';
        const char *slash = strstr(url + 8, "/Updater/");
        if (!slash) slash = strrchr(url, '/');
        char *rel = slash ? strdup(slash + 1) : NULL;
        char hash[65] = "";
        size_t back = i > 200 ? i - 200 : 0;
        for (size_t k = back; k + 64 <= i; k++) {
            int ok = 1;
            for (size_t x = 0; x < 64; x++)
                if (!isxdigit(buf[k + x])) { ok = 0; break; }
            if (ok) {
                memcpy(hash, buf + k, 64);
                hash[64] = '\0';
                break;
            }
        }
        if (rel && *rel)
            manifest_add(m, rel, url, hash, -1, 0);
        free(rel);
        free(url);
        i = j;
    }
    return m->count > 0 ? 0 : -1;
}

int manifest_load(const char *path, Manifest *m, char *err, size_t err_len) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(err, err_len, tr("manifest_cannot_open"), path);
        return -1;
    }
    if (fseek(f, 0, SEEK_END)) { fclose(f); return -1; }
    long n = ftell(f);
    if (n <= 0 || fseek(f, 0, SEEK_SET)) { fclose(f); return -1; }
    uint8_t *buf = malloc((size_t)n);
    if (!buf) { fclose(f); return -1; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        fclose(f); free(buf); return -1;
    }
    fclose(f);

    manifest_init(m);
    int rc = -1;
    if (buf[0] == 0xA0 && (buf[1] == 0x42 || buf[1] == 0x45)) {
        KBinDoc doc;
        if (kbin_decode(buf, (size_t)n, &doc) == 0) {
            for (size_t i = 0; i < doc.count; i++) {
                if (strcmp(doc.nodes[i].name, "file") != 0) continue;
                int pi = kbin_find_child(&doc, (int)i, "path");
                int ui = kbin_find_child(&doc, (int)i, "url");
                int si = kbin_find_child(&doc, (int)i, "sum");
                int vi = kbin_find_child(&doc, (int)i, "version");
                int zi = kbin_find_child(&doc, (int)i, "size");
                const char *p = kbin_value(&doc, pi);
                const char *u = kbin_value(&doc, ui);
                if (!p || !u || !*p || !*u) continue;
                manifest_add(m, p, u,
                             kbin_value(&doc, si) ? kbin_value(&doc, si) : "",
                             zi ? strtoll(kbin_value(&doc, zi), NULL, 10) : -1,
                             vi ? strtoll(kbin_value(&doc, vi), NULL, 10) : 0);
            }
            rc = m->count ? 0 : -1;
            kbin_doc_free(&doc);
        }
        if (rc != 0) rc = scan_binary_urls(buf, (size_t)n, m);
    } else {
        rc = parse_plain_xml((const char *)buf, (size_t)n, m);
    }
    if (rc != 0) snprintf(err, err_len, tr("manifest_no_entries"), path);
    free(buf);
    return rc;
}
