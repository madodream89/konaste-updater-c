#include "sync.h"
#include "i18n.h"
#include "util.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

typedef struct {
    const SyncOptions *opts;
    pthread_mutex_t lock;
    size_t next;
    size_t seen;
    size_t downloaded;
    size_t skipped;
    size_t failed;
    long long bytes;
    int pause_logged;
    int paused;
    int stopped;
} Shared;

static int control_exists(const char *path) {
    struct stat st;
    return path && *path && stat(path, &st) == 0;
}

static void write_state(Shared *s) {
    const char *path = s->opts->state_file;
    if (!path || !*path) return;
    char tmp[4096];
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) return;
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f,
            "total=%zu\n"
            "processed=%zu\n"
            "downloaded=%zu\n"
            "skipped=%zu\n"
            "failed=%zu\n"
            "bytes=%lld\n"
            "paused=%d\n"
            "stopped=%d\n",
            s->opts->manifest->count, s->seen, s->downloaded, s->skipped,
            s->failed, s->bytes, s->paused ? 1 : 0, s->stopped ? 1 : 0);
    fclose(f);
    rename(tmp, path);
}

static void sleep_ms(long ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

static void log_line(Shared *s, const char *fmt, ...) {
    if (s->opts->quiet) return;
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    pthread_mutex_lock(&s->lock);
    printf("%s\n", buf);
    fflush(stdout);
    pthread_mutex_unlock(&s->lock);
}

static int file_is_valid(const Asset *a, const char *path, int verify) {
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    /* Konaste manifests include legitimate zero-byte placeholder files
     * (SHA-256 e3b0c442...).  Only reject a size mismatch when the manifest
     * actually declares one; size == -1 means unknown. */
    if (a->size >= 0 && st.st_size != (off_t)a->size) return 0;
    if (!verify || !a->sum || strlen(a->sum) != 64) return 1;
    char hex[65];
    if (sha256_file(path, hex) != 0) return 0;
    return strcmp(hex, a->sum) == 0;
}

static void *worker(void *arg) {
    Shared *s = arg;
    const SyncOptions *o = s->opts;

    for (;;) {
        if (control_exists(o->stop_file)) {
            pthread_mutex_lock(&s->lock);
            s->stopped = 1;
            pthread_mutex_unlock(&s->lock);
            log_line(s, "%s", tr("sync_stopped"));
            write_state(s);
            break;
        }
        if (control_exists(o->pause_file)) {
            pthread_mutex_lock(&s->lock);
            int first = !s->pause_logged;
            s->pause_logged = 1;
            s->paused = 1;
            pthread_mutex_unlock(&s->lock);
            if (first) {
                log_line(s, tr("sync_paused"), o->pause_file);
                write_state(s);
            }
            sleep_ms(300);
            continue;
        }
        pthread_mutex_lock(&s->lock);
        int was_paused = s->pause_logged;
        s->pause_logged = 0;
        s->paused = 0;
        pthread_mutex_unlock(&s->lock);
        if (was_paused) {
            log_line(s, "%s", tr("sync_resumed"));
            write_state(s);
        }

        pthread_mutex_lock(&s->lock);
        size_t idx = s->next++;
        pthread_mutex_unlock(&s->lock);
        if (idx >= o->manifest->count) break;

        const Asset *a = &o->manifest->items[idx];
        char rel[4096];
        path_sanitize(rel, sizeof(rel), a->path);
        if (!*rel) {
            log_line(s, tr("sync_unsafe"), idx + 1,
                     o->manifest->count, a->path);
            pthread_mutex_lock(&s->lock);
            s->failed++;
            s->seen++;
            pthread_mutex_unlock(&s->lock);
            write_state(s);
            continue;
        }
        char dest[8192];
        snprintf(dest, sizeof(dest), "%s/%s", o->output, rel);
        if (make_parent_dirs(dest) != 0) {
            log_line(s, tr("sync_mkdir_error"), idx + 1,
                     o->manifest->count, rel);
            pthread_mutex_lock(&s->lock);
            s->failed++;
            s->seen++;
            pthread_mutex_unlock(&s->lock);
            write_state(s);
            continue;
        }
        if (file_is_valid(a, dest, o->verify)) {
            log_line(s, tr("sync_skip"), idx + 1,
                     o->manifest->count, rel);
            pthread_mutex_lock(&s->lock);
            s->skipped++;
            s->seen++;
            s->bytes += a->size > 0 ? a->size : 0;
            pthread_mutex_unlock(&s->lock);
            write_state(s);
            continue;
        }
        if (o->dry_run) {
            log_line(s, tr("sync_would"), idx + 1,
                     o->manifest->count, rel);
            pthread_mutex_lock(&s->lock);
            s->seen++;
            pthread_mutex_unlock(&s->lock);
            write_state(s);
            continue;
        }

        int ok = 0;
        char err[512] = "";
        for (int attempt = 1; attempt <= 3 && !ok; attempt++) {
            if (http_get_file(o->http, a->url, dest, NULL, NULL,
                              err, sizeof(err)) != 0)
                continue;
            if (!file_is_valid(a, dest, o->verify)) {
                snprintf(err, sizeof(err), "hash/size mismatch");
                remove(dest);
                continue;
            }
            ok = 1;
        }
        pthread_mutex_lock(&s->lock);
        if (ok) {
            s->downloaded++;
            s->bytes += a->size > 0 ? a->size : 0;
        } else {
            s->failed++;
        }
        s->seen++;
        pthread_mutex_unlock(&s->lock);
        write_state(s);
        if (ok)
            log_line(s, tr("sync_ok"), idx + 1, o->manifest->count, rel);
        else
            log_line(s, tr("sync_failed"), idx + 1,
                     o->manifest->count, rel, err);
    }
    return NULL;
}

int sync_run(const SyncOptions *opts, SyncResult *result) {
    if (!opts || !opts->manifest || !opts->output) return -1;
    Shared s;
    memset(&s, 0, sizeof(s));
    s.opts = opts;
    pthread_mutex_init(&s.lock, NULL);
    write_state(&s);
    int jobs = opts->jobs > 0 ? opts->jobs : 8;
    if (jobs > 64) jobs = 64;
    pthread_t *threads = calloc((size_t)jobs, sizeof(*threads));
    if (!threads) { pthread_mutex_destroy(&s.lock); return -1; }
    for (int i = 0; i < jobs; i++)
        pthread_create(&threads[i], NULL, worker, &s);
    for (int i = 0; i < jobs; i++)
        pthread_join(threads[i], NULL);
    free(threads);
    pthread_mutex_destroy(&s.lock);

    if (result) {
        result->total = opts->manifest->count;
        result->downloaded = s.downloaded;
        result->skipped = s.skipped;
        result->failed = s.failed;
        result->bytes = s.bytes;
    }
    if (!opts->quiet) {
        printf("\n=============================================\n");
        printf("%s", tr("sync_summary_title"));
        printf("=============================================\n");
        printf(tr("sync_summary_total"), opts->manifest->count);
        printf(tr("sync_summary_downloaded"), s.downloaded);
        printf(tr("sync_summary_skipped"), s.skipped);
        printf(tr("sync_summary_failed"), s.failed);
        if (s.bytes > 0)
            printf(tr("sync_summary_bytes"), (double)s.bytes / 1048576.0);
    }
    return s.failed == 0 ? 0 : 1;
}
