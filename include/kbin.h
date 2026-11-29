#ifndef KBIN_H
#define KBIN_H

#include <stddef.h>
#include <stdint.h>

/* Minimal encoder/decoder for Konami's binary XML (kbinxml).
 * It implements the subset needed by Eacnet requests and resource manifests:
 * node starts/ends, attributes and scalar/string values.
 */

typedef struct {
    char *name;
    char *type;
    char *value;
    int parent;
} KBinNode;

typedef struct {
    KBinNode *nodes;
    size_t count;
    size_t cap;
} KBinDoc;

/* Decode a complete kbinxml document. Returns 0 on success. */
int kbin_decode(const uint8_t *buf, size_t len, KBinDoc *doc);
void kbin_doc_free(KBinDoc *doc);

/* Find first direct child of `parent` (-1 = root) with the given name. */
int kbin_find_child(const KBinDoc *doc, int parent, const char *name);
/* Find a node by slash separated path, e.g. "eacnet/response/url". */
int kbin_find_path(const KBinDoc *doc, const char *path);
const char *kbin_value(const KBinDoc *doc, int idx);

/* Encode the getResourceInfo request used by the konasteapp Eacnet API.
 * `flavour` selects the root element: "eacnet" or "p2d".
 * The caller must free() the returned buffer. */
int kbin_encode_resource_request(const char *flavour,
                                 const char *game_id,
                                 const char *soft_version,
                                 int full_bool,
                                 uint8_t **out,
                                 size_t *out_len);

/* Encode a simple {"method", params} P2D request (getServices, etc.). */
int kbin_encode_p2d_request(const char *method, int with_dummy,
                            uint8_t **out, size_t *out_len);

#endif
