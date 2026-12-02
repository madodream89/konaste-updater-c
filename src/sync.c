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
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

typedef struct {
    long long now;
    long long total;
} ProgressSlot;

typedef struct {
    const SyncOptions *opts;
    pthread_mutex_t lock;
    size_t next;
    size_t seen;
    size_t downloaded;
    size_t skipped;
    size_t failed;
    long long bytes;
    long long net_bytes;
    long long total_bytes;
    ProgressSlot *slots;
    int jobs;
    int worker_count;
    int dynamic_progress;
    int progress_stop;
    int progress_visible;
    size_t progress_len;
    double progress_start;
    double progress_last_time;
    double progress_last_print;
    long long progress_last_bytes;
    double progress_speed;
    int pause_logged;
    int paused;
    int stopped;
} Shared;

typedef struct {
    Shared *s;
    int id;
} ProgressCtx;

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

static double now_seconds(void) {
    return (double)time(NULL);
}

static void format_duration(double sec, char *out, size_t n) {
    if (sec < 0) {
        snprintf(out, n, "--:--");
        return;
    }
    long total = (long)(sec + 0.5);
    long h = total / 3600;
    long m = (total % 3600) / 60;
    long s = total % 60;
    if (h > 0)
        snprintf(out, n, "%ld:%02ld:%02ld", h, m, s);
    else
        snprintf(out, n, "%ld:%02ld", m, s);
}

static void format_speed(double bps, char *out, size_t n) {
    if (bps < 1024.0)
        snprintf(out, n, "%.0f B/s", bps);
    else if (bps < 1048576.0)
        snprintf(out, n, "%.1f KiB/s", bps / 1024.0);
    else
        snprintf(out, n, "%.1f MiB/s", bps / 1048576.0);
}

static int stdout_is_tty(void) {
#ifdef _WIN32
    return _isatty(_fileno(stdout));
#else
    return isatty(fileno(stdout));
#endif
}

static void clear_progress_locked(Shared *s) {
    if (!s->progress_visible) return;
    if (s->dynamic_progress) {
        printf("\r");
        for (size_t i = 0; i < s->progress_len; i++) putchar(' ');
        printf("\r");
        fflush(stdout);
    }
    s->progress_visible = 0;
    s->progress_len = 0;
}

static long long progress_done_locked(Shared *s) {
    long long done = s->bytes;
    for (int i = 0; i < s->jobs; i++)
        done += s->slots[i].now;
    return done;
}

static int progress_percent_locked(Shared *s, long long done) {
    if (s->total_bytes > 0) {
        long long p = done * 100 / s->total_bytes;
        if (p < 0) p = 0;
        if (p > 100) p = 100;
        return (int)p;
    }
    if (s->opts->manifest->count > 0)
        return (int)(s->seen * 100 / s->opts->manifest->count);
    return 0;
}

static void log_line(Shared *s, const char *fmt, ...) {
    if (s->opts->quiet) return;
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    pthread_mutex_lock(&s->lock);
    clear_progress_locked(s);
    printf("%s\n", buf);
    fflush(stdout);
    pthread_mutex_unlock(&s->lock);
}

static void sync_progress(void *user, curl_off_t now, curl_off_t total) {
    ProgressCtx *pc = user;
    Shared *s = pc->s;
    pthread_mutex_lock(&s->lock);
    s->slots[pc->id].now = (long long)now;
    s->slots[pc->id].total = (long long)total;
    pthread_mutex_unlock(&s->lock);
}

static void *progress_monitor(void *arg) {
    Shared *s = arg;
    for (;;) {
        pthread_mutex_lock(&s->lock);
        if (s->progress_stop) {
            clear_progress_locked(s);
            pthread_mutex_unlock(&s->lock);
            break;
        }
        double now = now_seconds();
        long long done = progress_done_locked(s);
        long long net_done = s->net_bytes;
        for (int i = 0; i < s->jobs; i++)
            net_done += s->slots[i].now;
        double elapsed = now - s->progress_start;
        if (elapsed < 0) elapsed = 0;
        double dt = now - s->progress_last_time;
        if (dt >= 0.5) {
            double inst = (double)(net_done - s->progress_last_bytes) / dt;
            if (inst < 0) inst = 0;
            if (s->progress_speed > 0)
                s->progress_speed = 0.7 * s->progress_speed + 0.3 * inst;
            else
                s->progress_speed = inst;
            s->progress_last_bytes = net_done;
            s->progress_last_time = now;
        }
        int pct = progress_percent_locked(s, done);
        double eta = 0;
        if (s->total_bytes > done && s->progress_speed > 1.0)
            eta = (double)(s->total_bytes - done) / s->progress_speed;
        char bar[21];
        int fill = pct * 20 / 100;
        for (int i = 0; i < 20; i++) bar[i] = i < fill ? '#' : '-';
        bar[20] = 0;
        char sp[32], el[32], tot[32];
        format_speed(s->progress_speed, sp, sizeof(sp));
        format_duration(elapsed, el, sizeof(el));
        if (s->progress_speed > 1.0)
            format_duration(elapsed + eta, tot, sizeof(tot));
        else
            snprintf(tot, sizeof(tot), "--:--");
        char line[256];
        int n = snprintf(line, sizeof(line),
                         "[%s] %3d%%  %s  %s/%s  (%zu/%zu)",
                         bar, pct, sp, el, tot, s->seen,
                         s->opts->manifest->count);
        if (n < 0) n = 0;
        if (n > (int)sizeof(line) - 1) n = (int)sizeof(line) - 1;
        int should_print = s->dynamic_progress ||
                           (now - s->progress_last_print >= 5.0);
        if (should_print) {
            if (s->dynamic_progress) {
                printf("\r%s", line);
                for (size_t i = (size_t)n; i < s->progress_len; i++) putchar(' ');
                fflush(stdout);
                s->progress_visible = 1;
                s->progress_len = (size_t)n;
            } else {
                printf("%s\n", line);
                fflush(stdout);
            }
            s->progress_last_print = now;
        }
        pthread_mutex_unlock(&s->lock);
        sleep_ms(250);
    }
    return NULL;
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
    int wid;
    pthread_mutex_lock(&s->lock);
    wid = s->worker_count++;
    pthread_mutex_unlock(&s->lock);
    ProgressCtx pctx = {s, wid};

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
            pthread_mutex_lock(&s->lock);
            s->slots[wid].now = 0;
            s->slots[wid].total = a->size > 0 ? a->size : 0;
            pthread_mutex_unlock(&s->lock);
            if (http_get_file(o->http, a->url, dest, sync_progress, &pctx,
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
        s->slots[wid].now = 0;
        s->slots[wid].total = 0;
        if (ok) {
            s->downloaded++;
            s->bytes += a->size > 0 ? a->size : 0;
            s->net_bytes += a->size > 0 ? a->size : 0;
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
    int jobs = opts->jobs > 0 ? opts->jobs : 8;
    if (jobs > 64) jobs = 64;
    s.jobs = jobs;
    s.slots = calloc((size_t)jobs, sizeof(*s.slots));
    if (!s.slots) { pthread_mutex_destroy(&s.lock); return -1; }
    for (size_t i = 0; i < opts->manifest->count; i++) {
        if (opts->manifest->items[i].size > 0)
            s.total_bytes += opts->manifest->items[i].size;
    }
    s.progress_start = now_seconds();
    s.progress_last_time = s.progress_start;
    s.progress_last_print = s.progress_start;
    s.progress_last_bytes = 0;
    s.dynamic_progress = !opts->quiet && !opts->dry_run && stdout_is_tty();
    write_state(&s);
    pthread_t *threads = calloc((size_t)jobs, sizeof(*threads));
    if (!threads) {
        free(s.slots);
        pthread_mutex_destroy(&s.lock);
        return -1;
    }
    pthread_t monitor;
    int have_monitor = 0;
    if (!opts->quiet && !opts->dry_run) {
        if (pthread_create(&monitor, NULL, progress_monitor, &s) == 0)
            have_monitor = 1;
    }
    for (int i = 0; i < jobs; i++)
        pthread_create(&threads[i], NULL, worker, &s);
    for (int i = 0; i < jobs; i++)
        pthread_join(threads[i], NULL);
    double elapsed = now_seconds() - s.progress_start;
    if (elapsed < 0) elapsed = 0;
    free(threads);
    if (have_monitor) {
        pthread_mutex_lock(&s.lock);
        s.progress_stop = 1;
        pthread_mutex_unlock(&s.lock);
        pthread_join(monitor, NULL);
    }
    pthread_mutex_destroy(&s.lock);
    free(s.slots);

    if (result) {
        result->total = opts->manifest->count;
        result->downloaded = s.downloaded;
        result->skipped = s.skipped;
        result->failed = s.failed;
        result->bytes = s.bytes;
    }
    if (!opts->quiet) {
        char dur[32];
        format_duration(elapsed, dur, sizeof(dur));
        printf("\n=============================================\n");
        printf("%s", tr("sync_summary_title"));
        printf("=============================================\n");
        printf(tr("sync_summary_total"), opts->manifest->count);
        printf(tr("sync_summary_downloaded"), s.downloaded);
        printf(tr("sync_summary_skipped"), s.skipped);
        printf(tr("sync_summary_failed"), s.failed);
        if (s.net_bytes > 0)
            printf(tr("sync_summary_bytes"), (double)s.net_bytes / 1048576.0);
        printf(tr("sync_summary_time"), dur);
        if (elapsed > 0 && s.net_bytes > 0) {
            char sp[32];
            format_speed((double)s.net_bytes / elapsed, sp, sizeof(sp));
            printf(tr("sync_summary_avg_speed"), sp);
        }
    }
    return s.failed == 0 ? 0 : 1;
}
