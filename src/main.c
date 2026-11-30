#include "games.h"
#include "http.h"
#include "i18n.h"
#include "kbin.h"
#include "lz77.h"
#include "manifest.h"
#include "sync.h"
#include "util.h"

#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif
#include <time.h>

#define LOG(fmt, ...) do { printf(fmt, ##__VA_ARGS__); fflush(stdout); } while (0)

typedef struct {
    const char *game_id;
    const char *output;
    const char *manifest;
    const char *manifest_url;
    const char *manifest_hash;
    const char *save_response;
    const char *signature;
    const char *salt;
    const char *protocol;
    const char *api_url;
    const char *user_agent;
    const char *proxy;
    const char *lang;
    const char *pause_file;
    const char *stop_file;
    const char *state_file;
    int jobs;
    int verify;
    int dry_run;
    int quiet;
    int interactive;
    int timeout;
    int retries;
    int mode; /* 1 full, 2 response only, 3 response + manifest, 4 local sync, 5 save API XML */
} Options;

typedef struct {
    const GameProfile *game;
    Options opt;
    HttpConfig http;
} App;

static void save_response_if_requested(App *app, const KBinDoc *doc);

static const char *effective_protocol(const App *app, const GameProfile *g) {
    if (app->opt.protocol && *app->opt.protocol) return app->opt.protocol;
    return g ? g->protocol : "P2D:2015091800";
}

static void usage(const char *prog) {
    printf(tr("usage_title"), prog);
    printf("%s", tr("usage_game"));
    printf("%s", tr("usage_output"));
    printf("%s", tr("usage_manifest"));
    printf("%s", tr("usage_manifest_url"));
    printf("%s", tr("usage_manifest_hash"));
    printf("%s", tr("usage_save_response"));
    printf("%s", tr("usage_signature"));
    printf("%s", tr("usage_salt"));
    printf("%s", tr("usage_protocol"));
    printf("%s", tr("usage_api_url"));
    printf("%s", tr("usage_user_agent"));
    printf("%s", tr("usage_proxy"));
    printf("%s", tr("usage_lang"));
    printf("%s", tr("usage_pause_file"));
    printf("%s", tr("usage_stop_file"));
    printf("%s", tr("usage_state_file"));
    printf("%s", tr("usage_jobs"));
    printf("%s", tr("usage_timeout"));
    printf("%s", tr("usage_retries"));
    printf("%s", tr("usage_no_verify"));
    printf("%s", tr("usage_dry_run"));
    printf("%s", tr("usage_quiet"));
    printf("%s", tr("usage_mode"));
    printf("%s", tr("usage_list_games"));
    printf("%s", tr("usage_help"));
    printf("%s", tr("usage_footer"));
}

static int opt_eq(const char *a, const char *b) { return strcmp(a, b) == 0; }

static int parse_args(int argc, char **argv, Options *o) {
    memset(o, 0, sizeof(*o));
    o->jobs = 8;
    o->verify = 1;
    o->timeout = 30;
    o->retries = 3;
    o->mode = 1;
    /* Apply --lang before --help so usage is already localized. */
    for (int i = 1; i + 1 < argc; i++)
        if (opt_eq(argv[i], "--lang") || opt_eq(argv[i], "--language")) {
            int l = i18n_parse_lang(argv[i + 1]);
            if (l < 0) {
                fprintf(stderr, tr("err_invalid_lang"), argv[i + 1]);
                return -1;
            }
            i18n_set_lang((Lang)l);
        }
    if (argc <= 1) { o->interactive = 1; return 0; }
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (opt_eq(a, "-h") || opt_eq(a, "--help")) { usage(argv[0]); exit(0); }
        if (opt_eq(a, "--list-games")) { game_list(); exit(0); }
        if (opt_eq(a, "--no-verify")) { o->verify = 0; continue; }
        if (opt_eq(a, "--dry-run")) { o->dry_run = 1; continue; }
        if (opt_eq(a, "--quiet")) { o->quiet = 1; continue; }
#define NEED(flag, field) \
    if (opt_eq(a, flag)) { \
        if (++i >= argc) { fprintf(stderr, tr("err_missing_value"), flag); return -1; } \
        o->field = argv[i]; continue; \
    }
        NEED("--game", game_id)
        NEED("--output", output)
        NEED("--manifest", manifest)
        NEED("--manifest-url", manifest_url)
        NEED("--manifest-hash", manifest_hash)
        NEED("--save-response", save_response)
        NEED("--signature", signature)
        NEED("--salt", salt)
        NEED("--protocol", protocol)
        NEED("--api-url", api_url)
        NEED("--user-agent", user_agent)
        NEED("--proxy", proxy)
        NEED("--lang", lang)
        NEED("--language", lang)
        NEED("--pause-file", pause_file)
        NEED("--stop-file", stop_file)
        NEED("--state-file", state_file)
#undef NEED
        if (opt_eq(a, "--mode") && i + 1 < argc) { o->mode = atoi(argv[++i]); continue; }
        if (opt_eq(a, "--jobs") && i + 1 < argc) { o->jobs = atoi(argv[++i]); continue; }
        if (opt_eq(a, "--timeout") && i + 1 < argc) { o->timeout = atoi(argv[++i]); continue; }
        if (opt_eq(a, "--retries") && i + 1 < argc) { o->retries = atoi(argv[++i]); continue; }
        fprintf(stderr, tr("err_unknown_option"), a);
        return -1;
    }
    if (o->lang && *o->lang && i18n_parse_lang(o->lang) < 0) {
        fprintf(stderr, tr("err_invalid_lang"), o->lang);
        return -1;
    }
    return 0;
}

static int ask_int(const char *prompt, int min, int max) {
    char buf[64];
    for (;;) {
        printf("%s", prompt);
        fflush(stdout);
        if (!fgets(buf, sizeof(buf), stdin)) return -1;
        int v = atoi(buf);
        if (v >= min && v <= max) return v;
        printf("%s", tr("err_invalid_value"));
    }
}

static char *ask_line(const char *prompt) {
    char buf[4096];
    printf("%s", prompt);
    fflush(stdout);
    if (!fgets(buf, sizeof(buf), stdin)) return NULL;
    trim(buf);
    return strdup(buf);
}

static int choose_language(void) {
    printf("\n=== IDIOMA / LANGUAGE / 言語 ===\n");
    printf(" [1] Español\n");
    printf(" [2] English\n");
    printf(" [3] 日本語\n");
    int choice = ask_int("Selecciona / Select / 選択 [1-3]: ", 1, 3);
    if (choice < 0) return -1;
    i18n_set_lang((Lang)(choice - 1));
    return 0;
}

static int interactive(Options *o) {
    if (choose_language() != 0) return -1;
    printf("%s", tr("menu_title"));
    printf("%s", tr("menu_header"));
    printf("%s", tr("menu_separator"));
    game_list();
    printf("%s", tr("menu_local_manifest"));
    int g = ask_int(tr("menu_select_game"), 0, games_count);
    if (g < 0) return -1;
    if (g > 0) o->game_id = games[g - 1].id;
    printf("%s", tr("menu_modes"));
    printf("%s", tr("menu_mode1"));
    printf("%s", tr("menu_mode2"));
    printf("%s", tr("menu_mode3"));
    printf("%s", tr("menu_mode4"));
    printf("%s", tr("menu_mode5"));
    o->mode = ask_int(tr("menu_mode_prompt"), 1, 5);
    if (o->mode == 4 || g == 0) {
        char *m = ask_line(tr("menu_manifest_path"));
        if (m && *m) o->manifest = m; else free(m);
        if (!o->manifest) {
            char *u = ask_line(tr("menu_manifest_url"));
            if (u && *u) o->manifest_url = u; else free(u);
        }
    }
    if (o->mode == 2 || o->mode == 5) {
        const char *def = o->game_id ? o->game_id : "response";
        char prompt[512];
        char def_name[512];
        snprintf(def_name, sizeof(def_name), "%s.response.xml", def);
        snprintf(prompt, sizeof(prompt), tr("menu_save_response_prompt"), def_name);
        char *sr = ask_line(prompt);
        o->save_response = sr && *sr ? sr : strdup(def_name);
        if (sr && !*sr) free(sr);
    }
    if (o->mode == 1 || o->mode == 4) {
        const char *def = o->game_id ? game_find(o->game_id)->default_dir : "downloaded_assets";
        char prompt[512];
        snprintf(prompt, sizeof(prompt), tr("menu_output_prompt"), def);
        char *out = ask_line(prompt);
        o->output = out && *out ? out : strdup(def);
        if (out && !*out) free(out);
    }
    return 0;
}

static void dump_node(FILE *f, const KBinDoc *doc, int idx, int depth) {
    const KBinNode *n = &doc->nodes[idx];
    int has_children = 0;
    for (size_t i = 0; i < doc->count; i++)
        if (doc->nodes[i].parent == idx) { has_children = 1; break; }

    for (int d = 0; d < depth; d++) fputs("  ", f);
    fprintf(f, "<%s", n->name);
    if (strcmp(n->type, "void") != 0)
        fprintf(f, " __type=\"%s\"", n->type);
    if (!has_children) {
        fprintf(f, ">%s</%s>\n", n->value, n->name);
        return;
    }
    fputs(">\n", f);
    for (size_t i = 0; i < doc->count; i++)
        if (doc->nodes[i].parent == idx)
            dump_node(f, doc, (int)i, depth + 1);
    for (int d = 0; d < depth; d++) fputs("  ", f);
    fprintf(f, "</%s>\n", n->name);
}

static void dump_doc(FILE *f, const KBinDoc *doc, int idx, int depth) {
    if (!f || !doc) return;
    if (idx >= 0) { dump_node(f, doc, idx, depth); return; }
    for (size_t i = 0; i < doc->count; i++)
        if (doc->nodes[i].parent < 0) dump_node(f, doc, (int)i, depth);
}

static void save_response(const char *path, const KBinDoc *doc) {
    FILE *f = fopen(path, "w");
    if (!f) { fprintf(stderr, tr("err_write_response"), path); return; }
    fprintf(f, "<?xml version='1.0' encoding='UTF-8'?>\n");
    dump_doc(f, doc, 0, 0);
    fclose(f);
    LOG(tr("saved_response"), path);
}

static void put_be64(uint8_t out[8], uint64_t v) {
    for (int i = 0; i < 8; i++) out[i] = (uint8_t)(v >> (56 - 8 * i));
}

static char *make_signature(const uint8_t *comp, size_t comp_len,
                            const char *salt_text, const char *override,
                            int iidx) {
    if (override && *override) return strdup(override);
    /* INFINITAS preProcess calls (GetServices/GetServerClock) use the empty
     * SHA-256; GetFile passes its own salt and uses the same time-based scheme. */
    if (iidx && (!salt_text || !*salt_text))
        return sha256_hex((const uint8_t *)"", 0);
    uint64_t minutes = (uint64_t)(time(NULL) / 60);
    uint8_t tm[8];
    put_be64(tm, minutes);
    size_t salt_len = salt_text ? strlen(salt_text) : 0;
    size_t n = comp_len + 8 + salt_len;
    uint8_t *data = malloc(n);
    if (!data) return NULL;
    memcpy(data, comp, comp_len);
    memcpy(data + comp_len, tm, 8);
    if (salt_len) memcpy(data + comp_len + 8, salt_text, salt_len);
    char *sig = sha256_hex(data, n);
    free(data);
    return sig;
}

static int post_request(App *app, const char *url, const uint8_t *kbin,
                        size_t kbin_len, const char *salt,
                        const char *signature_override,
                        const GameProfile *g, MemBuf *out, char *err, size_t err_len) {
    size_t clen = 0;
    uint8_t *compressed = lz77_compress(kbin, kbin_len, &clen);
    if (!compressed) { snprintf(err, err_len, "%s", tr("err_lz77")); return -1; }
    /* konasteapp uses unpadded base64url; INFINITAS uses padded standard base64. */
    char *request = b64_encode(compressed, clen, g->infinas ? 0 : 1, g->infinas ? 1 : 0);
    if (!request) {
        free(compressed);
        snprintf(err, err_len, "%s", tr("err_base64"));
        return -1;
    }
    char *sig = make_signature(compressed, clen, salt, signature_override, g->infinas);
    free(compressed);
    if (!sig) { free(request); snprintf(err, err_len, "%s", tr("err_signature")); return -1; }
    const char *proto = effective_protocol(app, g);
    char body[16384];
    if (g->infinas)
        snprintf(body, sizeof(body),
                 "client_version=P2D:J:A:A:2020122300&protocol_version=%s&request=%s"
                 "&retry_count=0&signature=%s",
                 proto, request, sig);
    else
        snprintf(body, sizeof(body), "protocol_version=%s&request=%s&signature=%s",
                 proto, request, sig);
    if (getenv("KON_DEBUG")) fprintf(stderr, "BODY: %s\n", body);
    free(request);
    free(sig);
    return http_post(&app->http, url, body, out, err, err_len);
}

static int decode_api_response(const MemBuf *resp, const char *protocol,
                               KBinDoc *doc, uint8_t **plain, size_t *plain_len) {
    size_t skip = strlen(protocol) + 32; /* protocol string + response signature */
    if (skip >= resp->len) return -1;
    size_t n = 0;
    uint8_t *d = lz77_decompress(resp->data + skip, resp->len - skip, &n);
    if (!d) return -1;
    if (kbin_decode(d, n, doc) != 0) {
        free(d);
        return -1;
    }
    if (plain) { *plain = d; *plain_len = n; }
    else free(d);
    return 0;
}

static const char *find_value_by_name(const KBinDoc *doc, const char *name) {
    for (size_t i = 0; i < doc->count; i++)
        if (strcmp(doc->nodes[i].name, name) == 0 && doc->nodes[i].value[0])
            return doc->nodes[i].value;
    return NULL;
}

static int api_result(const KBinDoc *doc, int iidx, const char **url,
                      const char **hash) {
    const char *u = NULL, *h = NULL;
    if (iidx) {
        int idx = kbin_find_path(doc, "p2d/result/url");
        if (idx >= 0) u = kbin_value(doc, idx);
        idx = kbin_find_path(doc, "p2d/result/hash");
        if (idx >= 0) h = kbin_value(doc, idx);
    } else {
        int idx = kbin_find_path(doc, "eacnet/response/url");
        if (idx < 0) idx = kbin_find_path(doc, "response/url");
        if (idx >= 0) u = kbin_value(doc, idx);
        idx = kbin_find_path(doc, "eacnet/response/hash");
        if (idx < 0) idx = kbin_find_path(doc, "response/hash");
        if (idx >= 0) h = kbin_value(doc, idx);
    }
    if (!u) u = find_value_by_name(doc, "url");
    if (!h) h = find_value_by_name(doc, "hash");
    if (u && strncmp(u, "http", 4) != 0) u = NULL;
    if (h && strlen(h) != 64) h = NULL;
    *url = u;
    *hash = h;
    return u ? 0 : -1;
}

/* ------- INFINITAS: service discovery ------- */

typedef struct { char name[128]; char url[1024]; } Service;

static int iidx_services(App *app, Service **out, size_t *count, char *err, size_t err_len) {
    uint8_t *kb = NULL;
    size_t kblen = 0;
    if (kbin_encode_p2d_request("getServices", 1, &kb, &kblen) != 0) return -1;
    MemBuf resp = {0};
    const char *default_services =
        "https://p.eagate.573.jp/game/eac2dx/infinitas/APIEX/servletex2/preProcess/GetServices";
    const char *services_url = app->opt.api_url ? app->opt.api_url :
                               (app->game ? app->game->api_url : default_services);
    int rc = post_request(app, services_url, kb, kblen, NULL, NULL,
                          app->game, &resp, err, err_len);
    free(kb);
    if (rc != 0) { membuf_free(&resp); return -1; }
    KBinDoc doc;
    if (decode_api_response(&resp, effective_protocol(app, app->game),
                            &doc, NULL, NULL) != 0) {
        membuf_free(&resp);
        snprintf(err, err_len, "%s", tr("iidx_decode_services"));
        return -1;
    }
    membuf_free(&resp);
    Service *sv = calloc(64, sizeof(*sv));
    size_t n = 0;
    for (size_t i = 0; i < doc.count && n < 64; i++) {
        if (strcmp(doc.nodes[i].name, "service") != 0) continue;
        int ni = kbin_find_child(&doc, (int)i, "service_name");
        int ui = kbin_find_child(&doc, (int)i, "url");
        if (ni < 0 || ui < 0) continue;
        snprintf(sv[n].name, sizeof(sv[n].name), "%s", kbin_value(&doc, ni));
        snprintf(sv[n].url, sizeof(sv[n].url), "%s", kbin_value(&doc, ui));
        n++;
    }
    kbin_doc_free(&doc);
    *out = sv;
    *count = n;
    return 0;
}

static const char *service_url(const Service *sv, size_t n, const char *name) {
    for (size_t i = 0; i < n; i++)
        if (strcmp(sv[i].name, name) == 0) return sv[i].url;
    return NULL;
}

/* ------- main flow ------- */

static int fetch_manifest_info(App *app, const GameProfile *g,
                               char **url, char **hash,
                               uint8_t **blob, size_t *blob_len,
                               char *err, size_t err_len) {
    *url = NULL;
    *hash = NULL;
    *blob = NULL;
    *blob_len = 0;
    if (g->infinas) {
        Service *sv = NULL;
        size_t n = 0;
        if (iidx_services(app, &sv, &n, err, err_len) != 0) return -1;
        const char *clock_url = service_url(sv, n, "getServerClock");
        const char *file_url = service_url(sv, n, "getResourceInfo");
        if (!file_url) {
            snprintf(err, err_len, "%s", tr("iidx_no_service"));
            free(sv);
            return -1;
        }
        LOG(tr("iidx_services"), n, file_url);
        if (clock_url) {
            uint8_t *kb = NULL;
            size_t kbl = 0;
            kbin_encode_p2d_request("getServerClock", 1, &kb, &kbl);
            MemBuf cl = {0};
            if (post_request(app, clock_url, kb, kbl, NULL, NULL, g, &cl, err, err_len) == 0) {
                KBinDoc cd;
                if (decode_api_response(&cl, effective_protocol(app, g),
                                        &cd, NULL, NULL) == 0) {
                    int ci = kbin_find_path(&cd, "p2d/result/server_clock");
                    if (ci >= 0)
                        LOG(tr("iidx_clock"), kbin_value(&cd, ci));
                    kbin_doc_free(&cd);
                }
            }
            membuf_free(&cl);
            free(kb);
        }
        /* GetFile itself carries the resource manifest in its response. */
        uint8_t *kb = NULL;
        size_t kbl = 0;
        kbin_encode_resource_request("p2d", NULL, NULL, 1, &kb, &kbl);
        MemBuf resp = {0};
        int rc = post_request(app, file_url, kb, kbl,
                              app->opt.salt ? app->opt.salt : g->salt,
                              app->opt.signature, g, &resp, err, err_len);
        free(kb);
        if (rc != 0) { membuf_free(&resp); free(sv); return -1; }
        KBinDoc doc;
        uint8_t *plain = NULL;
        size_t plain_len = 0;
        if (decode_api_response(&resp, effective_protocol(app, g), &doc,
                                &plain, &plain_len) != 0) {
            membuf_free(&resp); free(sv);
            snprintf(err, err_len, "%s", tr("iidx_decode"));
            return -1;
        }
        membuf_free(&resp);
        int st = kbin_find_path(&doc, "p2d/status");
        const char *status = st >= 0 ? kbin_value(&doc, st) : tr("unknown");
        LOG(tr("iidx_status"), status);
        int ri = kbin_find_path(&doc, "p2d/result/resource_info");
        if (!status || strcmp(status, "0") != 0 || ri < 0) {
            kbin_doc_free(&doc);
            free(plain);
            free(sv);
            snprintf(err, err_len, "%s", tr("iidx_rejected"));
            return -1;
        }
        save_response_if_requested(app, &doc);
        int hi = kbin_find_path(&doc, "p2d/result/hash");
        if (hi >= 0 && kbin_value(&doc, hi))
            *hash = strdup(kbin_value(&doc, hi));
        *blob = plain;
        *blob_len = plain_len;
        size_t files = 0;
        for (size_t i = 0; i < doc.count; i++)
            if (strcmp(doc.nodes[i].name, "file") == 0) files++;
        LOG(tr("iidx_embedded"), files);
        kbin_doc_free(&doc);
        free(sv);
        return 0;
    }

    uint8_t *kb = NULL;
    size_t kbl = 0;
    if (kbin_encode_resource_request(g->flavour, g->game_id, g->soft_version,
                                     0, &kb, &kbl) != 0) {
        snprintf(err, err_len, "%s", tr("err_request_build"));
        return -1;
    }
    MemBuf resp = {0};
    int rc = post_request(app, app->opt.api_url ? app->opt.api_url : g->api_url,
                          kb, kbl, app->opt.salt ? app->opt.salt : g->salt,
                          app->opt.signature, g, &resp, err, err_len);
    free(kb);
    if (rc != 0) { membuf_free(&resp); return -1; }
    KBinDoc doc;
    if (decode_api_response(&resp, effective_protocol(app, g),
                            &doc, NULL, NULL) != 0) {
        membuf_free(&resp);
        snprintf(err, err_len, "%s", tr("err_decode_api"));
        return -1;
    }
    membuf_free(&resp);
    save_response_if_requested(app, &doc);
    const char *u = NULL, *h = NULL;
    int result = api_result(&doc, 0, &u, &h);
    if (result == 0) {
        *url = strdup(u);
        if (h) *hash = strdup(h);
        LOG(tr("manifest_url_line"), *url);
        LOG(tr("manifest_hash_line"), (hash && *hash) ? *hash : tr("not_available"));
    }
    kbin_doc_free(&doc);
    if (result != 0) snprintf(err, err_len, "%s", tr("err_no_manifest_url"));
    return result;
}

static void save_response_if_requested(App *app, const KBinDoc *doc) {
    const char *path = app->opt.save_response;
    char auto_path[512];
    if ((!path || !*path) && (app->opt.mode == 1 || app->opt.mode == 2 || app->opt.mode == 5) && app->game) {
        snprintf(auto_path, sizeof(auto_path), "%s.response.xml", app->game->id);
        path = auto_path;
    }
    if (path && *path) save_response(path, doc);
}

static int write_manifest_blob(const uint8_t *data, size_t len,
                               const char *path, char *err, size_t err_len) {
    FILE *f = fopen(path, "wb");
    if (!f) {
        snprintf(err, err_len, tr("err_create_file"), path);
        return -1;
    }
    size_t written = fwrite(data, 1, len, f);
    int close_rc = fclose(f);
    if (written != len || close_rc != 0) {
        snprintf(err, err_len, tr("err_write_file"), path);
        return -1;
    }
    LOG(tr("manifest_embedded_saved"), path, len);
    return 0;
}

static int download_manifest(App *app, const char *url, const char *expected_hash,
                             const char *path, char *err, size_t err_len) {
    LOG("%s", tr("downloading_manifest"));
    MemBuf data = {0};
    if (http_get_mem(&app->http, url, &data, err, err_len) != 0) {
        membuf_free(&data);
        return -1;
    }
    char *actual = sha256_hex(data.data, data.len);
    if (expected_hash && strlen(expected_hash) == 64 && actual) {
        if (strcasecmp(actual, expected_hash) == 0)
            LOG("%s", tr("manifest_hash_ok"));
        else
            LOG(tr("manifest_hash_warn"), expected_hash, actual);
    }
    free(actual);
    FILE *f = fopen(path, "wb");
    if (!f) {
        snprintf(err, err_len, tr("err_create_file"), path);
        membuf_free(&data);
        return -1;
    }
    fwrite(data.data, 1, data.len, f);
    fclose(f);
    LOG(tr("manifest_saved"), path, data.len);
    membuf_free(&data);
    return 0;
}

int main(int argc, char **argv) {
    App app;
    memset(&app, 0, sizeof(app));
    i18n_init();
    if (parse_args(argc, argv, &app.opt) != 0) return 2;
    if (app.opt.interactive && interactive(&app.opt) != 0) return 2;

    if (!app.opt.game_id && !app.opt.manifest && !app.opt.manifest_url) {
        fprintf(stderr, "%s", tr("err_must_specify"));
        return 2;
    }
    const GameProfile *g = NULL;
    if (app.opt.game_id) {
        g = game_find(app.opt.game_id);
        if (!g) {
            fprintf(stderr, tr("err_unknown_game"), app.opt.game_id);
            game_list();
            return 2;
        }
    }
    app.game = g;
    app.http.user_agent = app.opt.user_agent ? app.opt.user_agent : "e-AMUSEMENT CLOUD AGENT";
    app.http.proxy = app.opt.proxy;
    app.http.timeout = app.opt.timeout;
    app.http.retries = app.opt.retries;
    app.http.verbose = 0;
    http_init();

    char err[1024] = "";
    char *manifest_path = NULL;
    char *manifest_url = NULL;
    char *manifest_hash = NULL;
    uint8_t *api_blob = NULL;
    size_t api_blob_len = 0;

    if (app.opt.manifest) {
        manifest_path = strdup(app.opt.manifest);
    } else if (app.opt.manifest_url) {
        manifest_url = strdup(app.opt.manifest_url);
        manifest_hash = app.opt.manifest_hash ? strdup(app.opt.manifest_hash) : NULL;
    } else if (app.opt.mode == 2 || app.opt.mode == 3 || app.opt.mode == 1 || app.opt.mode == 5) {
        if (fetch_manifest_info(&app, g, &manifest_url, &manifest_hash,
                                &api_blob, &api_blob_len,
                                err, sizeof(err)) != 0) {
            fprintf(stderr, tr("err_prefix"), err);
            free(api_blob);
            free(manifest_url);
            free(manifest_hash);
            http_cleanup();
            return 1;
        }
        if (app.opt.mode == 2 || app.opt.mode == 5) {
            free(api_blob);
            free(manifest_url);
            free(manifest_hash);
            http_cleanup();
            return 0;
        }
        char name[512];
        snprintf(name, sizeof(name), "%s.resource_info.bin",
                 app.opt.game_id ? app.opt.game_id : "manifest");
        manifest_path = strdup(name);
        if (api_blob) {
            /* INFINITAS returns the manifest inside the API response itself. */
            if (write_manifest_blob(api_blob, api_blob_len,
                                    manifest_path, err, sizeof(err)) != 0) {
                fprintf(stderr, tr("err_prefix"), err);
                free(api_blob);
                free(manifest_path);
                http_cleanup();
                return 1;
            }
            if (manifest_hash)
                LOG(tr("iidx_hash_declared"), manifest_hash);
            free(api_blob);
            api_blob = NULL;
        }
    }
    free(api_blob);

    if (manifest_url && !manifest_path) {
        char name[512];
        snprintf(name, sizeof(name), "%s.resource_info.bin",
                 app.opt.game_id ? app.opt.game_id : "manifest");
        manifest_path = strdup(name);
    }
    if (manifest_url && manifest_path) {
        if (download_manifest(&app, manifest_url, manifest_hash,
                              manifest_path, err, sizeof(err)) != 0) {
            fprintf(stderr, tr("err_prefix"), err);
            http_cleanup();
            return 1;
        }
    }
    free(manifest_url);
    free(manifest_hash);

    if (app.opt.mode == 3) { http_cleanup(); return 0; }

    if (!manifest_path) {
        fprintf(stderr, "%s", tr("err_no_manifest"));
        http_cleanup();
        return 1;
    }
    Manifest manifest;
    if (manifest_load(manifest_path, &manifest, err, sizeof(err)) != 0) {
        fprintf(stderr, tr("err_prefix"), err);
        free(manifest_path);
        http_cleanup();
        return 1;
    }
    LOG(tr("manifest_files"), manifest.count);

    const char *out = app.opt.output;
    char *allocated_out = NULL;
    if (!out && g) {
        allocated_out = (char *)g->default_dir;
        out = allocated_out;
    }
    if (!out) out = "downloaded_assets";

    SyncOptions so;
    memset(&so, 0, sizeof(so));
    so.manifest = &manifest;
    so.output = out;
    so.http = &app.http;
    so.jobs = app.opt.jobs;
    so.verify = app.opt.verify;
    so.dry_run = app.opt.dry_run;
    so.quiet = app.opt.quiet;
    so.pause_file = app.opt.pause_file;
    so.stop_file = app.opt.stop_file;
    so.state_file = app.opt.state_file;
    SyncResult sr;
    int rc = sync_run(&so, &sr);
    (void)sr;
    manifest_free(&manifest);
    free(manifest_path);
    http_cleanup();
    return rc;
}
