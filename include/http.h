#ifndef HTTP_H
#define HTTP_H

#include <stddef.h>
#include <stdint.h>
#include <curl/curl.h>

typedef struct {
    uint8_t *data;
    size_t len;
} MemBuf;

typedef struct {
    const char *user_agent;
    const char *cookie_file;
    const char *proxy;
    int verbose;
    int timeout;
    int retries;
} HttpConfig;

void http_init(void);
void http_cleanup(void);

/* POST x-www-form-urlencoded body. Returns 0 on success (HTTP 2xx). */
int http_post(const HttpConfig *cfg, const char *url, const char *body,
              MemBuf *out, char *err, size_t err_len);

/* GET into memory. */
int http_get_mem(const HttpConfig *cfg, const char *url, MemBuf *out,
                 char *err, size_t err_len);

/* GET to a file; writes to `path + ".part"` and renames on success.
 * optional progress callback receives bytes downloaded so far. */
typedef void (*progress_fn)(void *user, curl_off_t now, curl_off_t total);
int http_get_file(const HttpConfig *cfg, const char *url, const char *path,
                  progress_fn progress, void *user, char *err, size_t err_len);

void membuf_free(MemBuf *b);

#endif
