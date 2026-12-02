#include "lz77.h"

#include <stdlib.h>
#include <string.h>

#define WINDOW_SIZE 0x1000
#define WINDOW_MASK (WINDOW_SIZE - 1)
#define THRESHOLD 3
#define MAX_LEN (0xF + THRESHOLD)

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
} Bytes;

static int put(Bytes *b, uint8_t v) {
    if (b->len == b->cap) {
        size_t cap = b->cap ? b->cap * 2 : 4096;
        uint8_t *p = realloc(b->data, cap);
        if (!p) return -1;
        b->data = p;
        b->cap = cap;
    }
    b->data[b->len++] = v;
    return 0;
}

static int putn(Bytes *b, const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (put(b, p[i])) return -1;
    return 0;
}

uint8_t *lz77_decompress(const uint8_t *input, size_t len, size_t *out_len) {
    if (!input || !out_len) return NULL;
    *out_len = 0;
    Bytes out = {0};
    size_t pos = 0;
    for (;;) {
        if (pos >= len) break;
        uint8_t flag = input[pos++];
        for (int bit = 0; bit < 8; bit++) {
            if ((flag >> bit) & 1) {
                if (pos >= len) goto fail;
                if (put(&out, input[pos++])) goto fail;
            } else {
                if (pos + 2 > len) goto fail;
                unsigned w = ((unsigned)input[pos] << 8) | input[pos + 1];
                pos += 2;
                size_t distance = w >> 4;
                size_t length = (w & 0x0F) + THRESHOLD;
                if (distance == 0) goto done;
                if (distance > out.len) {
                    size_t diff = distance - out.len;
                    if (diff > length) diff = length;
                    for (size_t i = 0; i < diff; i++)
                        if (put(&out, 0)) goto fail;
                    length -= diff;
                }
                if (distance == 0) goto fail;
                for (size_t i = 0; i < length; i++) {
                    uint8_t v = out.data[out.len - distance];
                    if (put(&out, v)) goto fail;
                }
            }
        }
    }
done:
    *out_len = out.len;
    return out.data;
fail:
    free(out.data);
    return NULL;
}

/* Find the longest match within the preceding 4096 bytes. */
static int match_window(const uint8_t *data, size_t size, size_t offset,
                        size_t *distance, size_t *length) {
    size_t window_start = offset > WINDOW_MASK ? offset - WINDOW_MASK : 0;
    for (size_t n = MAX_LEN; n >= THRESHOLD; n--) {
        size_t end = offset + n;
        if (end > size) end = size;
        if (end - offset < THRESHOLD) return 0;
        size_t span = end - offset;
        if (span < 1 || offset < window_start) return 0;
        size_t limit = end - n;
        for (size_t idx = window_start; idx + span <= limit; idx++) {
            if (memcmp(data + idx, data + offset, span) == 0) {
                *distance = offset - idx;
                *length = span;
                return 1;
            }
        }
    }
    return 0;
}

uint8_t *lz77_compress(const uint8_t *input, size_t len, size_t *out_len) {
    if (!input || !out_len) return NULL;
    *out_len = 0;
    uint8_t *work = malloc(WINDOW_SIZE + len);
    if (!work) return NULL;
    memset(work, 0, WINDOW_SIZE);
    memcpy(work + WINDOW_SIZE, input, len);
    size_t size = WINDOW_SIZE + len;
    size_t pos = WINDOW_SIZE;
    Bytes out = {0};

    while (pos < size) {
        uint8_t flags = 0;
        Bytes group = {0};
        for (int i = 0; i < 8; i++) {
            int bit = 0;
            if (pos >= size) {
                bit = 0;
            } else {
                size_t distance = 0, length = 0;
                if (match_window(work, size, pos, &distance, &length)) {
                    unsigned info = (unsigned)((distance << 4) |
                                               ((length - THRESHOLD) & 0x0F));
                    if (put(&group, (uint8_t)(info >> 8)) ||
                        put(&group, (uint8_t)info)) goto fail;
                    bit = 0;
                    pos += length;
                } else {
                    if (put(&group, work[pos])) goto fail;
                    pos++;
                    bit = 1;
                }
            }
            flags = (uint8_t)((flags >> 1) | ((bit & 1) << 7));
        }
        if (put(&out, flags) || putn(&out, group.data, group.len)) goto fail;
        free(group.data);
    }
    if (put(&out, 0) || put(&out, 0) || put(&out, 0)) goto fail;
    free(work);
    *out_len = out.len;
    return out.data;

fail:
    free(work);
    free(out.data);
    return NULL;
}
