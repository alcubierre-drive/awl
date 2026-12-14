#pragma once

/**
 * awl's host table, :c:type:`awl_host_t`: everything the code outside the awl binary
 * reaches awl through. libawlplugins.so gets it from :c:func:`awl_plugin_entry`
 * (awl_plugin_abi.h) and keeps it as :c:member:`awl_host`; it has no other references
 * into awl. Code built with ``AWL_HOSTED`` is on that side: there
 * awl_log.h's macros go through ``awl_host->log``.
 *
 * Plain C types only (awl's own structs are opaque here). awl fills the table in awl_plugin_host.c; changing it is an
 * ABI change of the plugin library (:c:macro:`AWL_PLUGIN_ABI`).
 */

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <pixman-1/pixman.h>
#include "awl_dict_type.h"
#include "awl_log.h"
#include "awl_opt.h"

#ifdef __cplusplus
extern "C" {
#endif

struct fcft_font;
typedef struct Monitor Monitor;
typedef struct awl_window awl_window_t;
typedef struct awl_window_painter_t awl_window_painter_t;
typedef struct awl_config_t awl_config_t;
/** a timer on awl's event loop (:c:member:`awl_host_t.timer_add`); opaque */
typedef struct awl_timer awl_timer_t;
typedef struct Client Client;
/* the compositor; opaque to the library, which only passes it back */
typedef struct awl_server_t awl_server_t;
typedef struct awl_actions_t awl_actions_t;
typedef struct awl_arranges_t awl_arranges_t;

/** what the plugins' logind thread (plugins/logind.h) listens for, as it
 * tells :c:member:`awl_host_t.logind_state` */
typedef enum awl_logind_flags {
    /** our session's ``Lock`` signal (``loginctl lock-session``) */
    AWL_LOGIND_LOCK = 1,
    /** ``PrepareForSleep``, with a delay inhibitor held, so suspend waits
     * for the lock; only with the config's :c:member:`lock.on_suspend <awl_config_t.lock.on_suspend>` */
    AWL_LOGIND_SLEEP = 2,
} awl_logind_flags_t;

/** what decides whether :c:member:`awl_config_t.on_idle` runs, the
 * action toggle_idle_inhibit's :c:member:`arg->i <Arg.i>` (-1: the next one) */
typedef enum awl_idle_mode {
    /** the idle inhibitors: idle comes unless one is there */
    AWL_IDLE_INHIBITORS = 0,
    /** idle comes despite the inhibitors */
    AWL_IDLE_ALWAYS = 1,
    /** idle never comes, as if an inhibitor were always there */
    AWL_IDLE_NEVER = 2,
    AWL_IDLE_MODES,
} awl_idle_mode_t;

/** a notification's urgency, its hint's values */
typedef enum awl_notif_urgency {
    AWL_NOTIF_LOW = 0,
    AWL_NOTIF_NORMAL = 1,
    AWL_NOTIF_CRITICAL = 2,
} awl_notif_urgency_t;

/** :c:member:`awl_notif_t.flags`, from its hints */
enum awl_notif_flags {
    /** ``transient``: not for a history */
    AWL_NOTIF_TRANSIENT = 1,
    /** ``resident``: an action doesn't close it */
    AWL_NOTIF_RESIDENT = 2,
    /** awl's own (:c:member:`awl_host_t.notif_send`): no D-Bus client replaces or
     * closes it */
    AWL_NOTIF_AWL = 4,
    /** shown again from the history (:c:member:`awl_host_t.notif_show`): its client
     * is done with it, no client replaces or closes it, it has no actions */
    AWL_NOTIF_SHOWN = 8,
    /** awl's own feedback to what the user just did (the volume, the
     * brightness; :c:member:`awl_notif_send_t.flags`): transient, it shows through
     * do-not-disturb and counts for neither the bar's widget nor the menu */
    AWL_NOTIF_OSD = 16,
};

/** why a notification closed, NotificationClosed's reasons */
typedef enum {
    /** its timeout ran out */
    AWL_NOTIF_EXPIRED = 1,
    /** the user dismissed it */
    AWL_NOTIF_DISMISSED = 2,
    /** CloseNotification, or awl closed it */
    AWL_NOTIF_CLOSED = 3,
    /** none of these (evicted, the server stopped) */
    AWL_NOTIF_UNDEFINED = 4,
} awl_notif_reason_t;

/**
 * How a notification looks beyond :c:member:`awl_plugin_config_t.notify`, for awl's
 * own (:c:type:`awl_notif_send_t`); a D-Bus client can't set it, a D-Bus
 * notification looks all as the config says. What is unset (:c:type:`awl_opt_int_t`, all of it zeroed) is
 * the config's, filled in when it is shown.
 */
typedef struct awl_notif_look_t {
    /** the body's lines shown at most, <= 0 any */
    awl_opt_int_t max_lines;
    /** logical pixels: the window's content width, the image's side */
    awl_opt_int_t width, image_size;
    /** text, background, frame (unset: its urgency's colors.notify_*), the
     * progress bar's fill (unset: :c:member:`colors.notify_progress <awl_plugin_colors_t.notify_progress>`, else the frame's) */
    awl_opt_color_t fg, bg, frame, progress;
    /** 0 to 100: a second fill from the left, over the first, in
     * :c:member:`~awl_notif_look_t.over_color` (unset: the library's colors.bad); 0 none */
    int over;
    /** :c:member:`~awl_notif_look_t.over`'s color */
    awl_opt_color_t over_color;
    /** a symbolic image's color (unset: the text's,
     * :c:member:`~awl_notif_look_t.fg`) */
    awl_opt_color_t image;
    /** logical pixels: the frame's width (0: none; unset: the popups',
     * :c:member:`awl_config_t.popup`) */
    awl_opt_int_t frame_width;
} awl_notif_look_t;

/**
 * An open notification as awl's server (awl_notifications.h) keeps it,
 * read only. Every string is set, "" for none, and valid UTF-8 (D-Bus
 * checks), capped in length: the body at 16 KiB, the rest shorter.
 */
typedef struct awl_notif_t {
    /** its id, unique among the open ones; a replacement keeps it */
    uint32_t id;
    /** grows with every change to it, so new != replaced != unchanged */
    uint64_t generation;
    const char *app, *summary;
    /** raw, with the client's markup (plugins/markup.h parses it) */
    const char* body;
    /** the image, the first of these that yields one (the spec's order):
     * image_data if its data isn't NULL, image_path, app_icon (each an
     * absolute path, a file:// URL or an icon name), desktop_entry's Icon */
    struct {
        /** checked: 8 bits, channels 4 if :c:member:`~awl_notif_t.image_data.has_alpha` else 3, 1 to 1024
         * pixels on each side, rows packed (stride w * channels) */
        const uint8_t* data;
        /** see data: its width and height, the bytes from a row to the
         * next, bytes per pixel */
        int w, h, stride, channels;
        /** whether it has alpha */
        bool has_alpha;
    } image_data;
    const char *image_path, *app_icon, *desktop_entry;
    const char* category;
    /** actions[2 * i] the key, actions[2 * i + 1] the label, i < nactions;
     * the key "default" is the click on the notification */
    const char* const* actions;
    /** how many actions (key and label) there are */
    int nactions;
    awl_notif_urgency_t urgency;
    /** the ``value`` hint, 0 to 100 (a progress bar); -1 none */
    int value;
    /** :c:enumerator:`AWL_NOTIF_TRANSIENT`, :c:enumerator:`AWL_NOTIF_RESIDENT`, :c:enumerator:`AWL_NOTIF_AWL`,
     * :c:enumerator:`AWL_NOTIF_SHOWN`, :c:enumerator:`AWL_NOTIF_OSD` */
    unsigned flags;
    /** ms it stays from its last change, 0 until it is dismissed */
    int timeout;
    /** awl's own look for it, all 0 for a D-Bus one */
    awl_notif_look_t look;
} awl_notif_t;

/**
 * A closed notification in the history awl's server keeps (the last 100,
 * newest first): it expired, was dismissed (not by an action) or made room;
 * not one its client closed, nor a transient one. Read only, as
 * :c:type:`awl_notif_t`; the history lives as long as awl, past reloads. It keeps
 * what :c:member:`awl_host_t.notif_show` needs to show it again.
 */
typedef struct awl_notif_past_t {
    /** unique in the history (ids are given out again) */
    uint64_t seq;
    /** the id it had */
    uint32_t id;
    const char *app, *summary;
    awl_notif_urgency_t urgency;
    unsigned flags;
    awl_notif_reason_t reason;
    /** when it closed, seconds since the epoch */
    int64_t closed;
} awl_notif_past_t;

/**
 * A notification awl sends itself (:c:member:`awl_host_t.notif_send`): its app is
 * "awl", it gets the :c:enumerator:`AWL_NOTIF_AWL` flag. Start from AWL_NOTIF_SEND_INIT.
 */
typedef struct awl_notif_send_t {
    /** NULL for ""; the body with markup (plugins/markup.h) */
    const char *summary, *body;
    /** an absolute path, a file:// URL or icon names (";" between them,
     * the first found); NULL none */
    const char* image;
    /** the image as pixels, which come before image (the spec's order)
     * if data isn't NULL; copied. As :c:member:`awl_notif_t.image_data`:
     * 8 bits, channels 4 if has_alpha (straight, not premultiplied) else
     * 3, R first, 1 to 1024 pixels on each side; rows stride bytes apart
     * (at least w * channels). Anything else is refused: no image from
     * it. */
    struct {
        /** the first row's first pixel; NULL none */
        const uint8_t* data;
        /** see data: its width and height, the bytes from a row to the
         * next, bytes per pixel */
        int w, h, stride, channels;
        /** whether it has alpha */
        bool has_alpha;
    } image_data;
    awl_notif_urgency_t urgency;
    /** 0 to 100 (a progress bar); -1 none */
    int value;
    /** :c:enumerator:`AWL_NOTIF_TRANSIENT`, :c:enumerator:`AWL_NOTIF_OSD` (transient too); others are
     * ignored */
    unsigned flags;
    /** ms; 0 until it is dismissed; < 0 the config's for its urgency, as a
     * D-Bus one's (critical: until dismissed) */
    int timeout;
    /** replaces the open one of awl's own with the same tag in place (its
     * id, place and timer's hold stay); NULL none */
    const char* tag;
    /** how it looks beyond the config, which a D-Bus client can't set */
    awl_notif_look_t look;
    /** nactions key, label pairs (2 * nactions strings, copied) as
     * :c:member:`awl_notif_t.actions`; choosing one closes it and
     * fires :c:member:`awl_plugin_api_t.notification_action`; NULL none */
    const char* const* actions;
    int nactions;
} awl_notif_send_t;

#define AWL_NOTIF_SEND_INIT { .urgency = AWL_NOTIF_NORMAL, .value = -1, .timeout = -1 }

/** a box in layout coordinates (logical pixels), as awl's ``struct wlr_box`` */
typedef struct awl_box_t {
    int x, y, w, h;
} awl_box_t;

/**
 * What a pointer grab (:c:member:`awl_host_t.grab_start`) reports, main
 * thread; data is grab_start's. While it holds, the pointer's motion, its
 * presses and releases and the keys pressed go here and nowhere else (no
 * client, no popup, no binding); scrolling is dropped. Any may be NULL.
 */
typedef struct awl_grab_t {
    /** the pointer is at x, y (layout coordinates): once when the grab
     * starts, then whenever it moves */
    void (*motion)( double x, double y, void* data );
    /** button (linux/input-event-codes.h) was pressed or released, with
     * the modifiers mods (``WLR_MODIFIER_*``) held */
    void (*button)( uint32_t button, int pressed, uint32_t mods, void* data );
    /** the key sym (xkbcommon's keysym) was pressed with mods held; returns
     * whether it took it (it goes nowhere else either way) */
    int (*key)( uint32_t sym, uint32_t mods, void* data );
    /** awl ended the grab (the screen locks): it is over, as after
     * :c:member:`~awl_host_t.grab_end`, which this doesn't need */
    void (*cancel)( void* data );
} awl_grab_t;

/**
 * What awl provides to libawlplugins.so, by topic. All functions are
 * main-thread only, except the first group's (:c:member:`~awl_host_t.redraw_request`, :c:member:`~awl_host_t.log`,
 * :c:member:`~awl_host_t.lock_request`, :c:member:`~awl_host_t.logind_state` and :c:member:`~awl_host_t.cfg`'s), which any thread may call.
 */
typedef struct awl_host_t {
    /** :c:macro:`AWL_PLUGIN_ABI` as awl was built */
    uint32_t abi;
    /** :c:member:`~awl_host_t.sizeof_host`, :c:member:`~awl_host_t.sizeof_draw`, :c:member:`~awl_host_t.sizeof_widget` and sizeof_config: the
     * layouts the library compiles against. :c:type:`Monitor` and :c:type:`Client` aren't
     * among them: the library only passes them back to awl, it never reads
     * them (what a bar's widgets need of its monitor is in :c:type:`awl_bar_t`). */
    size_t sizeof_host, sizeof_draw, sizeof_widget, sizeof_config;

    /* ---- any thread ---- */

    /** :c:func:`awl_redraw_request`, called as
     * :c:member:`awl_host->redraw_request( awl_host->srv ) <awl_host_t.redraw_request>`.
     * The calls here that take srv take :c:member:`~awl_host_t.srv`: awl
     * reaches its process' state through it (awl_process.h); it is set
     * before any of the library's threads start and doesn't change. */
    void (*redraw_request)( awl_server_t* srv );
    /** :c:func:`awl_dbg_printf`: the libraries' :c:macro:`awl_err_printf() <awl_err_printf>` & co. (awl_log.h)
     * expand to it */
    void (*log)( awl_loglevel_t loglevel, const char* fmt, ... )
        __attribute__(( format( printf, 2, 3 ) ));
    /** :c:func:`awl_lock_request`: lock the screen (the config's :c:member:`lock.locker <awl_config_t.lock.locker>`),
     * unless it is or is about to be */
    void (*lock_request)( awl_server_t* srv );
    /** :c:func:`awl_lock_logind_state`: what the logind thread listens for now,
     * :c:enum:`awl_logind_flags` or'ed (0 when it stops); awl raises an alert while
     * that's less than it needs */
    void (*logind_state)( awl_server_t* srv, unsigned flags );
    /**
     * config values that can change while awl runs, by name. awl owns the
     * dictionary (``cfg.s``, :c:member:`awl_server_t.cfg_dict`): it lives as long as awl
     * and keeps its entries across reloads.
     *
     * Any thread may use it, plugin threads included (awl_dict.h has the
     * details): every call is atomic on its own, under the dictionary's
     * lock. A thread that needs several calls to see the same dictionary
     * holds the lock across them, with :c:macro:`AWL_HOST_CFG_LOCK` and
     * :c:macro:`AWL_HOST_CFG_UNLOCK`: a read-modify-write, an iteration, and any use
     * of a string or owned pointer it got, which another thread could free
     * by overwriting or deleting the entry. Numbers and plain pointers are
     * copied out and need no lock. The lock is recursive. Hold it briefly
     * and never wait for anything under it: awl's main thread takes it too.
     *
     * A value must not point into
     * the library, which may be unloaded while the entry stays: a string is
     * copied, but a pointer, an owned pointer and its free function must be
     * awl's, libc's or heap memory (``AWL_DICT_OWNED( p, free )``). The
     * ``AWL_HOST_CFG_*`` macros below go through this.
     */
    awl_dict_c cfg;

    /* ---- drawing ---- */

    /** :c:func:`awl_draw_text`, text in font into pix, e.g. a bar widget's :c:member:`draw() <widget_t.draw>`
     * with its pix and its bar's font */
    int (*text)( pixman_image_t* pix, struct fcft_font* font, int x, int y, unsigned int w,
                 unsigned int h, unsigned int lpad, const char* text, pixman_color_t fg,
                 pixman_color_t bg );
    /** :c:func:`awl_draw_text_over`, text in fg (0xRRGGBBAA) over what is in pix,
     * e.g. in a painter's paint(); cut with an ellipsis at w */
    int (*text_over)( pixman_image_t* pix, struct fcft_font* font, int x, int y, unsigned int w,
                      unsigned int h, const char* text, uint32_t fg );
    /** :c:func:`awl_draw_text_width` */
    unsigned int (*text_width)( struct fcft_font* font, const char* text );
    /** :c:func:`awl_font_style`: font (e.g. a painter's) in bold and/or italic,
     * :c:macro:`AWL_FONT_BOLD`, :c:macro:`AWL_FONT_ITALIC`; font itself if that doesn't load.
     * Give it back with :c:member:`font_release() <awl_host_t.font_release>`. */
    struct fcft_font* (*font_style)( awl_server_t* srv, struct fcft_font* font, int style );
    /** :c:func:`awl_font_release` */
    void (*font_release)( awl_server_t* srv, struct fcft_font* font );

    /* ---- awl's state and actions ---- */

    /** the compositor, which the functions here take first, as do actions
     * (:c:type:`awl_actions_t`) and arranges; the library only passes it
     * back. Main thread only, like everything that takes it. */
    awl_server_t* srv;

    /** :c:func:`config_defaults`: fills in c with awl's defaults
     * (awl_config_defaults.h), which plugins_config.c changes; they point into awl, so they stay
     * valid */
    void (*config_defaults)( awl_config_t* c );
    /** what plugins_config.c binds keys and buttons to */
    const awl_actions_t* actions;
    /** what the config's layouts arrange with */
    const awl_arranges_t* arranges;
    /** :c:func:`focus_client` */
    void (*focus_client)( awl_server_t* srv, Client* c, int lift );
    /** :c:func:`client_set_visible`: shows c, or minimizes it, and arranges its
     * monitor */
    void (*client_set_visible)( awl_server_t* srv, Client* c, int visible );
    /** :c:func:`arrange` */
    void (*arrange)( awl_server_t* srv, Monitor* m );
    /** :c:func:`monitor_named`: the monitor of the output named name, NULL if none */
    Monitor* (*monitor_named)( awl_server_t* srv, const char* name );
    /** the selected monitor (:c:member:`awl_outputs_t.sel_mon`), NULL if there is none */
    Monitor* (*monitor_selected)( awl_server_t* srv );
    /** m's output scale (what its popups are drawn at), 1 for NULL */
    float (*monitor_scale)( Monitor* m );
    /** :c:func:`idle_mode_get`: what decides whether idle comes (the
     * action toggle_idle_inhibit) */
    awl_idle_mode_t (*idle_mode)( awl_server_t* srv );

    /* ---- popups (awl_window.h), NULL windows are fine everywhere ---- */

    /** :c:func:`popup_create`: a hidden, empty popup, NULL before awl is set up.
     * The library destroys what it made before it is unloaded (its fini);
     * awl removes what it left then, with a warning */
    awl_window_t* (*window_create)( awl_server_t* srv );
    /** :c:func:`popup_destroy` */
    void (*window_destroy)( awl_server_t* srv, awl_window_t* win );
    /** :c:func:`popup_set_menu_style`: the window looks like a menu,
     * :c:type:`awl_colors_t`'s menu_* and :c:member:`awl_popup_config_t.menu`, from now on */
    void (*window_set_menu_style)( awl_server_t* srv, awl_window_t* win );
    /** :c:func:`popup_set_persistent`: the window stays until it is hidden (a
     * notification): a press elsewhere and other popups shown leave it,
     * showing it closes no menu, and it is above the other popups, over
     * fullscreen clients too if :c:member:`awl_config_t.popup`'s persistent_overlay;
     * out of sight while the screen is locked, back after. 0: an ordinary
     * popup again. */
    void (*window_set_persistent)( awl_server_t* srv, awl_window_t* win, int persistent );
    /** :c:func:`popup_set_colors`: the window's own background, text and border
     * colors (0xRRGGBBAA; a painter's content is its own), 0 for the
     * popups' (:c:member:`awl_config_t.popup`) */
    void (*window_set_colors)( awl_server_t* srv, awl_window_t* win, uint32_t bg, uint32_t fg, uint32_t border );
    /** :c:func:`popup_set_border_width`: the window's own border width, logical
     * pixels (0: none), < 0 for the popups' (:c:member:`awl_config_t.popup`) */
    void (*window_set_border_width)( awl_server_t* srv, awl_window_t* win, int width );
    /** :c:func:`popup_room`: the room the window has on m at a spot
     * (:c:member:`~awl_host_t.window_show_at`): m's window area less the window's margins, layout
     * coordinates */
    void (*window_room)( awl_server_t* srv, awl_window_t* win, Monitor* m, int* x, int* y, int* w, int* h );
    /** :c:func:`popup_box`: where the window was last placed, layout coordinates
     * and logical size, its frame included; returns whether it is visible */
    int (*window_box)( awl_server_t* srv, awl_window_t* win, int* x, int* y, int* w, int* h );
    /** :c:func:`awl_window_set_text`: rows separated by '\n', columns by '\t';
     * a shown window follows at once */
    void (*window_set_text)( awl_server_t* srv, awl_window_t* win, const char* text );
    /** :c:func:`awl_window_set_painter`: the window draws itself with painter
     * (awl.h; copied, with data) instead of its text, NULL for
     * the text again. Its parts stand in for the cells: clicks and scrolls
     * get the part as row, column 0. */
    void (*window_set_painter)( awl_server_t* srv, awl_window_t* win, const awl_window_painter_t* painter, void* data );
    /** :c:func:`awl_window_redraw`: what the painter draws changed */
    void (*window_redraw)( awl_server_t* srv, awl_window_t* win );
    /** :c:func:`popup_show`: shows the window for a bar widget on m, centered on
     * center_x (logical pixels from m's left edge), on the bar's side; one
     * that isn't a menu closes the menus open */
    void (*window_show)( awl_server_t* srv, awl_window_t* win, Monitor* m, int center_x );
    /** :c:func:`popup_show_beside`: shows the window on m beside the box x, y, w, h
     * (layout coordinates, logical size), a row of another window: a
     * submenu beside its menu, on the right unless left, else where it fits */
    void (*window_show_beside)( awl_server_t* srv, awl_window_t* win, Monitor* m, int x, int y, int w, int h, int left );
    /** :c:func:`popup_show_at`: shows the window on m at a spot of its window
     * area, an AWL_WINDOW_AT_* (awl.h; the margin away from its edges),
     * moved by dx, dy logical pixels (the strips: over the bar, or along an edge);
     * one that isn't a menu closes the menus open */
    void (*window_show_at)( awl_server_t* srv, awl_window_t* win, Monitor* m, int at, int dx, int dy );
    /** :c:func:`popup_hide` */
    void (*window_hide)( awl_server_t* srv, awl_window_t* win );
    /** :c:func:`awl_window_monitor`: where the window is shown, NULL while hidden
     * (awl also hides it, on a press elsewhere unless it is persistent, or
     * with its monitor) */
    Monitor* (*window_monitor)( const awl_window_t* win );
    /** :c:func:`popup_part_box`: where part of the window's painter is, layout
     * coordinates and logical size; 0 if it is not shown */
    int (*window_part_box)( awl_window_t* win, int part, int* x, int* y, int* w, int* h );
    /** :c:func:`awl_window_set_click`: the window takes the pointer, presses go to
     * click (row, col: the cell, -1 off the text; button a BTN_*) */
    void (*window_set_click)( awl_server_t* srv, awl_window_t* win,
            void (*click)( awl_window_t* win, int row, int col, uint32_t button, void* data ), void* data );
    /** :c:func:`awl_window_set_scroll`: the window takes the pointer, scrolling
     * goes to scroll (row, col as for :c:member:`~awl_host_t.window_set_click`; orientation a
     * WL_POINTER_AXIS_*, 0 vertical; delta positive down or right;
     * value120 a wheel's in 120ths of a notch, 0 for a touchpad's). Like
     * :c:member:`~awl_host_t.window_set_click`, a window with either callback takes all of the
     * pointer: presses and scrolling its callbacks don't take are dropped. */
    void (*window_set_scroll)( awl_server_t* srv, awl_window_t* win,
            void (*scroll)( awl_window_t* win, int row, int col, uint32_t orientation,
                            double delta, int32_t value120, void* data ), void* data );
    /** :c:func:`awl_window_set_hover`: hover( win, row, inside, data ) whenever
     * the row under the pointer changes (-1: none) or it comes onto the
     * window or leaves it (inside); needs :c:member:`~awl_host_t.window_set_click`'s callback */
    void (*window_set_hover)( awl_window_t* win,
            void (*hover)( awl_window_t* win, int row, int inside, void* data ), void* data );
    /** :c:func:`awl_window_set_hidden`: hidden( win, data ) whenever the window
     * is hidden, by :c:member:`~awl_host_t.window_hide` or by awl (a press elsewhere, its monitor
     * going away; not a persistent one out of sight while the screen is
     * locked); NULL: no more */
    void (*window_set_hidden)( awl_window_t* win, void (*hidden)( awl_window_t* win, void* data ), void* data );
    /** :c:func:`popup_set_key`: while shown, the window has the keyboard (the
     * newest such one): every key pressed, and repeated while held, goes to
     * key( win, sym, utf8, mods, data ) before awl's bindings, which get
     * what it doesn't take (it returns 0); no client gets any, none has the
     * focus meanwhile. sym an XKB_KEY_*, utf8 what the key types ("" for
     * nothing, a control character), mods WLR_MODIFIER_*'s. Locking the
     * screen hides it. NULL: no more. */
    void (*window_set_key)( awl_server_t* srv, awl_window_t* win,
            int (*key)( awl_window_t* win, uint32_t sym, const char* utf8, uint32_t mods, void* data ),
            void* data );

    /* ---- notifications (awl_notifications.h) ---- */

    /** the open notifications into out, newest first, at most max; returns
     * how many there are. They stay valid until the library returns to
     * awl's loop or calls :c:member:`~awl_host_t.notif_close` or :c:member:`~awl_host_t.notif_invoke`. */
    int (*notif_list)( awl_server_t* srv, const awl_notif_t** out, int max );
    /** closes notification id, if it is open, for reason (the user's
     * dismissal: :c:enumerator:`AWL_NOTIF_DISMISSED`) */
    void (*notif_close)( awl_server_t* srv, uint32_t id, awl_notif_reason_t reason );
    /** the user chose action key of notification id: ActionInvoked, after
     * ActivationToken with a new xdg-activation token of awl's, which the
     * client may focus a window with (:c:func:`activation_token`; or only make it
     * urgent: :c:member:`awl_config_t.notifications.activate_urgent`); then it closes,
     * unless it is resident */
    void (*notif_invoke)( awl_server_t* srv, uint32_t id, const char* key );
    /** held: id doesn't expire (the pointer is over it); released, its
     * timeout starts over */
    void (*notif_hold)( awl_server_t* srv, uint32_t id, int held );
    /** sends n (copied) as awl's own notification, past D-Bus: it comes
     * whether or not a client could reach the server; returns its id, 0 if
     * it couldn't (out of memory, the server not started) */
    uint32_t (*notif_send)( awl_server_t* srv, const awl_notif_send_t* n );
    /** the history into out, newest first, at most max; returns how many
     * there are. Valid as :c:member:`~awl_host_t.notif_list`'s, and until :c:member:`~awl_host_t.notif_forget`. A change
     * fires :c:member:`awl_plugin_api_t.notifications_changed` too. */
    int (*notif_history)( awl_server_t* srv, const awl_notif_past_t** out, int max );
    /** drops entry seq from the history, 0: all of it */
    void (*notif_forget)( awl_server_t* srv, uint64_t seq );
    /** opens history entry seq again, out of the history, as a new
     * notification (:c:enumerator:`AWL_NOTIF_SHOWN`, without actions, its timeout from the
     * start); returns its id, 0 if there is no such entry */
    uint32_t (*notif_show)( awl_server_t* srv, uint64_t seq );

    /* ---- timers on awl's main loop ---- */

    /** a timer calling fn( data ), unarmed; NULL before
     * setup(). Like the popups, the library removes its timers before it is
     * unloaded; awl removes what it left then, with a warning */
    awl_timer_t* (*timer_add)( awl_server_t* srv, void (*fn)( void* data ), void* data );
    /** fn in ms milliseconds, instead of when it was due; 0
     * disarms it */
    void (*timer_set)( awl_timer_t* t, int ms );
    /** NULL is fine */
    void (*timer_remove)( awl_timer_t* t );

    /* ---- screenshots (awl_capture.h) ---- */

    /** :c:func:`grab_start`: takes the pointer and the keyboard for grab
     * (:c:type:`awl_grab_t`, copied) with the cursor image cursor (an xcursor
     * name, NULL ``crosshair``). Returns 0 if it can't: the screen is locked,
     * another grab holds, a window is being moved or resized. The library
     * ends its grab before it is unloaded; awl ends what it left then, with
     * a warning. */
    int (*grab_start)( awl_server_t* srv, const awl_grab_t* grab, void* data, const char* cursor );
    /** :c:func:`grab_end`: ends the grab and takes its mark down; nothing if
     * none holds */
    void (*grab_end)( awl_server_t* srv );
    /** :c:func:`grab_mark`: while a grab holds, shades everything but box
     * in dim and frames it in frame (0xRRGGBBAA each), frame_width logical
     * pixels outside it; a box without size shades everything, NULL takes
     * it down */
    void (*grab_mark)( awl_server_t* srv, const awl_box_t* box, uint32_t dim, uint32_t frame,
                       int frame_width );
    /** the client at x, y (layout coordinates), topmost, NULL if none:
     * only a client's window, not a layer surface or awl's own */
    Client* (*client_at)( awl_server_t* srv, double x, double y );
    /** the focused client, NULL if none */
    Client* (*client_focused)( awl_server_t* srv );
    /** c's box, with its border if border; 0 (box unchanged) for NULL */
    int (*client_box)( awl_server_t* srv, Client* c, int border, awl_box_t* box );
    /** the monitor at x, y (layout coordinates), NULL if none */
    Monitor* (*monitor_at)( awl_server_t* srv, double x, double y );
    /** m's box, NULL's every monitor's together; 0 (box unchanged) if
     * there is none */
    int (*monitor_box)( awl_server_t* srv, Monitor* m, awl_box_t* box );
    /** :c:func:`capture`: what box (layout coordinates) shows, rendered
     * again for it (a grab's mark isn't in it), at scale (device pixels per
     * logical one; <= 0: the highest of the monitors it covers), as a
     * premultiplied a8r8g8b8 image the caller owns
     * (``pixman_image_unref()``); what no monitor covers is transparent.
     * NULL if it covers none or can't be rendered. Takes as long as a frame
     * of each monitor it covers, on the main thread. */
    pixman_image_t* (*capture)( awl_server_t* srv, const awl_box_t* box, float scale );
    /** :c:func:`clipboard_set`: makes len bytes of data (copied) the
     * clipboard's, offered as mime (e.g. ``image/png``); they stay until
     * someone else's copy replaces them. Returns 0 on failure. */
    int (*clipboard_set)( awl_server_t* srv, const char* mime, const void* data, size_t len );
} awl_host_t;

/** :c:member:`awl_host_t.cfg`'s key of :c:member:`awl_plugin_config_t.unsafe_ipc`,
 * a number the library sets on each load; missing or no number: off. Never
 * to be loaded from a file or set from outside awl (plugins/persistent.h,
 * the IPC): whoever sets it may run anything */
#define AWL_UNSAFE_IPC_KEY "unsafe_ipc"
/** :c:func:`awl_dict_get` on :c:member:`awl_host_t.cfg`; valptr is an ``awl_dict_val_t*`` */
#define AWL_HOST_CFG_GET( host, key, valptr ) \
    (host)->cfg.s_get( (host)->cfg.s, (key), (valptr) )
/** :c:func:`awl_dict_set` on :c:member:`awl_host_t.cfg`; val is an :c:type:`awl_dict_val_t`, e.g.
 * ``AWL_DICT_STR( "x" )`` */
#define AWL_HOST_CFG_SET( host, key, val ) \
    (host)->cfg.s_set( (host)->cfg.s, (key), &(val) )
/** :c:func:`awl_dict_del` on :c:member:`awl_host_t.cfg` */
#define AWL_HOST_CFG_DEL( host, key ) \
    (host)->cfg.s_del( (host)->cfg.s, (key) )
/** :c:func:`awl_dict_strdup` on :c:member:`awl_host_t.cfg`: key's string, the caller's to free */
#define AWL_HOST_CFG_STRDUP( host, key ) \
    (host)->cfg.s_strdup( (host)->cfg.s, (key) )
/** :c:func:`awl_dict_strncpy` on :c:member:`awl_host_t.cfg`: key's string into out, n bytes */
#define AWL_HOST_CFG_STRNCPY( host, key, out, n ) \
    (host)->cfg.s_strncpy( (host)->cfg.s, (key), (out), (n) )
/** :c:func:`awl_dict_lock` on :c:member:`awl_host_t.cfg`, e.g. around getting a string and
 * using it, where a copy (:c:macro:`AWL_HOST_CFG_STRNCPY`) won't do::
 *
 *     :c:type:`awl_dict_val_t` v;
 *     AWL_HOST_CFG_LOCK( awl_host );
 *     if (AWL_HOST_CFG_GET( awl_host, "name", &v ) == AWL_DICT_OK &&
 *         v.kind == AWL_DICT_KIND_STR)
 *         use( v.str );
 *     AWL_HOST_CFG_UNLOCK( awl_host );
 */
#define AWL_HOST_CFG_LOCK( host ) \
    (host)->cfg.s_lock( (host)->cfg.s )
/** :c:func:`awl_dict_unlock` on :c:member:`awl_host_t.cfg` */
#define AWL_HOST_CFG_UNLOCK( host ) \
    (host)->cfg.s_unlock( (host)->cfg.s )

#ifdef AWL_HOSTED
/** awl, as this library sees it: set by :c:func:`awl_plugin_entry` (plugins.c)
 * before anything else runs */
extern const awl_host_t* awl_host;
#endif

#ifdef __cplusplus
}
#endif
