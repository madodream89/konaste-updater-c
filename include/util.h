#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>
#include <stdint.h>

char *b64_encode(const uint8_t *data, size_t len, int url_safe, int padding);
char *sha256_hex(const uint8_t *data, size_t len);
int sha256_file(const char *path, char *hex65);
void path_sanitize(char *dst, size_t cap, const char *src);
int make_parent_dirs(const char *path);
int parse_hex_hash(const char *hex, uint8_t out[32]);
void trim(char *s);

#endif
