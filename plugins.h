#pragma once

/** Internal to ``libawlplugins.so``; awl itself only sees awl_plugin_abi.h. */

#include "awl_plugin_abi.h"
#include "plugins/handles.h"

#include "plugins/ipaddr.h"
#include "plugins/stats.h"
#include "plugins/temp.h"
#include "plugins/bat.h"
#include "plugins/backlight.h"
#include "plugins/date.h"
#include "plugins/pulsetest.h"
#include "plugins/poller.h"
#include "plugins/loop.h"
#include "plugins/wallpaper.h"
#include "plugins/sni.h"

#include "plugins/colors.h"

/** the widgets the bar can show right of the task bar,
 * :c:member:`awl_plugin_config_t.widgets` */
enum awl_widget_kind {
    /** the time, a seconds meter; hover: the calendar */
    AwlWidgetClock,
    /** the status notifier items (plugins/sni.h) */
    AwlWidgetTray,
    /** the default sink's volume (plugins/pulsetest.h) */
    AwlWidgetVolume,
    /** graphs of CPU, I/O, memory and swap; hover: the system monitor
     * (plugins/sysmon.h) */
    AwlWidgetStats,
    /** the temperatures; hover: the system monitor */
    AwlWidgetTemperature,
    /** a Thunderbolt dock, AC or battery; hover: the battery popup
     * (plugins/batpopup.h) */
    AwlWidgetDock,
    /** the battery's charge; hover: the battery popup */
    AwlWidgetBattery,
    /** the address; hover: all of them */
    AwlWidgetNetwork,
    /** the backlight daemon's state */
    AwlWidgetBacklight,
    /** a bell, a dot while any are open; left: do-not-disturb, right: the
     * menu, middle: dismiss all; hover: how many are unread */
    AwlWidgetNotifications,
};

/** :c:member:`awl_plugin_config_t.colors`: the colors only the plugins draw with,
 * 0xRRGGBBAA (awl's are :c:type:`awl_colors_t`, awl.h, whose popup_* the plugins'
 * popups use too). The optional ones (:c:type:`awl_opt_color_t`) say what they
 * are unset; :c:func:`awl_plugin_config_fill_defaults` fills that in. */
typedef struct awl_plugin_colors_t {
    /** the bar: the layout symbol's, the clock's and the status widgets'
     * background and text */
    uint32_t bar_bg, bar_fg;
    /** the tags: tag_bg, and over it in this order (its alpha says how
     * much) :c:member:`~awl_plugin_colors_t.tag_occupied`, :c:member:`~awl_plugin_colors_t.tag_urgent`, :c:member:`~awl_plugin_colors_t.tag_selected` */
    uint32_t tag_bg, tag_occupied, tag_urgent, tag_selected;
    /** the selected monitor's mark under the first tag; the frame around a
     * per-tag layout's symbol */
    uint32_t sel_mon, per_tag;
    /** the task bar's windows (shown, focused, urgent, minimized) and
     * their titles */
    uint32_t win_bg, win_focused, win_urgent, win_minimized, win_fg;
    /** the clock's seconds */
    uint32_t clock_meter;
    /** the graphs: their background, the CPU's, I/O's, memory's, swap's */
    uint32_t stats_bg, cpu, io, mem, swap;
    /** the volume's, network's, backlight's and notifications' states */
    uint32_t good, warning, bad;
    /** the temperature's color, 0 to 1 over :c:type:`awl_plugin_config_t`'s
     * temperature range */
    awl_colormap_t temperature;
    /** the battery's color by its charge, 0 to 1: running on it, and
     * charging */
    awl_colormap_t battery, battery_charging;
    /** the tray widget's background */
    uint32_t tray_bg;
    /** the clock's calendar: today's date, the selected day's background */
    uint32_t calendar_today, calendar_selected;
    /** the launcher (plugins/launcher.h): the characters the query
     * matched, unset: popup_fg; the description (GenericName), unset:
     * popup_dim; the prompt, unset: launcher_dim; the query and the cursor,
     * unset: popup_fg */
    awl_opt_color_t launcher_match, launcher_dim, launcher_prompt, launcher_query;
    /** the notifications' windows (plugins/notify.h) by urgency: text,
     * background and frame, each unset: the popups' */
    awl_opt_color_t notify_low_fg, notify_low_bg, notify_low_frame,
                    notify_normal_fg, notify_normal_bg, notify_normal_frame,
                    notify_critical_fg, notify_critical_bg, notify_critical_frame;
    /** the bar of a notification with a value, its filled part; unset: its
     * frame's, which only the notification knows, so it stays unset here */
    awl_opt_color_t notify_progress;
    /** the OSD's bar (plugins/osd.h); unset: :c:member:`~awl_plugin_colors_t.notify_progress`, else
     * :c:member:`~awl_plugin_colors_t.notify_low_fg` (the OSD's urgency's text) */
    awl_opt_color_t osd_progress;
    /** the OSD's bar for a change awl didn't ask for, in place of
     * :c:member:`~awl_plugin_colors_t.osd_progress` */
    uint32_t osd_unasked;
    /** the desktop file list (awl_desktop.h): its background, the names of
     * files, folders and broken links */
    uint32_t desktop_bg, desktop_file, desktop_dir, desktop_broken;
    /** a screenshot's choice with the pointer (plugins/screenshot.h): the
     * shade over all but what it would take, the frame around that */
    uint32_t screenshot_shade, screenshot_frame;
} awl_plugin_colors_t;

/** the bar's colors of :c:type:`awl_plugin_colors_t`, which
 * :c:member:`awl_plugin_data_t.colors` has as pixman's */
#define AWL_BAR_COLORS( X ) \
    X( bar_bg ) X( bar_fg ) X( tag_bg ) X( tag_occupied ) X( tag_urgent ) X( tag_selected ) X( sel_mon ) \
    X( per_tag ) X( win_bg ) X( win_focused ) X( win_urgent ) X( win_minimized ) X( win_fg ) \
    X( clock_meter ) X( stats_bg ) X( cpu ) X( io ) X( mem ) X( swap ) X( good ) X( warning ) X( bad )

#define AWL_BAR_COLOR_PIXMAN( name ) pixman_color_t name;

/** how many time zones the calendar shows at most
 * (:c:member:`awl_plugin_config_t.calendar`'s zones); -D to change */
#ifndef AWL_PLUGINS_MAX_N_ZONES
#define AWL_PLUGINS_MAX_N_ZONES 4
#endif

/**
 * What only the plugin library reads of the configuration: its defaults
 * (plugins_config_defaults.h) with plugins_config.c's changes, next to
 * :c:type:`awl_config_t` (awl.h), which awl reads (the tray's, the popups' and the
 * desktop file list's look are there). Colors are 0xRRGGBBAA, sizes
 * logical pixels. Main thread.
 */
typedef struct awl_plugin_config_t {
    /** the bar's widgets right of the task bar, AwlWidget*, from the right
     * edge in; set with :c:macro:`SETLIST() <SETLIST>` */
    struct { const int* v; size_t n; } widgets;
    /** the widgets' padding on either side of each of their cells
     * (:c:macro:`AWL_PADDING_DEFAULT`, almost all of them), in the bar font's heights */
    float widgets_padding;
    /** the library's colors; awl's are :c:member:`awl_config_t.colors` */
    awl_plugin_colors_t colors;
    /** whether org.awl's Action (:c:member:`awl_config_t.ipc`) runs spawn
     * (any shell command, for anyone on the session bus) and plugin_restart
     * (whatever library is on disk); awl reads it as
     * :c:macro:`AWL_UNSAFE_IPC_KEY`. While on, the bar marks it right of the
     * layout symbol, colors.bad mixed with colors.warning */
    bool unsafe_ipc;
    /** the temperature's range, °C, over which its colors go (colors'
     * temperature): of the CPU package sensor (coretemp), else of ACPI's
     * thermal_zone0 */
    struct {
        struct { float min, max; } core_temp, thermal_zone;
    } temperature;
    struct {
        /** the battery's and the AC adapter's sysfs directories, with a
         * trailing '/' */
        const char* dir, * ac_dir;
        /** the charge in percent below which the battery is low (the
         * icons' battery_low; its colors are :c:type:`awl_plugin_colors_t`'s
         * battery) */
        float low;
        /** the dock widget's icons from the icon theme, as
         * :c:member:`awl_plugin_config_t.notify`'s bell_icon: what the machine sits
         * on (laptop, docked) and what it runs on (ac, battery, and
         * battery_low below low). In ac's, battery's and
         * battery_low's, "%d" is the charge down to its ten, 0 to 100
         * (Adwaita's battery-level-N icons). NULL, "" or none found: the
         * glyph (💻, 🖥️, ⚡, 🔋, 🪫). */
        struct { const char* laptop, * docked, * ac, * battery, * battery_low; } icons;
        /** what the popup's buttons and a wheel notch over its rows change
         * a charge threshold by, percent (plugins/batpopup.h) */
        int threshold_step;
    } battery;
    /** the volume (PulseAudio's default sink) */
    struct {
        /** what the volume goes up to at most, 1 is 100% (above 100% the
         * widget's number is in colors.bad) */
        float max;
        /** a sink to mute on its own (the speakermute action), e.g. the
         * built-in speaker's while headphones play on another
         * (``pactl list short sinks`` names them); the widget's speaker is in
         * colors.bad while it is muted, even with the default sink muted
         * (whose mute is colors.warning, all of the widget otherwise).
         * NULL or "": none. */
        const char* speaker;
        /** what a click on the widget runs, an argv (NULL terminated);
         * NULL: nothing */
        const char* const* mixer;
    } volume;
    /** the clock's calendar (plugins/calpopup.h) */
    struct {
        /** what its button runs, an argv (NULL terminated); the button
         * shows while the calendar has events (Evolution's data server
         * answers). NULL: no button. */
        const char* const* app;
        /** the button's text, NULL: app[0] */
        const char* app_label;
        /** other time zones, a row each above the month: the label (id)
         * left, the zone's time right. zone is an IANA identifier
         * (``Europe/Berlin``, as g_time_zone_new_identifier() takes it);
         * an unknown zone is left out, and so is a zone whose time reads
         * as the local one. Labels and times are cut at 31 bytes. */
        struct {
            const char* id;
            const char* zone;
        } zones[AWL_PLUGINS_MAX_N_ZONES];
        /** how many of zones are set, :c:macro:`AWL_PLUGINS_MAX_N_ZONES` at most */
        int n_zones;
        /** the zones' times, a g_date_time_format() format; NULL or "":
         * no zones are shown */
        const char* zone_format;
    } calendar;
    /** the launcher (plugins/launcher.h), a popup: styled as the others
     * (:c:member:`awl_config_t.popup`, blurred with blur.popups; its own colors are
     * colors.launcher_*) */
    struct {
        /** AWL_LAUNCHER_LIST: a box with the query above a list of results;
         * AWL_LAUNCHER_BAR: a strip over the bar, the query left, the
         * results beside it in a row (as awesome's menubar) */
        int layout;
        /** result rows; the window's width; the icons' size (the bar's
         * height at most in AWL_LAUNCHER_BAR, which ignores rows, width, at
         * and dy) */
        int rows, width, icon_size;
        /** AWL_LAUNCHER_BAR: the query's width at least, logical pixels;
         * the results follow right after it */
        int input_width;
        /** AWL_LAUNCHER_BAR: where the strip is, whatever the bar's place:
         * :c:enumerator:`AWL_WINDOW_AT_BAR` over the bar, AWL_WINDOW_AT_STRIP_TOP or
         * AWL_WINDOW_AT_STRIP_BOTTOM along the monitor's edge (awl.h); as
         * high as the bar either way */
        int strip_at;
        /** what applications with Terminal=true run in: an argv (NULL
         * terminated) the command is appended to, e.g. { "foot", NULL } */
        const char* const* terminal;
        /** before the query; the run mode's. With markup (plugins/markup.h:
         * <b>, <i>, <u>, <t color="#rrggbb">; &lt; for a '<'), drawn in
         * :c:member:`colors.launcher_prompt <awl_plugin_colors_t.launcher_prompt>` where it sets no color */
        const char* prompt, * run_prompt;
        /** where it shows: an AWL_WINDOW_AT_* (awl.h), moved down by dy */
        int at, dy;
    } launcher;
    /** the notifications' windows (plugins/notify.h), persistent popups
     * styled as the others (their colors by urgency are colors.notify_*); how long they stay is awl's
     * (:c:member:`awl_config_t.notifications`) */
    struct {
        /** where they stack from, an AWL_WINDOW_AT_* (awl.h; the top ones
         * stack down, the others up), moved by dx, dy; gap between them */
        int at, dx, dy, gap;
        /** the content's width (the frame's padding around it); the
         * image's square left of the text */
        int width, image_size;
        /** the menu's content's width (notify_menu.h; its padding around
         * it), whatever it lists, at most the screen's */
        int menu_width;
        /** the body's lines at most (<= 0: any); the windows shown at
         * most, a "+k more" under them for the rest */
        int max_lines, max_shown;
        /** the bar of a notification with a value: its height */
        int progress_height;
        /** the app's name after the summary, in italic and braces:
         * "summary {app}" */
        bool show_app:1;
        /** do-not-disturb at awl's start; a reload keeps the current one */
        bool dnd:1;
        /** the bar widget's bell from the icon theme (:c:member:`awl_config_t.tray`'s
         * icon_theme first, then the desktop's), without and with
         * do-not-disturb: icon names or paths, ";" between them, the
         * first found wins; looked up and decoded on the image thread
         * (notify_image.h), as large as the tray's icons. NULL, "" or none
         * found: the glyph (🔔, 🔕). */
        const char* bell_icon, * bell_icon_dnd;
    } notify;
    /** the notification a volume or brightness change brings
     * (plugins/osd.h), and the wallpaper's and the desktop files'
     * (wallpaper_icon, desktop_icon), do-not-disturb's (notify's bell
     * icons) and the idle mode's (idle_icons): the new value as a bar beside an icon, no text,
     * replaced in place while the changes go on; in colors.notify_low_*,
     * the bar in :c:member:`colors.osd_progress <awl_plugin_colors_t.osd_progress>`, or for a change awl didn't ask for
     * in :c:member:`colors.osd_unasked <awl_plugin_colors_t.osd_unasked>` with its cause as the summary; above 100%
     * the volume's bar stays full and fills again over it in colors.bad */
    struct {
        /** ms it stays after the last change */
        int timeout;
        /** its window's content width and its icon's size, logical pixels
         * (unset: notify's) */
        awl_opt_int_t width, image_size;
        /** the icons by the volume (muted or 0, up to a third, two thirds,
         * 100%, above; only the built-in speaker muted) and by the
         * brightness (0, up to a third, two thirds, more), as notify's
         * bell_icon; none found: no icon */
        struct { const char* muted, * low, * medium, * high, * over, * headphones; } volume_icons;
        struct { const char* off, * low, * medium, * high; } brightness_icons;
        /** the summary of a change awl didn't ask for, by its cause; NULL:
         * such a change doesn't show. The brightness's by the daemon's
         * ``LastSource`` (unknown: a daemon without it; start: the update
         * at its start, which shows only if awl knew the brightness
         * before), the volume's by :c:type:`pulse_cause_t` */
        struct { const char* unknown, * start, * timer, * update, * adjust; } brightness_unasked;
        struct { const char* connect, * other, * sink, * port; } volume_unasked;
        /** the wallpaper's (a change, the timer's mode, a Ctrl+click on
         * the desktop) and the desktop files' (a Shift+click's toggle)
         * icons, as notify's bell_icon; none found: no icon */
        const char* wallpaper_icon, * desktop_icon;
        /** the :c:enum:`awl_idle_mode` icons: idle by the inhibitors, always
         * and never, as notify's bell_icon; none found: no icon */
        struct { const char* inhibitors, * always, * never; } idle_icons;
        /** whether the timer's wallpaper changes show too, not only the
         * user's */
        bool wallpaper_timer;
    } osd;
    /** screenshots (plugins/screenshot.h), the screenshot action's; the
     * choice's colors are colors.screenshot_* */
    struct {
        /** where they are saved (made if missing); "~/" is the home
         * folder's (the config dictionary's "home"); NULL or "": the
         * dictionary's ``desktop_dir`` (~/Desktop) */
        const char* dir;
        /** the file's name without ".png", a strftime() format of the
         * local time it was taken; "-2", "-3", ... after it if taken. NULL
         * or "": "%Y-%m-%d_%H-%M-%S" */
        const char* name;
        /** whether they are saved, put on the clipboard (as ``image/png``),
         * shown in a notification (with the image) */
        bool save, clipboard, notify;
        /** whether a window's has its border */
        bool border;
        /** logical pixels a left press moves before it is a drag (a
         * rectangle), not a click (a window) */
        int drag_px;
        /** the frame's width around what it would take, logical pixels */
        int frame_width;
        /** ms the notification stays; < 0 the config's for its urgency */
        int notify_timeout;
    } screenshot;
} awl_plugin_config_t;

/** :c:member:`awl_plugin_config_t.launcher`'s layout */
enum awl_launcher_layout {
    /** a list of results under the query */
    AWL_LAUNCHER_LIST,
    /** a strip as high as the bar, the results beside the query */
    AWL_LAUNCHER_BAR,
};
/** :c:func:`awl_launcher_toggle`'s modes: the applications, or $PATH and the
 * command lines run before (plugins/launcher.h) */
enum awl_launcher_mode {
    /** the applications */
    AWL_LAUNCHER_APPS,
    /** $PATH and the command lines run before */
    AWL_LAUNCHER_RUN,
};

/** The running plugins' state, see :c:func:`awl_plugin_get`. The modules'
 * own state, from :c:member:`~awl_plugin_data_t.osd` to
 * :c:member:`~awl_plugin_data_t.widgets` (plugins/handles.h), is NULL where
 * a start failed, which their functions take as a no-op. */
typedef struct awl_plugin_data_t {
    float refresh_sec;

    awl_ipaddr_t* ip;
    awl_stats_t* stats;
    awl_temperature_t* temp;
    awl_battery_t* bat;
    awl_date_t* date;
    pulse_test_t* pulse;
    awl_backlight_t* backlight;
    awl_poller_t* poller;
    /** the tray's host */
    awl_sni_t* sni;
    /** the loop the tray's host runs on (plugins/loop.h) */
    awl_loop_t* tray_loop;
    /** the tray's menus' window, the main thread's */
    awl_tray_menu_window_t* tray_menu;
    /** the tray's tooltips, the main thread's */
    awl_tray_tooltip_t* tray_tip;
    bool paused;

    /** the volume's and brightness's notification */
    awl_osd_t* osd;
    /** the clock's calendar popup */
    awl_calpopup_t* calpopup;
    /** the battery popup */
    awl_batpopup_t* batpopup;
    /** the clock's timer popup */
    awl_timerpopup_t* timerpopup;
    /** the system monitor popup */
    awl_sysmon_t* sysmon;
    /** the notifications */
    awl_notify_t* notify;
    /** the wallpaper's thread */
    awl_wallpaper_thread_t* wallpaper;
    /** the desktop file list's contents */
    awl_desktop_panel_t* desktop;
    /** the logind thread */
    awl_logind_t* logind;
    /** the launcher */
    awl_launcher_t* launcher;
    /** screenshots */
    awl_screenshot_t* screenshot;
    /** the bar widgets' shared state (plugins_widgets.c) */
    awl_widgets_t* widgets;

    /** awl's config (:c:func:`awl_config_init`); read-only, main thread (a
     * thread gets copies of what it needs before it starts: one left stuck
     * past fini would read freed memory) */
    awl_config_t config;
    /** the library's config, the same way */
    awl_plugin_config_t plugin_config;

    /** :c:type:`awl_plugin_colors_t`'s bar colors (:c:macro:`AWL_BAR_COLORS`) as pixman's */
    struct { AWL_BAR_COLORS( AWL_BAR_COLOR_PIXMAN ) } colors;
} awl_plugin_data_t;

/** The running plugins' state; NULL while the plugins aren't running.
 * Only for the library's entry points, which awl calls without it: the
 * api_* functions (plugins.c) and the actions (plugins_config.c); the
 * widgets' callbacks have it as :c:member:`widget_t.plugins`. Everything they
 * call gets it, or the part it needs, as an argument. */
awl_plugin_data_t* awl_plugin_get( void );

/** plugins.c: the config dictionary's string key (awl_host.h's
 * :c:member:`~awl_host_t.cfg`), copied (the caller frees it); NULL if
 * there is none, it is "" or out of memory. Any thread. Where the user's
 * home folder comes from: its "home", not $HOME. */
char* awl_cfg_strdup( const char* key );

/** plugins.c: awl's own notification (:c:func:`awl_notify_send`) of title and
 * body (with markup) as AWL_NOTIF_SEND_INIT has it; main thread */
void awl_notify( const char* title, const char* body );
/** plugins.c: sends n as awl's own notification
 * (:c:member:`awl_host_t.notif_send`). It goes straight to awl's
 * notification server, not over D-Bus, so the fields a D-Bus client can't
 * set count too: :c:member:`~awl_notif_send_t.tag`,
 * :c:member:`~awl_notif_send_t.look` and flags such as
 * :c:enumerator:`AWL_NOTIF_OSD`. Logs a failure; returns its id, 0 if none.
 * awl's notifications all go through here. Main thread. */
uint32_t awl_notify_send( const awl_notif_send_t* n );
/** plugins.c: a notification "AWL config" listing the config dictionary,
 * one ``key=value`` line per entry, sorted by key; an owned value (one the
 * dictionary frees) as ``key=pointer(free function)``; its lines aren't
 * capped (but by the screen). Main thread. */
void awl_notify_config( void );
/** plugins.c: p's default sink's volume up (delta > 0) or down by delta (1
 * is 100%), up no further than the config's volume.max
 * (:c:func:`pulse_volume_adjust`); for a
 * binding's action, e.g. ``.f = 0.05f``; the osd's notification follows
 * (plugins/osd.h). Main thread, returns at once. */
void awl_volume_adjust( awl_plugin_data_t* p, float delta );
/** plugins.c: mutes the default sink or unmutes it (:c:func:`pulse_mute_toggle`);
 * the osd's notification follows */
void awl_volume_mute_toggle( awl_plugin_data_t* p );
/** plugins.c: mutes the default source or unmutes it
 * (:c:func:`pulse_mic_mute_toggle`) */
void awl_mic_mute_toggle( awl_plugin_data_t* p );
/** plugins.c: mutes the config's volume.speaker sink or unmutes it
 * (:c:func:`pulse_speaker_mute_toggle`); the osd's notification follows */
void awl_speaker_mute_toggle( awl_plugin_data_t* p );
/** plugins.c: the screen brightness up or down by delta (1 is all of it),
 * through the backlight daemon (:c:func:`backlight_adjust`), which this starts if
 * it isn't running; the osd's notification shows the expected value at once
 * and corrects it if the daemon's differs. Main thread, returns at once. */
void awl_brightness_adjust( awl_plugin_data_t* p, float delta );
/** plugins.c: switches the backlight daemon's automatic updates on or off
 * (:c:func:`backlight_toggle`); without osd, the OSD keeps quiet about what
 * follows (:c:func:`awl_osd_brightness_hush`). Main thread. */
void awl_backlight_toggle( awl_plugin_data_t* p, int osd );
/** plugins.c: the next :c:enum:`awl_idle_mode` (:c:func:`toggle_idle_inhibit`);
 * the osd's notification follows */
void awl_idle_inhibit_toggle( awl_plugin_data_t* p );

/** plugins_widgets.c: :c:member:`awl_plugin_api_t.bar_widgets`, the widgets
 * on p's state (:c:member:`widget_t.plugins`) */
void awl_widgets_create( awl_plugin_data_t* p, awl_bar_t* bar );
/** plugins_widgets.c: what the widgets share across bars; NULL if out of
 * memory (the widgets that need it then show nothing) */
awl_widgets_t* awl_widgets_start( void );
/** plugins_widgets.c: frees it, once the bars' widgets are gone */
void awl_widgets_stop( awl_widgets_t* wd );

/** plugins_desktop_panel.c: the panel's state, and its scanner thread on
 * the config dictionary's desktop_dir (none without one); NULL if out of
 * memory. The functions below take NULL: nothing shows then. */
awl_desktop_panel_t* awl_desktop_start( awl_plugin_data_t* p );
/** plugins_desktop_panel.c: stops the scanner thread, frees dp; returns
 * nonzero if the thread had to be left running */
int awl_desktop_stop( awl_desktop_panel_t* dp );
/** plugins_desktop_panel.c: :c:member:`awl_plugin_api_t.desktop_version` */
uint64_t awl_desktop_version( awl_desktop_panel_t* dp );
/** plugins_desktop_panel.c: :c:member:`awl_plugin_api_t.desktop_measure` */
void awl_desktop_measure( awl_desktop_panel_t* dp, struct fcft_font* font, int avail_w, int avail_h, int r, float scale,
                          int* x, int* y, int* w, int* h );
/** plugins_desktop_panel.c: :c:member:`awl_plugin_api_t.desktop_draw` */
void awl_desktop_draw( awl_desktop_panel_t* dp, pixman_image_t* pix, struct fcft_font* font, uint32_t* data, int stride,
                       int w, int h, int r, float scale );
/** plugins_desktop_panel.c: :c:member:`awl_plugin_api_t.desktop_click` */
int awl_desktop_click( awl_desktop_panel_t* dp, int button, uint32_t mods );

/** plugins/launcher.c: the launcher's state, and its index thread; NULL
 * if out of memory, which :c:func:`awl_launcher_toggle` takes as a no-op */
awl_launcher_t* awl_launcher_start( awl_plugin_data_t* p );
/** plugins/launcher.c: closes the launcher, stops its thread, frees la;
 * returns nonzero if the thread had to be left running */
int awl_launcher_stop( awl_launcher_t* la );
/** plugins/launcher.c: opens the launcher on the selected monitor in mode
 * (AWL_LAUNCHER_APPS or AWL_LAUNCHER_RUN), switches it to mode if it is
 * open in the other, or closes it (the launcher action, its .i the mode) */
void awl_launcher_toggle( awl_launcher_t* la, int mode );

/** plugins_config.c: makes both of p's configs, awl's defaults
 * (:c:member:`awl_host_t.config_defaults`) and the plugins' with :c:func:`configure` (the
 * CUSTOM part of plugins_config.c) applied; first thing in :c:member:`awl_plugin_api_t.init`
 * once p is made, so before anything reads them */
void awl_config_init( awl_plugin_data_t* p );
/** plugins_config.c: fills in what p leaves unset (:c:type:`awl_opt_color_t`,
 * :c:type:`awl_opt_int_t`) with what it defaults to, from p and c, c filled in
 * already (:c:func:`awl_config_fill_defaults`); once, in :c:func:`awl_config_init` */
void awl_plugin_config_fill_defaults( awl_plugin_config_t* p, const awl_config_t* c );
/** plugins_config.c: :c:member:`awl_plugin_api_t.config`'s, c a copy of p's
 * config (:c:member:`awl_plugin_data_t.config`), awl's defaults if p is NULL
 * (the plugins don't run) */
void awl_config_fill( const awl_plugin_data_t* p, awl_config_t* c );
/** plugins_config.c: :c:member:`awl_plugin_api_t.ipc_action`'s */
int awl_config_ipc_action( awl_server_t* srv, const char* name, const char* arg );

/* ---- what the popup windows share ---- */

/** v logical pixels in physical ones at o's scale (o anything with a ``scale``) */
#define px( o, v ) ((int)lroundf( (v) * (o)->scale ))

/** whole steps from a scroll, the rest kept in \*acc: a wheel notch is one, a
 * touchpad's 10 units as on the bar (awl_bar.c's SCROLL_LIMIT) */
static inline int scroll_steps( double* acc, int32_t value120, double delta ) {
    *acc += value120 ? value120 / 120.0 : delta / 10.0;
    const int n = (int)*acc;
    *acc -= n;
    return n;
}

/** of the n boxes part (those has, NULL all, says are there), the one with
 * x, y in it; -1 if none */
static inline int parts_hit( const awl_box_t* part, const int* has, int n, int x, int y ) {
    for (int p = 0; p < n; p++)
        if ((!has || has[p]) && x >= part[p].x && x < part[p].x + part[p].w &&
            y >= part[p].y && y < part[p].y + part[p].h) return p;
    return -1;
}

/** :c:member:`awl_window_painter_t.box` of the n boxes part (has as for
 * :c:func:`parts_hit`) */
static inline int parts_box( const awl_box_t* part, const int* has, int n, int p, int* x, int* y, int* w, int* h ) {
    if (p < 0 || p >= n || (has && !has[p])) return 0;
    *x = part[p].x, *y = part[p].y, *w = part[p].w, *h = part[p].h;
    return 1;
}

/** s in b (offset by x0, y0), centered or left-aligned, cut with an
 * ellipsis if wider */
static inline void text_in( pixman_image_t* pix, struct fcft_font* font, int x0, int y0, awl_box_t b, const char* s,
                            uint32_t fg, int center ) {
    int w = (int)awl_host->text_width( font, s );
    int x = center && w < b.w ? b.x + (b.w - w) / 2 : b.x;
    awl_host->text_over( pix, font, x0 + x, y0 + b.y, (unsigned)(w < b.w ? w + 1 : b.w), (unsigned)b.h, s, fg );
}

/** \*win, made on first use with painter and the callbacks (scroll NULL for
 * none); NULL before awl is set up */
static inline awl_window_t* popup_window( awl_window_t** win, const awl_window_painter_t* painter,
                                          void (*click)( awl_window_t*, int, int, uint32_t, void* ),
                                          void (*scroll)( awl_window_t*, int, int, uint32_t, double, int32_t, void* ),
                                          void* data ) {
    if (*win || !(*win = awl_host->window_create( awl_host->srv ))) return *win;
    awl_host->window_set_painter( awl_host->srv, *win, painter, data );
    awl_host->window_set_click( awl_host->srv, *win, click, data );
    if (scroll) awl_host->window_set_scroll( awl_host->srv, *win, scroll, data );
    return *win;
}
