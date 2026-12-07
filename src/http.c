#include "http.h"
#include "i18n.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

typedef struct {
    CURL *curl;
    struct curl_slist *headers;
    void (*reset)(void *);
    void *reset_data;
    char errbuf[CURL_ERROR_SIZE];
} Request;

void http_init(void) { curl_global_init(CURL_GLOBAL_DEFAULT); }
void http_cleanup(void) { curl_global_cleanup(); }

void membuf_free(MemBuf *b) {
    if (!b) return;
    free(b->data);
    b->data = NULL;
    b->len = 0;
}

static void reset_mem(void *p) {
    MemBuf *b = p;
    if (!b) return;
    b->len = 0;
    if (b->data) b->data[0] = 0;
}

static size_t write_mem(void *ptr, size_t size, size_t nmemb, void *userdata) {
    size_t n = size * nmemb;
    MemBuf *b = userdata;
    uint8_t *p = realloc(b->data, b->len + n + 1);
    if (!p) return 0;
    b->data = p;
    memcpy(b->data + b->len, ptr, n);
    b->len += n;
    b->data[b->len] = 0;
    return n;
}

static int file_readable(const char *path) {
    if (!path || !*path) return 0;
#ifdef _WIN32
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
#else
    return access(path, R_OK) == 0;
#endif
}

static const char *find_ca_bundle(char *buf, size_t buf_len) {
    const char *env = getenv("KONASTE_CA_BUNDLE");
    if (file_readable(env)) return env;

#ifdef _WIN32
    {
        char exe[MAX_PATH];
        DWORD n = GetModuleFileNameA(NULL, exe, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            char *slash = strrchr(exe, '\\');
            char *fslash = strrchr(exe, '/');
            if (!slash || (fslash && fslash > slash)) slash = fslash;
            if (slash) {
                *(slash + 1) = '\0';
                snprintf(buf, buf_len, "%sca-bundle.crt", exe);
                if (file_readable(buf)) return buf;
            }
        }
    }
    {
        static const char *candidates[] = {
            "C:\\Windows\\System32\\curl-ca-bundle.crt",
            NULL
        };
        for (int i = 0; candidates[i]; i++) {
            if (file_readable(candidates[i])) return candidates[i];
        }
    }
#else
    {
        static const char *candidates[] = {
            "/etc/ssl/certs/ca-certificates.crt",          /* Debian/Ubuntu */
            "/etc/pki/tls/certs/ca-bundle.crt",            /* RHEL/Fedora/OpenMandriva */
            "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem",
            "/etc/ssl/ca-bundle.pem",
            "/etc/ssl/cert.pem",
            NULL
        };
        for (int i = 0; candidates[i]; i++) {
            if (file_readable(candidates[i])) return candidates[i];
        }
    }
#endif
    (void)buf;
    (void)buf_len;
    return NULL;
}

static Request *request_new(const HttpConfig *cfg, char *err, size_t err_len) {
    Request *r = calloc(1, sizeof(*r));
    if (!r) {
        snprintf(err, err_len, "%s", tr("http_oom"));
        return NULL;
    }
    r->curl = curl_easy_init();
    if (!r->curl) {
        snprintf(err, err_len, "%s", tr("http_curl_init"));
        free(r);
        return NULL;
    }
    r->headers = curl_slist_append(NULL, "Accept: */*");
    curl_easy_setopt(r->curl, CURLOPT_HTTPHEADER, r->headers);
    curl_easy_setopt(r->curl, CURLOPT_USERAGENT,
                     cfg && cfg->user_agent ? cfg->user_agent : "e-AMUSEMENT CLOUD AGENT");
    /* Portable bundles can ship their own CA store. Also support common system paths. */
    {
        char ca_buf[4096];
        const char *ca_bundle = find_ca_bundle(ca_buf, sizeof(ca_buf));
        if (ca_bundle && *ca_bundle)
            curl_easy_setopt(r->curl, CURLOPT_CAINFO, ca_bundle);
    }
    curl_easy_setopt(r->curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(r->curl, CURLOPT_MAXREDIRS, 10L);
    curl_easy_setopt(r->curl, CURLOPT_TIMEOUT,
                     cfg && cfg->timeout > 0 ? cfg->timeout : 30L);
    curl_easy_setopt(r->curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(r->curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(r->curl, CURLOPT_SSL_VERIFYHOST, 2L);
    r->errbuf[0] = '\0';
    curl_easy_setopt(r->curl, CURLOPT_ERRORBUFFER, r->errbuf);
    if (cfg && cfg->proxy && *cfg->proxy)
        curl_easy_setopt(r->curl, CURLOPT_PROXY, cfg->proxy);
    if (cfg && cfg->cookie_file && *cfg->cookie_file)
        curl_easy_setopt(r->curl, CURLOPT_COOKIEFILE, cfg->cookie_file);
    if (cfg && cfg->verbose) curl_easy_setopt(r->curl, CURLOPT_VERBOSE, 1L);
    return r;
}

static void request_free(Request *r) {
    if (!r) return;
    if (r->curl) curl_easy_cleanup(r->curl);
    if (r->headers) curl_slist_free_all(r->headers);
    free(r);
}

static int perform_with_retry(Request *r, const HttpConfig *cfg,
                              char *err, size_t err_len) {
    int attempts = cfg && cfg->retries > 0 ? cfg->retries : 3;
    CURLcode rc = CURLE_OK;
    for (int i = 0; i < attempts; i++) {
        if (r->reset) r->reset(r->reset_data);
        r->errbuf[0] = '\0';
        rc = curl_easy_perform(r->curl);
        if (rc == CURLE_OK) {
            long code = 0;
            curl_easy_getinfo(r->curl, CURLINFO_RESPONSE_CODE, &code);
            if (code >= 200 && code < 300) return 0;
            snprintf(r->errbuf, sizeof(r->errbuf), "HTTP %ld", code);
        }
    }
    snprintf(err, err_len, "%s", r->errbuf[0] ? r->errbuf : curl_easy_strerror(rc));
    return -1;
}

int http_post(const HttpConfig *cfg, const char *url, const char *body,
              MemBuf *out, char *err, size_t err_len) {
    Request *r = request_new(cfg, err, err_len);
    if (!r) return -1;
    memset(out, 0, sizeof(*out));
    curl_easy_setopt(r->curl, CURLOPT_URL, url);
    curl_easy_setopt(r->curl, CURLOPT_POST, 1L);
    curl_easy_setopt(r->curl, CURLOPT_POSTFIELDS, body);
    curl_easy_setopt(r->curl, CURLOPT_WRITEFUNCTION, write_mem);
    curl_easy_setopt(r->curl, CURLOPT_WRITEDATA, out);
    r->reset = reset_mem;
    r->reset_data = out;
    int rc = perform_with_retry(r, cfg, err, err_len);
    request_free(r);
    return rc;
}

int http_get_mem(const HttpConfig *cfg, const char *url, MemBuf *out,
                 char *err, size_t err_len) {
    Request *r = request_new(cfg, err, err_len);
    if (!r) return -1;
    memset(out, 0, sizeof(*out));
    curl_easy_setopt(r->curl, CURLOPT_URL, url);
    curl_easy_setopt(r->curl, CURLOPT_WRITEFUNCTION, write_mem);
    curl_easy_setopt(r->curl, CURLOPT_WRITEDATA, out);
    r->reset = reset_mem;
    r->reset_data = out;
    int rc = perform_with_retry(r, cfg, err, err_len);
    request_free(r);
    return rc;
}

struct FileCtx {
    FILE *f;
    progress_fn cb;
    void *user;
    char *err;
    size_t err_len;
};

static size_t write_file(void *ptr, size_t size, size_t nmemb, void *ud) {
    struct FileCtx *ctx = ud;
    size_t n = size * nmemb;
    size_t wrote = fwrite(ptr, 1, n, ctx->f);
    if (wrote != n) {
        snprintf(ctx->err, ctx->err_len, "%s", tr("http_disk_write"));
        return 0;
    }
    return n;
}

static void reset_file(void *p) {
    FILE *f = p;
    if (!f) return;
    rewind(f);
#ifdef _WIN32
    _chsize(_fileno(f), 0);
#else
    if (fileno(f) >= 0) ftruncate(fileno(f), 0);
#endif
}

static int xfer_info(void *user, curl_off_t dltotal, curl_off_t dlnow,
                     curl_off_t ultotal, curl_off_t ulnow) {
    struct FileCtx *ctx = user;
    (void)dltotal;
    (void)ultotal;
    (void)ulnow;
    if (ctx->cb) ctx->cb(ctx->user, dlnow, dltotal);
    return 0;
}

int http_get_file(const HttpConfig *cfg, const char *url, const char *path,
                  progress_fn progress, void *user, char *err, size_t err_len) {
    char part[4096];
    if (snprintf(part, sizeof(part), "%s.part", path) >= (int)sizeof(part)) {
        snprintf(err, err_len, "%s", tr("http_path_too_long"));
        return -1;
    }
    FILE *f = fopen(part, "wb");
    if (!f) {
        snprintf(err, err_len, tr("http_cannot_create"), part);
        return -1;
    }
    Request *r = request_new(cfg, err, err_len);
    if (!r) {
        fclose(f);
        remove(part);
        return -1;
    }
    struct FileCtx ctx = {f, progress, user, err, err_len};
    curl_easy_setopt(r->curl, CURLOPT_URL, url);
    curl_easy_setopt(r->curl, CURLOPT_WRITEFUNCTION, write_file);
    curl_easy_setopt(r->curl, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(r->curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(r->curl, CURLOPT_XFERINFOFUNCTION, xfer_info);
    curl_easy_setopt(r->curl, CURLOPT_XFERINFODATA, &ctx);
    curl_easy_setopt(r->curl, CURLOPT_FAILONERROR, 1L);
    r->reset = reset_file;
    r->reset_data = f;
    int rc = perform_with_retry(r, cfg, err, err_len);
    request_free(r);
    if (fclose(f) != 0) rc = -1;
    if (rc == 0) {
#ifdef _WIN32
        remove(path);
#endif
        if (rename(part, path) != 0) {
            snprintf(err, err_len, tr("http_cannot_rename"), part, path);
            remove(part);
            return -1;
        }
    } else {
        remove(part);
    }
    return rc;
}
