/* memfd_create() */
#define _GNU_SOURCE

#include "awl_plugin_host.h"
#include "awl_plugin_abi.h"
#include "awl_capture.h"
#include "awl_client.h"
#include "awl_dict.h"
#include "awl_input.h"
#include "awl_layout.h"
#include "awl_lockscreen.h"
#include "awl_notifications.h"
#include "awl_output.h"
#include "awl_popup.h"
#include "awl_process.h"
#include "awl_redraw.h"
#include "awl_window.h"

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

/** :c:member:`awl_host_t.timer_add() <awl_host_t.timer_add>`'s timers,
 * ``link`` in :c:member:`awl_process_t.plugins`' timers: the plugins',
 * reaped after they stop (:c:func:`plugins_reap`) */
struct awl_timer {
    struct wl_event_source* source;
    void (*fn)( void* data );
    void* data;
    struct wl_list link;
};

static int timer_fire( void* data ) {
    awl_timer_t* t = data;
    t->fn( t->data );
    return 0;
}

/** a timer on the main loop that calls fn( data ), unarmed */
static awl_timer_t* timer_add( awl_server_t* srv, void (*fn)( void* data ), void* data ) {
    if (!srv->event_loop || !fn) return NULL;
    awl_timer_t* t = calloc_or_die( 1, sizeof(*t) );
    t->fn = fn;
    t->data = data;
    t->source = wl_event_loop_add_timer( srv->event_loop, timer_fire, t );
    wl_list_insert( &srv->proc->plugins.timers, &t->link );
    return t;
}

/** fn in ms milliseconds, instead of when it was due; 0 disarms it */
static void timer_set( awl_timer_t* t, int ms ) {
    if (t) wl_event_source_timer_update( t->source, ms > 0 ? ms : 0 );
}

/** NULL is fine */
static void timer_remove( awl_timer_t* t ) {
    if (!t) return;
    wl_list_remove( &t->link );
    wl_event_source_remove( t->source );
    free( t );
}

/** :c:member:`awl_host_t.notif_invoke`: with a token of awl's, so the client may
 * bring its window up */
static void notif_invoke( awl_server_t* srv, uint32_t id, const char* key ) {
    awl_notifications_invoke( srv, id, key, activation_token(srv) );
}

/** after the library's fini, before it is unloaded: destroys the popups and
 * timers it left (warning about them), whose callbacks point into it */
static void plugins_reap( awl_server_t *srv ) {
    awl_timer_t *t, *tmp;
    int np = popups_reap(srv), nt = 0, ng = grab_reap(srv);
    wl_list_for_each_safe( t, tmp, &srv->proc->plugins.timers, link ) {
        nt++;
        timer_remove( t );
    }
    if (np || nt || ng)
        awl_wrn_printf( "plugins: the library left %d popup(s), %d timer(s) and %d grab(s), removed\n",
                        np, nt, ng );
}

/* The library's calls that reach awl's process state: the library passes
 * back awl_host->srv, the process is its proc. Any thread, as what they
 * call: srv->proc is set before the library loads and doesn't change. */

/** :c:member:`awl_host_t.redraw_request` */
static void host_redraw_request( awl_server_t* srv ) {
    awl_redraw_request( srv->proc );
}

/** :c:member:`awl_host_t.lock_request` */
static void host_lock_request( awl_server_t* srv ) {
    awl_lock_request( srv->proc );
}

/** :c:member:`awl_host_t.logind_state` */
static void host_logind_state( awl_server_t* srv, unsigned flags ) {
    awl_lock_logind_state( srv->proc, flags );
}

/** :c:member:`awl_host_t.font_style` */
static struct fcft_font* host_font_style( awl_server_t* srv, struct fcft_font* font, int style ) {
    return awl_font_style( srv->proc, font, style );
}

/** :c:member:`awl_host_t.font_release` */
static void host_font_release( awl_server_t* srv, struct fcft_font* font ) {
    awl_font_release( srv->proc, font );
}

/** what the library gets as awl_host, copied to :c:member:`awl_process_t.plugins`
 * on the first load, which sets its srv and cfg.s */
static const awl_host_t host_template = {
    .abi = AWL_PLUGIN_ABI,
    .sizeof_host = sizeof(awl_host_t),
    .sizeof_draw = sizeof(awl_bar_t),
    .sizeof_widget = sizeof(widget_t),
    .sizeof_config = sizeof(awl_config_t),

    .redraw_request = host_redraw_request,
    .log = awl_dbg_printf,
    .lock_request = host_lock_request,
    .logind_state = host_logind_state,
    .cfg = {
        .s_new = &awl_dict_new,
        .s_destroy = &awl_dict_destroy,
        .s_set = &awl_dict_set,
        .s_get = &awl_dict_get,
        .s_del = &awl_dict_del,
        .s_len = &awl_dict_len,
        .s_next = &awl_dict_next,
        .s_iter = &awl_dict_iter,
        .s_lock = &awl_dict_lock,
        .s_unlock = &awl_dict_unlock,
        .s_strdup = &awl_dict_strdup,
        .s_strncpy = &awl_dict_strncpy,
    },

    .text = awl_draw_text,
    .text_over = awl_draw_text_over,
    .text_width = awl_draw_text_width,
    .font_style = host_font_style,
    .font_release = host_font_release,

    .config_defaults = config_defaults,
    .actions = &awl_actions,
    .arranges = &awl_arranges,
    .focus_client = client_focus,
    .client_set_visible = client_set_visible,
    .arrange = arrange,
    .monitor_named = monitor_named,
    .monitor_selected = monitor_selected,
    .monitor_scale = monitor_scale,
    .idle_mode = get_idle_mode,

    .window_create = popup_create,
    .window_destroy = popup_destroy,
    .window_set_menu_style = popup_set_menu_style,
    .window_set_persistent = popup_set_persistent,
    .window_set_colors = popup_set_colors,
    .window_set_border_width = popup_set_border_width,
    .window_room = popup_room,
    .window_box = popup_box,
    .window_set_text = awl_window_set_text,
    .window_set_painter = awl_window_set_painter,
    .window_redraw = awl_window_redraw,
    .window_show = popup_show,
    .window_show_beside = popup_show_beside,
    .window_show_at = popup_show_at,
    .window_hide = popup_hide,
    .window_monitor = awl_window_monitor,
    .window_part_box = popup_part_box,
    .window_set_click = awl_window_set_click,
    .window_set_scroll = awl_window_set_scroll,
    .window_set_hover = awl_window_set_hover,
    .window_set_hidden = awl_window_set_hidden,
    .window_set_key = popup_set_key,

    .notif_list = awl_notifications_list,
    .notif_close = awl_notifications_close,
    .notif_invoke = notif_invoke,
    .notif_hold = awl_notifications_hold,
    .notif_send = awl_notifications_send,
    .notif_history = awl_notifications_history,
    .notif_forget = awl_notifications_forget,
    .notif_show = awl_notifications_show,

    .timer_add = timer_add,
    .timer_set = timer_set,
    .timer_remove = timer_remove,

    .grab_start = grab_start,
    .grab_end = grab_end,
    .grab_mark = grab_mark,
    .client_at = client_at,
    .client_focused = client_focused,
    .client_box = client_box,
    .monitor_at = monitor_at,
    .monitor_box = monitor_box,
    .capture = capture,
    .clipboard_set = clipboard_set,
};

/** $AWL_PLUGINS, or libawlplugins.so next to the awl binary */
static int lib_path( char* out, size_t n ) {
    const char* env = getenv( "AWL_PLUGINS" );
    if (env && *env)
        return snprintf( out, n, "%s", env ) < (int)n ? 0 : -1;

    char exe[PATH_MAX];
    ssize_t len = readlink( "/proc/self/exe", exe, sizeof(exe)-1 );
    if (len < 0) return -1;
    exe[len] = 0;
    char* slash = strrchr( exe, '/' );
    if (slash) *slash = 0;
    return snprintf( out, n, "%s/libawlplugins.so", exe ) < (int)n ? 0 : -1;
}

/** Copies the file at path into a memfd, so the loader sees a new file every
 * time: dlopen() hands back the already loaded copy for the same file, and a
 * build overwriting the mapped file in place would crash awl. */
static int memfd_copy( const char* path ) {
    int src = open( path, O_RDONLY | O_CLOEXEC );
    if (src < 0) return -1;
    int dst = memfd_create( "libawlplugins.so", MFD_CLOEXEC );
    if (dst < 0) { close( src ); return -1; }

    char buf[1 << 16];
    ssize_t r;
    while ((r = read( src, buf, sizeof(buf) )) > 0) {
        for (ssize_t off = 0; off < r; ) {
            ssize_t w = write( dst, buf + off, r - off );
            if (w < 0) { r = -1; goto out; }
            off += w;
        }
    }
out:
    close( src );
    if (r < 0) { close( dst ); return -1; }
    return dst;
}

/** The memfd stays open, in ``*out_fd``, until the library is unloaded: dlopen()
 * also hands back an already loaded library of the same name, and a closed
 * one's fd number, i.e. its /proc/PID/fd/N, is the next memfd's. It is
 * /proc/PID, not /proc/self: a debugger reads the library's symbols from the
 * name the loader has, and its own /proc/self is a different process. */
static const awl_plugin_api_t* lib_open( awl_process_t* proc, void** out, int* out_fd ) {
    char path[PATH_MAX], fd_path[64];
    if (lib_path( path, sizeof(path) )) {
        awl_err_printf( "plugins: can't determine the library path\n" );
        return NULL;
    }
    awl_log_printf( "plugins: found the library: %s\n", path );
    int fd = memfd_copy( path );
    if (fd < 0) {
        awl_err_printf( "plugins: can't read %s: %s\n", path, strerror( errno ) );
        return NULL;
    }
    snprintf( fd_path, sizeof(fd_path), "/proc/%d/fd/%d", (int)getpid(), fd );
    void* h = dlopen( fd_path, RTLD_NOW | RTLD_LOCAL );
    if (!h) {
        awl_err_printf( "plugins: %s: %s\n", path, dlerror() );
        close( fd );
        return NULL;
    }

    // ISO C has no cast from object to function pointer
    void* sym = dlsym( h, AWL_PLUGIN_ENTRY );
    awl_plugin_entry_t entry;
    memcpy( &entry, &sym, sizeof(entry) );
    const awl_plugin_api_t* a = entry ? entry( &proc->plugins.host ) : NULL;
    if (!a || a->abi != AWL_PLUGIN_ABI) {
        awl_err_printf( "plugins: %s: %s\n", path, !entry ? "no entry point" :
                 "built against different headers than this awl (rebuild both)" );
        dlclose( h );
        close( fd );
        return NULL;
    }
    awl_log_printf( "plugins: loaded %s (ABI %d)\n", path, a->abi );
    *out = h;
    *out_fd = fd;
    return a;
}

int awl_plugins_load( awl_server_t* srv, int p, awl_dict_t* cfg ) {
    awl_process_t* proc = srv->proc;
    proc->plugins.host = host_template;
    proc->plugins.host.srv = srv;
    proc->plugins.paused = p;
    proc->plugins.host.cfg.s = cfg;
    if (!(proc->plugins.api = lib_open( proc, &proc->plugins.handle, &proc->plugins.handle_fd )))
        return -1;
    awl_log_printf( "plugins: setting up\n" );
    proc->plugins.api->init( proc->plugins.paused );
    proc->plugins.api->session_covered( proc->plugins.covered );
    awl_log_printf( "plugins: set up\n" );
    return 0;
}

/** stops the plugins and removes what they left (:c:func:`plugins_reap`); unloads
 * the library unless a thread of it is still running, which would then
 * crash */
static void stop( awl_server_t* srv, void* h, int fd ) {
    awl_process_t* proc = srv->proc;
    awl_log_printf( "plugins: tearing down\n" );
    int stuck = proc->plugins.api && proc->plugins.api->fini();
    plugins_reap(srv);
    if (stuck) {
        awl_wrn_printf( "plugins: a plugin thread is stuck, keeping its library loaded\n" );
        return;
    }
    if (h) dlclose( h );
    if (fd >= 0) close( fd );
    awl_log_printf( "plugins: torn down, the library is unloaded\n" );
}

int awl_plugins_reload( awl_server_t* srv, void (*detach)( awl_server_t* srv ), void (*attach)( awl_server_t* srv ) ) {
    awl_process_t* proc = srv->proc;
    awl_log_printf( "plugins: reloading\n" );
    void* h = NULL;
    int fd = -1;
    const awl_plugin_api_t* next = lib_open( proc, &h, &fd );

    // nothing may point into the old library past this
    detach( srv );
    if (next) {
        stop( srv, proc->plugins.handle, proc->plugins.handle_fd );
        proc->plugins.handle = h;
        proc->plugins.handle_fd = fd;
        proc->plugins.api = next;
    } else if (proc->plugins.api) {
        awl_wrn_printf( "plugins: no new library, restarting the old one in place\n" );
        proc->plugins.api->fini(); // restart in place; a stuck thread stays stuck either way
        plugins_reap(srv);
        awl_log_printf( "plugins: torn down, the library stays loaded\n" );
    }
    if (proc->plugins.api) {
        awl_log_printf( "plugins: setting up\n" );
        proc->plugins.api->init( proc->plugins.paused );
        proc->plugins.api->session_covered( proc->plugins.covered );
    }
    attach( srv );
    awl_log_printf( "plugins: reload done%s\n", next ? "" : " (the old library)" );
    return next ? 0 : -1;
}

void awl_plugins_unload( awl_server_t *srv ) {
    awl_process_t* proc = srv->proc;
    stop( srv, proc->plugins.handle, proc->plugins.handle_fd );
    proc->plugins.api = NULL;
    proc->plugins.handle = NULL;
    proc->plugins.handle_fd = -1;
    proc->plugins.host.cfg.s = NULL;
}

void awl_plugins_set_paused( awl_process_t* proc, int p ) {
    proc->plugins.paused = p;
    if (proc->plugins.api) proc->plugins.api->set_paused( proc->plugins.paused );
}

void awl_plugins_set_covered( awl_process_t* proc, int c ) {
    proc->plugins.covered = c;
    if (proc->plugins.api) proc->plugins.api->session_covered( proc->plugins.covered );
}

void awl_plugins_notifications_changed( awl_process_t* proc ) {
    if (proc->plugins.api) proc->plugins.api->notifications_changed();
}

void awl_plugins_notification_action( awl_process_t* proc, uint32_t id, const char* key ) {
    if (proc->plugins.api) proc->plugins.api->notification_action( id, key );
}

int awl_plugins_ipc_action( awl_server_t* srv, const char* name, const char* arg ) {
    return srv->proc->plugins.api ? srv->proc->plugins.api->ipc_action( srv, name, arg ) : 0;
}

void awl_plugins_ipc_actions( awl_server_t* srv, void (*add)( const char* name, void* ctx ), void* ctx ) {
    if (srv->proc->plugins.api) srv->proc->plugins.api->ipc_actions( add, ctx );
}

void awl_plugins_redraw( awl_process_t* proc ) {
    if (proc->plugins.api) proc->plugins.api->redraw();
}

void awl_plugins_bar_widgets( awl_process_t* proc, awl_bar_t* bar ) {
    if (proc->plugins.api) proc->plugins.api->bar_widgets( bar );
}

const awl_plugin_api_t* awl_plugins_api( awl_process_t* proc ) {
    return proc->plugins.api;
}
