#pragma once

#include <stdbool.h>
#include <stdint.h>

/** A directory entry. */
typedef struct {
    char name[127];
    bool is_dir:1;
    bool is_broken:1;
    bool is_hidden:1;
} Filename;

/** A directory's entries, the first 128. */
typedef struct {
    Filename files[128];
    int n_files;
} DesktopFiles;

/** a scan's helper thread, which stats what an entry's d_type can't tell
 * (:c:func:`find_files`); opaque */
typedef struct readdir_stats readdir_stats_t;

/** Fills wp from path's entries; returns whether they have changed.
 * Symlinks, entries of unknown type and mount points (/proc/self/mountinfo's)
 * are stat'ed by a helper thread, for a moment at most: what it doesn't
 * answer in time (a dead mount) is broken, and it stays in \*helper (NULL at
 * first) until it returns. helper NULL: none of that, the entries' d_type
 * only. */
int find_files( DesktopFiles* wp, const char* path, readdir_stats_t** helper );
/** lets go of \*helper; returns whether its thread is still stuck in the
 * kernel, so the library's code must stay mapped */
int find_files_done( readdir_stats_t** helper );
