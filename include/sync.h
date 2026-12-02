#ifndef SYNC_H
#define SYNC_H

#include "http.h"
#include "manifest.h"

typedef struct {
    const Manifest *manifest;
    const char *output;
    const HttpConfig *http;
    int jobs;
    int verify;
    int dry_run;
    int quiet;
    /* Optional control files used by the pause/resume wrapper scripts. */
    const char *pause_file;   /* while it exists, workers wait */
    const char *stop_file;    /* while it exists, workers exit gracefully */
    const char *state_file;   /* progress snapshot, rewritten after each asset */
} SyncOptions;

typedef struct {
    size_t total;
    size_t downloaded;
    size_t skipped;
    size_t failed;
    long long bytes;
} SyncResult;

/* Synchronize all assets in `opts->manifest` into `opts->output`. */
int sync_run(const SyncOptions *opts, SyncResult *result);

#endif
