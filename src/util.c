#include "util.h"

#include <ctype.h>
#include <openssl/sha.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#define MKDIR(d) _mkdir(d)
#else
#define MKDIR(d) mkdir(d, 0777)
#endif

char *b64_encode(const uint8_t *data, size_t len, int url_safe, int padding) {
    static const char *std_t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static const char *url_t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    const char *table = url_safe ? url_t : std_t;
    size_t out_len = ((len + 2) / 3) * 4 + 1;
    char *out = malloc(out_len);
    if (!out) return NULL;
    size_t o = 0;
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = (uint32_t)data[i] << 16;
        if (i + 1 < len) v |= (uint32_t)data[i + 1] << 8;
        if (i + 2 < len) v |= data[i + 2];
        out[o++] = table[(v >> 18) & 63];
        out[o++] = table[(v >> 12) & 63];
        out[o++] = (i + 1 < len) ? table[(v >> 6) & 63] : (padding ? '=' : 0);
        out[o++] = (i + 2 < len) ? table[v & 63] : (padding ? '=' : 0);
    }
    if (!padding)
        while (o > 0 && out[o - 1] == 0) o--;
    out[o] = '\0';
    return out;
}

char *sha256_hex(const uint8_t *data, size_t len) {
    unsigned char digest[SHA256_DIGEST_LENGTH];
    SHA256(data, len, digest);
    char *out = malloc(SHA256_DIGEST_LENGTH * 2 + 1);
    if (!out) return NULL;
    for (int i = 0; i < SHA256_DIGEST_LENGTH; i++)
        sprintf(out + i * 2, "%02x", digest[i]);
    return out;
}

int sha256_file(const char *path, char *hex65) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    SHA256_CTX ctx;
    SHA256_Init(&ctx);
    unsigned char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
        SHA256_Update(&ctx, buf, n);
    if (ferror(f)) {
        fclose(f);
        return -1;
    }
    fclose(f);
    unsigned char digest[SHA256_DIGEST_LENGTH];
    SHA256_Final(digest, &ctx);
    for (int i = 0; i < SHA256_DIGEST_LENGTH; i++)
        sprintf(hex65 + i * 2, "%02x", digest[i]);
    hex65[64] = '\0';
    return 0;
}

void trim(char *s) {
    if (!s) return;
    while (*s && isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) e--;
    *e = '\0';
}

int parse_hex_hash(const char *hex, uint8_t out[32]) {
    if (!hex || strlen(hex) != 64) return -1;
    for (int i = 0; i < 32; i++) {
        unsigned v;
        if (sscanf(hex + i * 2, "%2x", &v) != 1) return -1;
        out[i] = (uint8_t)v;
    }
    return 0;
}

/* Convert Windows-style relative paths to safe platform paths. */
void path_sanitize(char *dst, size_t cap, const char *src) {
    size_t o = 0;
    if (!src || !dst || cap == 0) return;
    while (*src && o + 1 < cap) {
        char c = *src++;
        if (c == '\\') c = '/';
        if (c == '/' && (o == 0 || dst[o - 1] == '/')) continue;
        dst[o++] = c;
    }
    dst[o] = '\0';
    /* Reject absolute paths and parent traversal. */
    char *p = dst;
    while (*p == '/') p++;
    if (p != dst) memmove(dst, p, strlen(p) + 1);
    p = dst;
    while ((p = strstr(p, "../")) != NULL) {
        memmove(p, p + 3, strlen(p + 3) + 1);
    }
    if (strcmp(dst, "..") == 0) dst[0] = '\0';
#ifdef _WIN32
    for (char *q = dst; *q; q++)
        if (strchr("<>:\"|?*", *q)) *q = '_';
#endif
}

int make_parent_dirs(const char *path) {
    char tmp[4096];
    if (strlen(path) >= sizeof(tmp)) return -1;
    strcpy(tmp, path);
    char *slash = strrchr(tmp, '/');
#ifdef _WIN32
    char *bslash = strrchr(tmp, '\\');
    if (bslash && (!slash || bslash > slash)) slash = bslash;
#endif
    if (!slash) return 0;
    *slash = '\0';
    if (tmp[0] == '\0') return 0;
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
#ifdef _WIN32
            /* Do not try to create the drive root itself ("C:"); start with
             * the first real component after the drive prefix. */
            if (p == tmp + 2 && tmp[1] == ':') continue;
#endif
            char save = *p;
            *p = '\0';
            if (MKDIR(tmp) != 0) {
                struct stat st;
                if (stat(tmp, &st) != 0 || !S_ISDIR(st.st_mode)) {
                    *p = save;
                    return -1;
                }
            }
            *p = save;
        }
    }
    if (MKDIR(tmp) != 0) {
        struct stat st;
        if (stat(tmp, &st) != 0 || !S_ISDIR(st.st_mode)) return -1;
    }
    return 0;
}
