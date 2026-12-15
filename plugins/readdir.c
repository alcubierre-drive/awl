/* pthread_timedjoin_np(), pthread_tryjoin_np() */
#define _GNU_SOURCE
#include "readdir.h"
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/** how long a scan waits for its helper's stats */
#define STAT_MS 200
/** the most entries a directory gives (:c:type:`DesktopFiles`' files) */
#define MAX_FILES 128

/** an entry's stat, as the helper finds it */
enum stat_state {
    /** not yet stat'ed (or stuck on it) */
    STAT_PENDING,
    /** a file, or anything else that isn't a directory */
    STAT_FILE,
    /** a directory */
    STAT_DIR,
    /** a dangling symlink, a dead mount, ...: broken */
    STAT_FAILED,
};

/** A scan's helper thread and the entries it stats (:c:func:`resolve`).
 * Freed by whichever of the helper and the scanner lets go last, so a
 * helper stuck in the kernel can be left behind. */
struct readdir_stats {
    pthread_t thread;
    /** 2 while both the scanner and the helper hold it */
    atomic_int refs;
    /** the directory's, the helper's own copy */
    int dfd;
    /** how many of e are to be stat'ed */
    int n;
    struct {
        char name[sizeof(((Filename*)0)->name)];
        /** an :c:enum:`stat_state` */
        atomic_int state;
    } e[MAX_FILES];
};

static int filename_sort( const void* f1_, const void* f2_ ) {
    const Filename *f1 = f1_, *f2 = f2_;
    if (f1->is_dir && !f2->is_dir) return 1;
    if (!f1->is_dir && f2->is_dir) return -1;
    return strncmp( f1->name, f2->name, 127 );
}

/** lets go of s; the last one frees it */
static void stats_unref( readdir_stats_t* s ) {
    if (atomic_fetch_sub( &s->refs, 1 ) != 1) return;
    close( s->dfd );
    free( s );
}

/** the helper: stats s's entries, symlinks followed, autofs ones not
 * mounted */
static void* stats_run( void* data ) {
    readdir_stats_t* s = data;
    for (int i = 0; i < s->n; i++) {
        struct stat st;
        const int ok = !fstatat( s->dfd, s->e[i].name, &st, AT_NO_AUTOMOUNT );
        atomic_store( &s->e[i].state, !ok ? STAT_FAILED : S_ISDIR( st.st_mode ) ? STAT_DIR : STAT_FILE );
    }
    stats_unref( s );
    return NULL;
}

#define MTMAX 4096
#define STR_(X) #X
#define STR(X) STR_(X)
/** Marks in mnt which of files are mount points, from /proc/self/mountinfo
 * (reading it never touches a mount, so it can't hang); path is their
 * directory. */
static void mount_points( const Filename* files, int n, const char* path, bool* mnt ) {
    char real[PATH_MAX+1] = {0};
    if (!realpath(path, real)) return;
    const size_t len = strlen(real);
    if (len >= MTMAX) return;
    FILE* f = fopen("/proc/self/mountinfo", "re");
    if (!f) return;
    char mt[MTMAX+1] = {0};
    int s = EOF;
    while ((s = fscanf(f, "%*s %*s %*s %*s %"STR(MTMAX)"s", mt)) == 1) { /* 5th entry: mountpoint */
        while ((s = fgetc(f)) != EOF && s != '\n') {} /* continue to the next line or EOF */
        for (char *r = mt, *w = mt; (*w = *r); r++, w++) /* undo the kernel's \ooo formatting */
            if (r[0] == '\\' && r[1] && r[2] && r[3]) {
                *w = (char)((r[1] - '0') << 6 | (r[2] - '0') << 3 | (r[3] - '0'));
                r += 3;
            }
        if (strncmp(mt, real, len) || mt[len] != '/' || strchr(mt+len+1, '/')) continue;
        for (int i=0; i<n; i++)
            if (!strcmp(files[i].name, mt+len+1))
                mnt[i] = true;
    }
    fclose(f);
}

/** f as s's answer for it says, by name: broken without one (s stuck before
 * it, or f new since); the directory d_type said unless s knows */
static void take( Filename* f, const readdir_stats_t* s ) {
    int st = STAT_PENDING;
    for (int i = 0; i < s->n && st == STAT_PENDING; i++)
        if (!strcmp( s->e[i].name, f->name )) st = atomic_load( &s->e[i].state );
    f->is_broken = st == STAT_PENDING || st == STAT_FAILED;
    if (st == STAT_DIR || st == STAT_FILE) f->is_dir = st == STAT_DIR;
}

/** What d_type can't tell: whether a symlink, an entry of unknown type or a
 * mount point is broken (dangling, a dead mount), and whether it is a
 * directory. A helper thread stats them, waited for :c:macro:`STAT_MS`;
 * what it hasn't answered by then is broken, and the helper is kept in
 * *helper. While it is still stuck, no other starts: its answers so far
 * stand, the rest is broken. dfd is path's, opened. Without helper:
 * nothing, d_type it is. */
static void resolve( Filename* files, const unsigned char* type, int n, const char* path, int dfd,
                     readdir_stats_t** helper ) {
    bool mnt[MAX_FILES] = {0};
    int need[MAX_FILES], nn = 0;
    if (!helper) return;
    mount_points( files, n, path, mnt );
    for (int i = 0; i < n; i++)
        if (type[i] == DT_LNK || type[i] == DT_UNKNOWN || mnt[i]) need[nn++] = i;
    if (!nn) return;

    if (*helper && pthread_tryjoin_np( (*helper)->thread, NULL )) {
        for (int i = 0; i < nn; i++) take( &files[need[i]], *helper );
        return;
    }
    if (*helper) stats_unref( *helper ); /* joined: it let go already */
    *helper = NULL;

    readdir_stats_t* s = calloc( 1, sizeof(*s) );
    if (!s) return;
    if ((s->dfd = fcntl( dfd, F_DUPFD_CLOEXEC, 0 )) < 0) { free( s ); return; }
    s->n = nn;
    for (int i = 0; i < nn; i++)
        memcpy( s->e[i].name, files[need[i]].name, sizeof(s->e[i].name) );
    atomic_init( &s->refs, 2 );
    /* signals are the main thread's */
    sigset_t all, old;
    sigfillset( &all );
    pthread_sigmask( SIG_SETMASK, &all, &old );
    const int err = pthread_create( &s->thread, NULL, stats_run, s );
    pthread_sigmask( SIG_SETMASK, &old, NULL );
    if (err) { close( s->dfd ); free( s ); return; }
    pthread_setname_np( s->thread, "awl-stat" );

    struct timespec until;
    clock_gettime( CLOCK_REALTIME, &until );
    until.tv_nsec += STAT_MS * 1000000L;
    if (until.tv_nsec >= 1000000000) { until.tv_sec++; until.tv_nsec -= 1000000000; }
    const int joined = !pthread_timedjoin_np( s->thread, NULL, &until );
    for (int i = 0; i < nn; i++) take( &files[need[i]], s );
    if (joined) stats_unref( s );
    else *helper = s;
}

int find_files( DesktopFiles* wp, const char* path, readdir_stats_t** helper ) {
    Filename files[MAX_FILES] = {0};
    unsigned char type[MAX_FILES];
    int n_files = 0;
    DIR* d = opendir( path );
    if (d) {
        struct dirent* dir;
        while (n_files < MAX_FILES && (dir = readdir( d ))) {
            if (!dir->d_name[0] || !strcmp( dir->d_name, "." ) || !strcmp( dir->d_name, ".." )) continue;
            files[n_files].is_dir = dir->d_type == DT_DIR;
            files[n_files].is_hidden = dir->d_name[0] == '.';
            strncpy( files[n_files].name, dir->d_name, sizeof(files[n_files].name)-1 );
            type[n_files++] = dir->d_type;
        }
        resolve( files, type, n_files, path, dirfd( d ), helper );
        closedir( d );
    }
    qsort( files, n_files, sizeof(Filename), filename_sort );

    // update files/n_files
    int update = wp->n_files != n_files || memcmp( wp->files, files, sizeof(files) );
    if (update) {
        memcpy( wp->files, files, sizeof(files) );
        wp->n_files = n_files;
    }
    return update;
}

int find_files_done( readdir_stats_t** helper ) {
    readdir_stats_t* s = *helper;
    if (!s) return 0;
    *helper = NULL;
    const int stuck = pthread_tryjoin_np( s->thread, NULL ) != 0;
    if (stuck) pthread_detach( s->thread );
    stats_unref( s );
    return stuck;
}
