#ifndef MANIFEST_H
#define MANIFEST_H

#include <stddef.h>

typedef struct {
    char *path;
    char *url;
    char *sum;      /* expected SHA-256, may be empty */
    long long size; /* expected size, -1 when unknown */
    long long version;
} Asset;

typedef struct {
    Asset *items;
    size_t count;
    size_t cap;
} Manifest;

void manifest_init(Manifest *m);
void manifest_free(Manifest *m);
int manifest_add(Manifest *m, const char *path, const char *url,
                 const char *sum, long long size, long long version);

/* Load either a kbinxml binary or a plain XML resource list. */
int manifest_load(const char *path, Manifest *m, char *err, size_t err_len);

#endif
