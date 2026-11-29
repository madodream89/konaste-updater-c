#ifndef LZ77_H
#define LZ77_H

#include <stddef.h>
#include <stdint.h>

/* Konami's big-endian LZ77 variant used by Eacnet. The final three zero
 * bytes are included in the returned buffer. */
uint8_t *lz77_compress(const uint8_t *input, size_t len, size_t *out_len);
uint8_t *lz77_decompress(const uint8_t *input, size_t len, size_t *out_len);

#endif
