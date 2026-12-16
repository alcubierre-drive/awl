#pragma once

/**
 * awl's on-screen displays (:c:member:`awl_plugin_config_t.osd`): the volume,
 * the brightness, the wallpaper, do-not-disturb, the idle mode, the platform
 * profile and any text. All of them are one notification, a new one replacing
 * the last, at :c:member:`osd.at <awl_plugin_config_t.osd.at>`; it stays
 * :c:member:`osd.timeout <awl_plugin_config_t.osd.timeout>` after the last.
 * Main thread.
 *
 * The volume and the brightness show as a bar beside an icon. The daemons
 * answer on their own threads, which wake awl for a redraw
 * (:c:func:`awl_osd_redraw`): for a while after a change is asked for, what the
 * value changes to goes out then, and if it doesn't change (at its limit, say)
 * it goes out as it is after a moment. The brightness doesn't wait: its daemon
 * can be slow, so the value an ask should come to goes out at once, and is
 * corrected when all asks are answered. A change that wasn't asked for goes out
 * by its cause, with it as the summary and the bar in
 * :c:member:`colors.osd_unasked <awl_plugin_colors_t.osd_unasked>`: the
 * daemon's automatic brightness, an ``Update()`` or another client's
 * ``Adjust()`` (the daemon's ``LastSource``), another output or port; not a
 * mixer's change, nor a (re)connection's. The daemon's automatic brightness
 * switching off brings the brightness as it stays, the bar in
 * :c:member:`colors.bad <awl_plugin_colors_t.bad>`.
 * :c:enumerator:`AWL_NOTIF_OSD`: through do-not-disturb, not in the history,
 * the menu or the bar widget's counts.
 *
 * Another thread never calls in here: it keeps its state in an atomic and
 * requests a redraw, and :c:func:`awl_osd_redraw` sends what changed, as for
 * the platform profile (plugins/pprofile.h).
 */

#include "awl_host.h"

#include "handles.h"

/** the OSD's state, with the timer for a value that doesn't change; p is
 * the root, whose daemons it reads; NULL if out of memory. Every function
 * below takes NULL as a no-op. */
awl_osd_t* awl_osd_start( awl_plugin_data_t* p );
/** gives it back (the plugin library's fini) */
void awl_osd_stop( awl_osd_t* o );
/** the volume, or a mute, was just asked to change */
void awl_osd_volume( awl_osd_t* o );
/** the brightness was just asked to change by delta (1 is all of it,
 * :c:func:`backlight_adjust`): shows what that should come to right away,
 * and once the daemon has answered all such asks, what it came to if that
 * looks different. Without a value to start from, it waits for the daemon
 * as the volume does. */
void awl_osd_brightness( awl_osd_t* o, float delta );
/** the automatic brightness was just switched on or off without an OSD
 * (:c:func:`awl_backlight_toggle`): for a while (as long as an ask's answer
 * is waited for), neither its switching off nor a brightness change nobody
 * asked for (its ``Update()``) goes out */
void awl_osd_brightness_hush( awl_osd_t* o );
/** :c:member:`awl_plugin_api_t.redraw`: sends what changed in answer to the asks,
 * corrects the brightness's guess, and sends a change nobody here asked for
 * by its cause */
void awl_osd_redraw( awl_osd_t* o );

/* The others: no watch, their changes are events. */

/** the wallpaper's now: "i/N · mode" (the timer's mode, "(off)" without a
 * timer) above its position in the folder as a bar,
 * :c:member:`osd.wallpaper_icon <awl_plugin_config_t.osd.wallpaper_icon>`
 * beside it; the mode alone while a change is under way */
void awl_osd_wallpaper( awl_osd_t* o );
/** a wallpaper change was just asked for: :c:func:`awl_osd_wallpaper` follows once
 * the image it ends on is taken */
void awl_osd_wallpaper_ask( awl_osd_t* o );
/** awl took a wallpaper (:c:member:`awl_plugin_api_t.wallpaper_take`): shows it if a
 * change was asked for and all asked for are done */
void awl_osd_wallpaper_taken( awl_osd_t* o );
/** text alone, centered, icon beside it (NULL, "": none; if dim and
 * symbolic, in :c:member:`colors.popup_dim <awl_colors_t.popup_dim>`) */
void awl_osd_text( awl_osd_t* o, const char* text, const char* icon, int dim );
/** do-not-disturb was turned on or off (:c:func:`awl_notify_set_dnd`): "Do not
 * disturb" or "Notifications enabled" alone, centered, notify's bell_icon_dnd
 * or bell_icon beside it. It shows through do-not-disturb, as every OSD. */
void awl_osd_dnd( awl_osd_t* o, int on );
/** the :c:enum:`awl_idle_mode` changed (:c:func:`awl_idle_inhibit_toggle`):
 * "Idle inhibit on", "Idle inhibit off" or "Idle off" alone, centered,
 * :c:member:`osd.idle_icons <awl_plugin_config_t.osd.idle_icons>`' icon of the mode beside it */
void awl_osd_idle_inhibit( awl_osd_t* o, awl_idle_mode_t mode );
