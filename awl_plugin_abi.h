#pragma once

/**
 * The boundary between awl and ``libawlplugins.so``, the live-reloadable part
 * of awl: the plugin threads (plugins.c, plugins/), the bar widgets
 * (plugins_widgets.c), the desktop file list (plugins_desktop_panel.c;
 * awl_desktop.c only places it), picking and decoding the wallpaper
 * (plugins/wallpaper.c; awl_background.c shows it) and the configuration
 * (plugins_config.c), which fills in :c:type:`awl_config_t` (awl.h) over awl's
 * defaults.
 * awl loads the library with ``dlopen()`` and looks up a single symbol,
 * :c:macro:`AWL_PLUGIN_ENTRY`; everything else goes through two tables, :c:type:`awl_host_t`
 * (awl_host.h) and :c:type:`awl_plugin_api_t` below, so the library has no unresolved
 * references into awl (no ``-rdynamic``).
 *
 * The library still reads awl's structs directly (:c:type:`awl_bar_t`, :c:type:`widget_t`,
 * :c:type:`awl_config_t`, :c:type:`Arg`; all in awl.h), so it has to be built from the same
 * headers as the running awl. :c:type:`Monitor` and :c:type:`Client` are opaque to it, their bodies
 * in awl_core.h, which it can't include: it only hands them back to awl. The entry point refuses a
 * host whose ABI version or struct sizes differ from its own. Bump :c:macro:`AWL_PLUGIN_ABI` whenever either table
 * changes.
 */

#include <stddef.h>
#include <stdint.h>
#include "awl.h"
#include "awl_dict_type.h"
#include "awl_host.h"

/** The version both sides compare; see the top of this file. */
#define AWL_PLUGIN_ABI 70
/** The name of the library's only exported symbol, an :c:type:`awl_plugin_entry_t`. */
#define AWL_PLUGIN_ENTRY "awl_plugin_entry"

/**
 * Every awl function the configuration (plugins_config.c) can bind to a key
 * or button, one ``AWL_ACTION_REGISTER( name )`` each: define
 * AWL_ACTION_REGISTER before expanding the list, undefine it after.
 * The library binds them through wrappers around :c:member:`awl_host_t.actions`,
 * awl_action_<name> (plugins_config.c), which bindings write as
 * :c:macro:`AWL_ACTION() <AWL_ACTION>`.
 */
#define AWL_ACTIONS \
    AWL_ACTION_REGISTER( border_clock_mode ) AWL_ACTION_REGISTER( change_border_width ) \
    AWL_ACTION_REGISTER( change_master_count ) AWL_ACTION_REGISTER( change_opacity ) \
    AWL_ACTION_REGISTER( cycle_layout ) AWL_ACTION_REGISTER( cycle_view ) \
    AWL_ACTION_REGISTER( focus_monitor ) AWL_ACTION_REGISTER( focus_stack ) \
    AWL_ACTION_REGISTER( kill_client ) AWL_ACTION_REGISTER( lock_screen ) \
    AWL_ACTION_REGISTER( maximize ) AWL_ACTION_REGISTER( minimize ) \
    AWL_ACTION_REGISTER( move_resize ) AWL_ACTION_REGISTER( move_stack ) \
    AWL_ACTION_REGISTER( move_to_monitor ) AWL_ACTION_REGISTER( output_profile ) \
    AWL_ACTION_REGISTER( plugin_restart ) AWL_ACTION_REGISTER( quit ) \
    AWL_ACTION_REGISTER( set_layout ) AWL_ACTION_REGISTER( set_master_factor ) \
    AWL_ACTION_REGISTER( spawn ) AWL_ACTION_REGISTER( switch_vt ) AWL_ACTION_REGISTER( tag ) \
    AWL_ACTION_REGISTER( toggle_bar ) AWL_ACTION_REGISTER( toggle_border ) \
    AWL_ACTION_REGISTER( toggle_floating ) AWL_ACTION_REGISTER( toggle_fullscreen ) \
    AWL_ACTION_REGISTER( toggle_idle_inhibit ) AWL_ACTION_REGISTER( toggle_on_top ) \
    AWL_ACTION_REGISTER( toggle_per_tag ) AWL_ACTION_REGISTER( toggle_tag ) \
    AWL_ACTION_REGISTER( toggle_view ) AWL_ACTION_REGISTER( unminimize ) \
    AWL_ACTION_REGISTER( view ) AWL_ACTION_REGISTER( wallpaper ) \
    AWL_ACTION_REGISTER( wallpaper_mode ) AWL_ACTION_REGISTER( change_radius )

#define AWL_ACTION_REGISTER( name ) void (*name)( awl_server_t* srv, const Arg* arg );
/** awl's functions of :c:macro:`AWL_ACTIONS`, one ``void (*name)( awl_server_t*, const Arg* )`` each */
typedef struct awl_actions_t {
    AWL_ACTIONS
} awl_actions_t;
#undef AWL_ACTION_REGISTER

/** awl's layouts' arrange functions, one ``AWL_LAYOUT_REGISTER( name )``
 * each, used like :c:macro:`AWL_ACTIONS`; layouts write them as :c:macro:`AWL_LAYOUT() <AWL_LAYOUT>` */
#define AWL_ARRANGES \
    AWL_LAYOUT_REGISTER( bottom_stack ) AWL_LAYOUT_REGISTER( gapless_grid ) \
    AWL_LAYOUT_REGISTER( monocle ) AWL_LAYOUT_REGISTER( tile )

#define AWL_LAYOUT_REGISTER( name ) void (*name)( awl_server_t* srv, Monitor* m );
/** the functions of :c:macro:`AWL_ARRANGES`, one ``void (*name)( awl_server_t*, Monitor* )`` each */
typedef struct awl_arranges_t {
    AWL_ARRANGES
} awl_arranges_t;
#undef AWL_LAYOUT_REGISTER

/** What the library provides. Main thread only. */
typedef struct awl_plugin_api_t {
    /** :c:macro:`AWL_PLUGIN_ABI` as the library was built */
    uint32_t abi;
    /** makes the config (plugins_config.c's :c:func:`configure`), then starts the
     * plugin threads; before any other call but the entry point */
    void (*init)( int paused );
    /** stops and joins every plugin thread; afterwards no code of the library
     * runs anymore, except through widgets still attached to a bar. Returns
     * nonzero if a thread couldn't be joined (blocked in the kernel, e.g. on
     * a dead mount): it was left running, so the library must stay loaded. */
    int (*fini)( void );
    /** stops/resumes the 1 s polling while no bar is visible */
    void (*set_paused)( int paused );
    /** fills the bar's (empty) widget lists */
    void (*bar_widgets)( awl_bar_t* bar );

    /**
     * The desktop panel (this and the next three; all sizes in device
     * pixels; awl owns the buffer and the scene node, the library what goes
     * in it): changes whenever the panel's contents may have (files,
     * toggles); 0: show nothing. Cheap, called on every redraw request.
     */
    uint64_t (*desktop_version)( void );
    /** lays the panel out in font (:c:member:`Monitor.desktop_font`,
     * else the bar's; never NULL) for the usable
     * area avail_w x avail_h with corner radius r; returns its position in
     * that area and its size (0: none) */
    void (*desktop_measure)( struct fcft_font* font, int avail_w, int avail_h, int r, float scale,
                             int* x, int* y, int* w, int* h );
    /** draws what the last measure laid out into data (premultiplied ARGB,
     * cleared), pix an image of it to draw text into, in the same font */
    void (*desktop_draw)( pixman_image_t* pix, struct fcft_font* font, uint32_t* data, int stride,
                          int w, int h, int r, float scale );
    /** a click on the bare desktop, mods as WLR_MODIFIER_* without the ignored
     * ones; returns whether it was taken */
    int (*desktop_click)( int button, uint32_t mods );

    /** changes the wallpaper (plugins/wallpaper.h); by_timer: the
     * wallpaper timer's change, not the user's; returns at once */
    void (*wallpaper)( WallpaperMode mode, int by_timer );
    /** the newest decoded wallpaper not taken yet, or NULL; the caller owns
     * it. A redraw request announces one. */
    awl_image_t* (*wallpaper_take)( void );
    /** the wallpaper timer's mode changed (the wallpaper_mode action) */
    void (*wallpaper_mode)( WallpaperMode mode );

    /** whether the screen is covered by the locker: from the first frame
     * that shows its surface on every output on, until it unlocks or
     * crashes (awl then stays locked under its blur, but not covered); right
     * after :c:member:`~awl_plugin_api_t.init` too */
    void (*session_covered)( int covered );

    /** fills in c: awl's defaults (:c:member:`awl_host_t.config_defaults`) with
     * plugins_config.c's changes; what it points to stays valid until the
     * library is unloaded */
    void (*config)( awl_config_t* c );

    /** the open notifications (:c:member:`awl_host_t.notif_list`) changed: one
     * came, was replaced or closed. Called once per round of awl's loop
     * however many changed, not while the library sets up: it lists
     * them itself in :c:member:`~awl_plugin_api_t.init`. */
    void (*notifications_changed)( void );
    /** the user chose action key of id, one of awl's own notifications
     * (:c:member:`awl_notif_send_t.actions`); it closed already */
    void (*notification_action)( uint32_t id, const char* key );
    /** org.awl's Action (awl_ipc.h), first: runs the action called name, arg
     * read as it wants it. 1 if it did, 0 if it isn't one of the library's
     * (awl then runs its own of that name, arg an int). Main thread. */
    int (*ipc_action)( awl_server_t* srv, const char* name, const char* arg );
    /** org.awl's List (awl_ipc.h): add( name, ctx ) for each action
     * :c:member:`~awl_plugin_api_t.ipc_action` would run now. Main thread. */
    void (*ipc_actions)( void (*add)( const char* name, void* ctx ), void* ctx );

    /** awl woke for a redraw (:c:member:`awl_host_t.redraw_request`, from any
     * thread): what a thread published may have changed. Main thread,
     * before the bars are drawn; once per wakeup however many asked. */
    void (*redraw)( void );
} awl_plugin_api_t;

/**
 * The type of the library's only exported symbol, :c:macro:`AWL_PLUGIN_ENTRY`.
 * Returns NULL if the library can't run against this host (ABI or struct
 * layout mismatch). The host table must stay valid as long as the library is
 * loaded.
 */
typedef const awl_plugin_api_t* (*awl_plugin_entry_t)( const awl_host_t* host );

