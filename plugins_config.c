/** The configuration, built into libawlplugins.so, so ``ninja -C build`` and
 * :c:func:`plugin_restart` (MOD+Ctrl+r) apply it to the running awl -- keymap, input
 * devices, font, colors, borders, blur, layouts and the bar's widgets
 * included (monitor rules are applied to outputs appearing afterwards).
 * While no library is loaded, awl runs with its defaults; what only a
 * restart of awl applies are meson.options' compile-time switches.
 *
 * Only the part between the CUSTOM markers is yours to change: :c:func:`configure`
 * gets awl's defaults (awl_config_defaults.h,
 * :c:member:`awl_host_t.config_defaults`) in c and the plugins'
 * (plugins_config_defaults.h) in p, and changes what it wants; those two
 * list every setting with its default, :c:type:`awl_config_t` in awl.h and
 * :c:type:`awl_plugin_config_t` in plugins.h what each means. The rest of this file is the library's: the
 * functions the config binds to keys and layouts are awl's, here
 * wrappers calling them through the host table (awl_action_<name>,
 * awl_layout_<name>: :c:macro:`AWL_ACTION() <AWL_ACTION>`, :c:macro:`AWL_LAYOUT() <AWL_LAYOUT>`), next to the
 * library's own actions. None of them is static, so the config may leave
 * any of them unbound; the library exports none. */
#include "awl.h"
#include "awl_plugin_abi.h"
#include "plugins.h"
#include "plugins/colors.h"
#include "plugins_config_defaults.h"
#include "plugins/logind.h"
#include "plugins/screenshot.h"
#include "plugins/notify.h"
#include "plugins/osd.h"

#define AWL_ACTION_REGISTER( name ) \
    void AWL_ACTION( name )( awl_server_t* srv, const Arg* arg ) { awl_host->actions->name( srv, arg ); }
AWL_ACTIONS
#undef AWL_ACTION_REGISTER

#define AWL_LAYOUT_REGISTER( name ) \
    void AWL_LAYOUT( name )( awl_server_t* srv, Monitor* m ) { awl_host->arranges->name( srv, m ); }
AWL_ARRANGES
#undef AWL_LAYOUT_REGISTER

/** idle inhibit from the keyboard; with the OSD */
static void AWL_ACTION( idle_inhibit_toggle )( awl_server_t* srv, const Arg* arg ) {
    (void)srv; (void)arg;
    awl_idle_inhibit_toggle( awl_plugin_get() );
}

/** idle inhibit off + auto backlight off + do not disturb ("movie mode"),
 * and back; one OSD for all three */
static void AWL_ACTION( movie_mode )( awl_server_t* srv, const Arg* arg ) {
    (void)arg;
    awl_plugin_data_t* p = awl_plugin_get();
    if (!p) return;
    typedef struct { int8_t idle:5; bool on:1, dnd:1, back:1; } movie_mode_t;
    static movie_mode_t prev = {0};
    if (!prev.on) {
        prev.dnd = !!awl_notify_dnd();
        awl_notify_set_dnd(p->notify, 1, 0);
        prev.back = p->backlight && atomic_load(&p->backlight->enabled);
        if (prev.back) awl_backlight_toggle(p, 0);
        prev.idle = awl_host->idle_mode(srv);
        awl_host->actions->toggle_idle_inhibit(srv, &(Arg){.i=AWL_IDLE_NEVER});
    } else {
        awl_notify_set_dnd(p->notify, prev.dnd, 0);
        if (prev.back && !atomic_load(&p->backlight->enabled)) awl_backlight_toggle(p, 0);
        awl_host->actions->toggle_idle_inhibit(srv, &(Arg){.i=prev.idle});
    }
    prev.on = !prev.on;
    awl_osd_text(p->osd, prev.on ? "Movie mode on" : "Movie mode off",
                 "video-x-generic-symbolic;video-x-generic", !prev.on);
}

/** toggles do not disturb from the keyboard; with the OSD */
static void AWL_ACTION( dnd_toggle )( awl_server_t* srv, const Arg* arg ) {
    (void)srv; (void)arg;
    awl_plugin_data_t* p = awl_plugin_get();
    if (p) awl_notify_set_dnd( p->notify, !awl_notify_dnd(), 1 );
}

/** the notifications' config popup (:c:func:`awl_notify_config`) */
static void AWL_ACTION( notifyconfig )( awl_server_t* srv, const Arg* arg ) {
    (void)srv; (void)arg;
    awl_notify_config();
}

/** opens or closes the launcher, :c:member:`arg->i <Arg.i>` its mode (:c:enumerator:`AWL_LAUNCHER_APPS`, :c:enumerator:`AWL_LAUNCHER_RUN`)
 * or'd with its layout (:c:enumerator:`AWL_LAUNCHER_LIST`, :c:enumerator:`AWL_LAUNCHER_BAR`) (:c:func:`awl_launcher_toggle`) */
static void AWL_ACTION( launcher )( awl_server_t* srv, const Arg* arg ) {
    awl_plugin_data_t* p = awl_plugin_get();
    (void)srv;
    if (p) awl_launcher_toggle( p->launcher, arg->i & AWL_LAUNCHER_RUN, arg->i & AWL_LAUNCHER_BAR );
}

/** takes a screenshot, :c:member:`arg->i <Arg.i>` of what (:c:enum:`awl_screenshot_mode`): the pointer chooses, the focused window, the selected monitor, all (:c:func:`awl_screenshot`) */
static void AWL_ACTION( screenshot )( awl_server_t* srv, const Arg* arg ) {
    awl_plugin_data_t* p = awl_plugin_get();
    (void)srv;
    if (p) awl_screenshot( p->screenshot, arg->i );
}

/** switches the backlight daemon's automatic updates on or off (:c:func:`backlight_toggle`) */
static void AWL_ACTION( backlighttoggle )( awl_server_t* srv, const Arg* arg ) {
    (void)srv; (void)arg;
    awl_backlight_toggle( awl_plugin_get(), 1 );
}

/** forces an automatic backlight update (:c:func:`backlight_update`) */
static void AWL_ACTION( backlightupdate )( awl_server_t* srv, const Arg* arg ) {
    awl_plugin_data_t* p = awl_plugin_get();
    (void)srv; (void)arg;
    if (p) backlight_update( p->backlight );
}

/** changes the screen's brightness by :c:member:`arg->f <Arg.f>` (:c:func:`awl_brightness_adjust`) */
static void AWL_ACTION( brightness )( awl_server_t* srv, const Arg* arg ) {
    (void)srv;
    awl_brightness_adjust( awl_plugin_get(), arg->f );
}

/** changes the volume by :c:member:`arg->f <Arg.f>` (:c:func:`awl_volume_adjust`) */
static void AWL_ACTION( volume )( awl_server_t* srv, const Arg* arg ) {
    (void)srv;
    awl_volume_adjust( awl_plugin_get(), arg->f );
}

/** mutes or unmutes the sink (:c:func:`awl_volume_mute_toggle`) */
static void AWL_ACTION( volumemute )( awl_server_t* srv, const Arg* arg ) {
    (void)srv; (void)arg;
    awl_volume_mute_toggle( awl_plugin_get() );
}

/** mutes or unmutes the source (:c:func:`awl_mic_mute_toggle`) */
static void AWL_ACTION( micmute )( awl_server_t* srv, const Arg* arg ) {
    (void)srv; (void)arg;
    awl_mic_mute_toggle( awl_plugin_get() );
}

/** mutes or unmutes the speaker port only (:c:func:`awl_speaker_mute_toggle`) */
static void AWL_ACTION( speakermute )( awl_server_t* srv, const Arg* arg ) {
    (void)srv; (void)arg;
    awl_speaker_mute_toggle( awl_plugin_get() );
}

/** suspends through logind (:c:func:`awl_logind_suspend`) */
static void AWL_ACTION( suspend )( awl_server_t* srv, const Arg* arg ) {
    awl_plugin_data_t* p = awl_plugin_get();
    (void)srv; (void)arg;
    if (p) awl_logind_suspend( p->logind );
}

/** sends the window to the monitor :c:member:`arg->i <Arg.i>` over and follows it there */
static void AWL_ACTION( move_to_monitor_follow )( awl_server_t* srv, const Arg* arg ) {
    AWL_ACTION(move_to_monitor)(srv, arg);
    AWL_ACTION(focus_monitor)(srv, arg);
}

#define IPC( name, type ) { #name, AWL_ACTION( name ), type }
/** what org.awl's Action runs here (:c:func:`awl_config_ipc_action`): the
 * library's actions, and awl's that don't read an int, with how arg is read:
 * 'i' atoi, 'f' atof, 's' as it is, 'c' a command for /bin/sh -c */
static const struct {
    const char* name;
    void (*func)( awl_server_t* srv, const Arg* arg );
    char type;
} ipc_actions[] = {
    IPC( backlighttoggle, 'i' ), IPC( backlightupdate, 'i' ), IPC( brightness, 'f' ),
    IPC( dnd_toggle, 'i' ), IPC( idle_inhibit_toggle, 'i' ), IPC( launcher, 'i' ),
    IPC( micmute, 'i' ), IPC( move_to_monitor_follow, 'i' ), IPC( notifyconfig, 'i' ),
    IPC( output_profile, 's' ), IPC( screenshot, 'i' ), IPC( set_master_factor, 'f' ),
    IPC( spawn, 'c' ), IPC( speakermute, 'i' ), IPC( suspend, 'i' ), IPC( volume, 'f' ),
    IPC( volumemute, 'i' ), IPC( movie_mode, 'i' ),
};
#undef IPC

/** whether ipc_actions[i] may run: spawn only with unsafe_ipc */
static int ipc_allowed( size_t i ) {
    const awl_plugin_data_t* p = awl_plugin_get();
    return ipc_actions[i].type != 'c' || (p && p->plugin_config.unsafe_ipc);
}

int awl_config_ipc_action( awl_server_t* srv, const char* name, const char* arg ) {
    for (size_t i = 0; i < LENGTH(ipc_actions); i++) {
        if (strcmp( ipc_actions[i].name, name )) continue;
        /* else awl says there's no such action */
        if (!ipc_allowed( i )) return 0;
        switch (ipc_actions[i].type) {
        case 'i': ipc_actions[i].func( srv, &(Arg){ .i = atoi( arg ) } ); break;
        case 'f': ipc_actions[i].func( srv, &(Arg){ .f = (float)atof( arg ) } ); break;
        case 's': ipc_actions[i].func( srv, &(Arg){ .v = arg } ); break;
        default: ipc_actions[i].func( srv, &(Arg)SHCMD( arg ) ); break;
        }
        return 1;
    }
    return 0;
}

void awl_config_ipc_actions( void (*add)( const char* name, void* ctx ), void* ctx ) {
    for (size_t i = 0; i < LENGTH(ipc_actions); i++)
        if (ipc_allowed( i )) add( ipc_actions[i].name, ctx );
}

/* ======================================================================
 * CUSTOM: the user's configuration, from here to "CUSTOM end".
 *
 * The bindings, rules, layouts, monitor rules, output profiles, the
 * environment, autostarts and the bar's widgets are lists: to change one, copy its array from
 * awl_config_defaults.h (or plugins_config_defaults.h) here, change it, and
 * point the list at it in configure(), e.g. SETLIST(c->keys, keys) or
 * SETLIST(p->widgets, widgets).
 * In bindings, MODKEY is c->mod_key. They can call AWL_ACTION(name) of
 * what AWL_ACTIONS lists (awl_plugin_abi.h) and of the library's actions
 * above (notifyconfig, launcher, backlighttoggle), and functions defined here by
 * their own name; layouts AWL_LAYOUT(name) of what AWL_ARRANGES lists. The
 * molokai_* colors are in awl.h. A setting that may be left unset (an
 * awl_opt_int_t or awl_opt_color_t) is set with AWL_SET(setting, value).
 * ====================================================================== */

/** rule(s) are applied when a new client appears. id/tag/title is matched,
 * everything else is set. */
static const Rule rules[] = {
    { .id="python3", .title="Figure", .is_floating=true, },
    { .id="wdisplays", .is_floating=true, },
    { .id="zoom", .is_floating=true, .self_resize=true, },
    { .id="Zoom", .is_floating=true, .self_resize=true, },
    { .id="org.telegram.desktop", .tags=1<<7, },
    { .id="signal", .title="Signal", .tags=1<<7, },
    { .id="mattermost-desktop", .title="Mattermost Desktop App", .tags=1<<7, },
    { .id="org.gnome.Evolution", .tags=1<<8, },
    { .id="evolution-alarm-notify", .tags=1<<8, .is_floating=1, },
    { .id="org.pulseaudio.pavucontrol", .title="Volume Control", .is_floating=true, },
    { .id="kitty", .xdg_tag="floating", .tags=-1, .borderwidth=1+0, .radius=25, .w=1000, .h=600,
                                        .wh_align=AWL_WINDOW_AT_TOP, .wh_pad=5,
                                        .blur=true, .is_floating=true, .skip_bar=true },
};

/* layout(s); set_layout/cycle_layout switch between them. After a reload
 * every monitor keeps the layout at the same index. */
static const Layout layouts[] = {
    /* symbol     arrange function */
    { "[×]",      AWL_LAYOUT(gapless_grid) },
    { "[|]",      AWL_LAYOUT(tile) },
    { "[·]",      NULL },    /* no layout function means floating behavior */
    { "[M]",      AWL_LAYOUT(monocle) },
    { "[–]",      AWL_LAYOUT(bottom_stack) },
};

/* monitors */
static const MonitorRule mon_rules[] = {
    /* name       master_factor  master_count scale layout       rotate/reflect                x    y  per_tag*/
    { "eDP-1",    0.5f,  1,    1.5,    0,           WL_OUTPUT_TRANSFORM_NORMAL,   -1,  -1, 0 },
    /* { "HDMI-A-1", 0.5f,  1,      1,    0,           WL_OUTPUT_TRANSFORM_90,       -1,  -1, 0 }, */
    { NULL,       0.5f,  1,      1,    0,           WL_OUTPUT_TRANSFORM_NORMAL,   -1,  -1, 0 },
};

/* output profiles (the output_profile action): the laptop alone, or docked at
 * WUE with the two Fujitsus, or with the laptop below them as a third */
#define WUE_LEFT  "Fujitsu Siemens Computers GmbH B24-9 WS YVDJ005432"
#define WUE_RIGHT "Fujitsu Siemens Computers GmbH B24-9 WS YVDJ004877"
#define LAPTOP    "Samsung Display Corp. 0x419F"
static const OutputSetting profile_laptop[] = {
    /* match       on   x     y     scale  rotate/reflect */
    { LAPTOP,      1,   0,    0,    1.5,   WL_OUTPUT_TRANSFORM_NORMAL },
    { WUE_LEFT,    0,   0,    0,    0,     WL_OUTPUT_TRANSFORM_NORMAL },
    { WUE_RIGHT,   0,   0,    0,    0,     WL_OUTPUT_TRANSFORM_NORMAL },
};
static const OutputSetting profile_docked[] = {
    { LAPTOP,      0,   0,    0,    0,     WL_OUTPUT_TRANSFORM_NORMAL },
    { WUE_LEFT,    1,   0,    0,    1,     WL_OUTPUT_TRANSFORM_NORMAL },
    { WUE_RIGHT,   1,   1920, 0,    1,     WL_OUTPUT_TRANSFORM_NORMAL },
};
static const OutputSetting profile_triple[] = {
    { LAPTOP,      1,   0,    1200, 1.5,   WL_OUTPUT_TRANSFORM_NORMAL },
    { WUE_LEFT,    1,   0,    0,    1,     WL_OUTPUT_TRANSFORM_NORMAL },
    { WUE_RIGHT,   1,   1920, 0,    1,     WL_OUTPUT_TRANSFORM_NORMAL },
};
static const OutputProfile output_profiles[] = {
    { "laptop", { profile_laptop, LENGTH(profile_laptop) } },
    { "docked", { profile_docked, LENGTH(profile_docked) } },
    { "triple", { profile_triple, LENGTH(profile_triple) } },
};

/* awl's environment, for what it starts (NULL unsets) */
static const EnvVar environment[] = {
    { "XDG_CURRENT_DESKTOP",         "wlroots" },
    { "MOZ_ENABLE_WAYLAND",          "1" },
    { "QT_STYLE_OVERRIDE",           "kvantum" },
    { "DESKTOP_SESSION",             "kde" },
    { "QT_AUTO_SCREEN_SCALE_FACTOR", "0" },
    { "EDITOR",                      "nvim" },
    { "SYSTEMD_EDITOR",              "/usr/bin/nvim" },
    { "SSH_AUTH_SOCK",               "1" },
    { "NO_AT_BRIDGE",                "1" },
};

/* commands */
static const char *const term_cmd[] = { "kitty", "-d", "$HOME", NULL };
static const char *const fterm_cmd[] = { "kitty", "--os-window-tag", "floating",
    "-d", "$HOME", "-o", "background_opacity=0.4", NULL };
static const char *const launcher_terminal[] = { "kitty", NULL };
static const char *const hyprcopy[] = { "hyprcopy", NULL };
static const char *const wdisplays[] = { "wdisplays", NULL };
static const char *const flightmode[] = { "sh", "-c",
    "if rfkill -n -o SOFT | grep -qw unblocked; then rfkill block all; else rfkill unblock all; fi", NULL };
static const char *const btrfs_snap_cpp_ask[] = { "btrfs-snap-cpp", "ask", NULL };

/* started with awl (only at its start), terminated when it exits;
 * TRAY_ICONS first: in the tray's icon theme */
static const char* const autostart[][8] = {
    { TRAY_ICONS, "nm-applet", NULL },
    { "blueman-applet", NULL },
    { "system-config-printer-applet", NULL },
    { "Telegram", NULL },
    { "evolution", NULL },
    { "files2clip", "/home/lennart/Desktop/PasteBin", NULL },
};

static const Key keys[] = {
    /* Note that Shift changes certain key codes: c -> C, 2 -> at, etc. */
    /* modifier                  key                function                        argument */
    { MODKEY,                    XKB_KEY_p,         AWL_ACTION(launcher),           {.i = AWL_LAUNCHER_APPS|AWL_LAUNCHER_BAR} },
    { MODKEY,                    XKB_KEY_r,         AWL_ACTION(launcher),           {.i = AWL_LAUNCHER_RUN|AWL_LAUNCHER_BAR} },
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_P,         AWL_ACTION(notifyconfig),       {0} },
    { MODKEY,                    XKB_KEY_Return,    AWL_ACTION(spawn),              {.v = term_cmd} },
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_Return,    AWL_ACTION(spawn),              {.v = fterm_cmd} },
    { MODKEY,                    XKB_KEY_y,         AWL_ACTION(backlightupdate),    {0} },
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_Y,         AWL_ACTION(backlighttoggle),    {0} },
    { MODKEY,                    XKB_KEY_i,         AWL_ACTION(toggle_bar),         {0} },
    { MODKEY,                    XKB_KEY_j,         AWL_ACTION(focus_stack),        {.i = +1} },
    { MODKEY,                    XKB_KEY_k,         AWL_ACTION(focus_stack),        {.i = -1} },
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_J,         AWL_ACTION(move_stack),         {.i = +1} },
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_K,         AWL_ACTION(move_stack),         {.i = -1} },
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_I,         AWL_ACTION(idle_inhibit_toggle),{0} },
    { MODKEY|WLR_MODIFIER_SHIFT|WLR_MODIFIER_CTRL,XKB_KEY_I,AWL_ACTION(dnd_toggle), {0} },
    { MODKEY|WLR_MODIFIER_CTRL,  XKB_KEY_i,         AWL_ACTION(movie_mode),         {0} },
    { MODKEY,                    XKB_KEY_h,         AWL_ACTION(set_master_factor),  {.f = -0.05f} },
    { MODKEY,                    XKB_KEY_l,         AWL_ACTION(set_master_factor),  {.f = +0.05f} },
    { MODKEY,                    XKB_KEY_Tab,       AWL_ACTION(view),               {0} },
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_C,         AWL_ACTION(kill_client),        {0} },
    { MODKEY,                    XKB_KEY_m,         AWL_ACTION(maximize),           {0} },
    { MODKEY,                    XKB_KEY_space,     AWL_ACTION(cycle_layout),       {.i = +1} },
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_space,     AWL_ACTION(cycle_layout),       {.i = -1} },
    { MODKEY|WLR_MODIFIER_CTRL|WLR_MODIFIER_SHIFT,XKB_KEY_space,AWL_ACTION(toggle_per_tag),{0} },
    { MODKEY,                    XKB_KEY_Right,     AWL_ACTION(cycle_view),         {.i = +1} },
    { MODKEY,                    XKB_KEY_Left,      AWL_ACTION(cycle_view),         {.i = -1} },
    { MODKEY,                    XKB_KEY_f,         AWL_ACTION(toggle_fullscreen),  {0} },
    { MODKEY|WLR_MODIFIER_CTRL,  XKB_KEY_space,     AWL_ACTION(toggle_floating),    {0} },
    { MODKEY,                    XKB_KEY_t,         AWL_ACTION(toggle_on_top),      {0} },
    { MODKEY|WLR_MODIFIER_CTRL,  XKB_KEY_r,         AWL_ACTION(plugin_restart),     {0} },
    { MODKEY,                    XKB_KEY_w,         AWL_ACTION(wallpaper),          {.i = WallpaperTimerNext} },
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_W,         AWL_ACTION(wallpaper),          {.i = WallpaperTimerBack} },
    { MODKEY,                    XKB_KEY_b,         AWL_ACTION(toggle_border),      {0} },
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_B,         AWL_ACTION(change_border_width),{.i=+1} },
    { MODKEY|WLR_MODIFIER_SHIFT|WLR_MODIFIER_CTRL,XKB_KEY_B,AWL_ACTION(change_border_width),{.i=-1} },
    { MODKEY|WLR_MODIFIER_SHIFT|WLR_MODIFIER_CTRL,XKB_KEY_S,AWL_ACTION(suspend),    {0} },
    { MODKEY,                    XKB_KEY_n,         AWL_ACTION(minimize),           {0} },
    { MODKEY|WLR_MODIFIER_CTRL,  XKB_KEY_n,         AWL_ACTION(unminimize),         {0} },
    { MODKEY,                    XKB_KEY_c,         AWL_ACTION(spawn),              {.v = hyprcopy} },
    { 0, XKB_KEY_XF86MonBrightnessUp,               AWL_ACTION(brightness),         {.f =  0.05f} },
    { 0, XKB_KEY_XF86MonBrightnessDown,             AWL_ACTION(brightness),         {.f = -0.05f} },
    { 0, XKB_KEY_XF86AudioRaiseVolume,              AWL_ACTION(volume),             {.f =  0.05f} },
    { 0, XKB_KEY_XF86AudioLowerVolume,              AWL_ACTION(volume),             {.f = -0.05f} },
    { 0, XKB_KEY_XF86AudioMute,                     AWL_ACTION(volumemute),         {0} },
    { 0, XKB_KEY_XF86AudioMicMute,                  AWL_ACTION(micmute),            {0} },
    { MODKEY,                    XKB_KEY_F1,        AWL_ACTION(speakermute),        {0} },
    { 0,                         XKB_KEY_Print,     AWL_ACTION(screenshot),         {.i=AWL_SCREENSHOT_MONITOR} },
    { WLR_MODIFIER_SHIFT,        XKB_KEY_Print,     AWL_ACTION(screenshot),         {.i=AWL_SCREENSHOT_ALL} },
    { 0,           XKB_KEY_XF86SelectiveScreenshot, AWL_ACTION(screenshot),         {.i=AWL_SCREENSHOT_SELECT} },
    { 0,                     XKB_KEY_XF86Favorites, AWL_ACTION(launcher),           {.i=AWL_LAUNCHER_APPS|AWL_LAUNCHER_LIST} },
    { 0,                     XKB_KEY_XF86LinkPhone, AWL_ACTION(spawn),              {.v=flightmode} }, // TODO
    { MODKEY,                    XKB_KEY_d,         AWL_ACTION(spawn),              {.v=wdisplays} },
    { 0, XKB_KEY_XF86Display,                       AWL_ACTION(spawn),              {.v=wdisplays} },
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_A,         AWL_ACTION(spawn),              {.v=btrfs_snap_cpp_ask} },
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_G,         AWL_ACTION(lock_screen),        {0} },
    { MODKEY|WLR_MODIFIER_CTRL,  XKB_KEY_z,         AWL_ACTION(change_opacity),     {.i=+1} },
    { MODKEY|WLR_MODIFIER_CTRL|WLR_MODIFIER_SHIFT,XKB_KEY_Z,AWL_ACTION(change_opacity),{.i=-1} },
    { MODKEY|WLR_MODIFIER_CTRL|WLR_MODIFIER_SHIFT,XKB_KEY_D, AWL_ACTION(output_profile),{.v="laptop"} },
    { MODKEY|WLR_MODIFIER_CTRL,  XKB_KEY_d,         AWL_ACTION(output_profile),     {.v="docked"} },
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_D,         AWL_ACTION(output_profile),     {.v="triple"} },
    { MODKEY|WLR_MODIFIER_CTRL,  XKB_KEY_h,         AWL_ACTION(change_master_count),{.i = -1} },
    { MODKEY|WLR_MODIFIER_CTRL,  XKB_KEY_l,         AWL_ACTION(change_master_count),{.i = +1} },
    { MODKEY|WLR_MODIFIER_CTRL,  XKB_KEY_j,         AWL_ACTION(focus_monitor),      {.i = -1} },
    { MODKEY|WLR_MODIFIER_CTRL,  XKB_KEY_k,         AWL_ACTION(focus_monitor),      {.i = +1} },
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_O,         AWL_ACTION(move_to_monitor_follow),{.i = -1} },
    { MODKEY|WLR_MODIFIER_SHIFT|WLR_MODIFIER_CTRL,XKB_KEY_O,AWL_ACTION(move_to_monitor_follow),{.i = +1} },
    TAG_KEYS(          XKB_KEY_1, XKB_KEY_exclam,                     0),
    TAG_KEYS(          XKB_KEY_2, XKB_KEY_quotedbl,                   1),
    TAG_KEYS(          XKB_KEY_3, XKB_KEY_section,                    2),
    TAG_KEYS(          XKB_KEY_4, XKB_KEY_dollar,                     3),
    TAG_KEYS(          XKB_KEY_5, XKB_KEY_percent,                    4),
    TAG_KEYS(          XKB_KEY_6, XKB_KEY_ampersand,                  5),
    TAG_KEYS(          XKB_KEY_7, XKB_KEY_slash,                      6),
    TAG_KEYS(          XKB_KEY_8, XKB_KEY_parenleft,                  7),
    TAG_KEYS(          XKB_KEY_9, XKB_KEY_parenright,                 8),
    { MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_equal,     AWL_ACTION(quit),               {0} },

    /* Ctrl-Alt-Backspace and Ctrl-Alt-Fx used to be handled by X server */
    { WLR_MODIFIER_CTRL|WLR_MODIFIER_ALT,XKB_KEY_Terminate_Server,AWL_ACTION(quit), {0} },
    /* Ctrl-Alt-Fx is used to switch to another VT, if you don't know what a VT is
     * do not remove them.
     */
    CHVT(1), CHVT(2), CHVT(3), CHVT(4), CHVT(5), CHVT(6),
    CHVT(7), CHVT(8), CHVT(9), CHVT(10), CHVT(11), CHVT(12),
};

static const Button buttons[] = {
    { ClkClient,   MODKEY, BTN_LEFT,    AWL_ACTION(move_resize),        {.ui = CurMove} },
    { ClkClient,   MODKEY, BTN_MIDDLE,  AWL_ACTION(toggle_floating),    {0} },
    { ClkClient,   MODKEY, BTN_RIGHT,   AWL_ACTION(move_resize),        {.ui = CurResize} },
    { ClkClient,   MODKEY|WLR_MODIFIER_CTRL|WLR_MODIFIER_SHIFT,BTN_LEFT,AWL_ACTION(kill_client),{.i=1} },
};

/* configure() changes what differs from the defaults; awl_config_defaults.h
 * and plugins_config_defaults.h list every setting with its default. */
static void configure( awl_config_t *c, awl_plugin_config_t *p ) {
    /* bindings and lists */
    c->mod_key = WLR_MODIFIER_LOGO;
    SETLIST(c->keys, keys);
    SETLIST(c->buttons, buttons);
    SETLIST(c->rules, rules);
    SETLIST(c->layouts, layouts);
    SETLIST(c->mon_rules, mon_rules);
    SETLIST(c->output_profiles, output_profiles);
    SETLIST(c->environment, environment);
    SETLIST(c->autostart, autostart);

    /* systemd's graphical-session.target, while awl runs */
    c->systemd_session = 1;

    /* the bar */
    c->bar.top = 0; /* the bar at the bottom */

    /* five minutes idle timeout */
    c->idle_seconds = 60 * 5;
    /* apps' org.freedesktop.ScreenSaver Inhibit (players, browsers, GTK
     * apps through the portal) holds it off */
    c->screensaver_inhibit = 1;
    /* scripts run actions: busctl --user call org.awl /org/awl org.awl Action ss view 4 */
    c->ipc = 1;
    p->unsafe_ipc = 0;
    // Zoom annotates a shared screen only if it sees just one. But the
    // annotations break with this setting; unrecoverable...
    // c->single_output_process = "zoom";

    /* the screen lock */
    c->lock.at_start = 1;
    c->lock.logo_scale = 2;
    c->lock.inactive_alpha = 0.2;
    c->lock.active_alpha = 0.7;

    /* colors */
    c->colors.border          = molokai_gray;
    c->colors.border_focused  = molokai_blue;
    c->colors.border_urgent   = molokai_orange;
    // c->colors.popup_border = molokai_blue;
    // c->colors.popup_border = molokai_light_gray;
    c->colors.popup_border    = 0x657374ff;
    /* the tray's menus */
    AWL_SET(c->colors.menu_bg,         0x3c3c3c4d);
    AWL_SET(c->colors.menu_fg,         0xf8f8f2ff);
    AWL_SET(c->colors.menu_border,     0x859394ff);
    AWL_SET(c->colors.menu_highlight,  0xffffff26);
    AWL_SET(c->colors.menu_dim,        0xf8f8f259);
    p->colors.tray_bg         = molokai_light_gray;
    AWL_SET(p->colors.launcher_prompt, color_mix_8(molokai_red, molokai_orange, 0.5));
    AWL_SET(p->colors.launcher_query,  molokai_orange);
    p->colors.screenshot_frame= color_mix_8(molokai_red, molokai_orange, 0.5);
    p->colors.desktop_dir     = color_mix_8(color_mix_8(0x0d73ccff, molokai_blue, 0.3), 0xffffffff, 0.6);

    p->launcher.prompt = "<b>launch &gt; </b>";
    p->launcher.run_prompt = "<b>run $ </b>";

    /* appearance */
    c->border_px = 2;
    /* borders as a clock: BorderClockFocused (the focused window's),
     * BorderClockScreen (around each screen's window area) or BorderClockOff;
     * screen_empty: BorderClockScreen also on a screen without windows;
     * fade: logical px at each end of a mark fading out (0: solid) */
    c->border_clock.mode = BorderClockFocused;
    c->border_clock.screen_empty = 1;
    c->border_clock.fade = 10;
    c->border_clock.hour_len = 45;
    c->border_clock.minute_len = 30;
    c->border_clock.min_update_time_ms = 5000;
    c->colors.border_clock_minute = 0x0D73CCFF;
    c->colors.border_clock_hour   = molokai_purple;

    /* blur */
    c->blur.window_list = 0;

    /* the tray */
    c->tray.icon_theme = "Papirus-Dark";

    /* calendar popup: time zones */
    p->calendar.n_zones = 0;
    p->calendar.zones[p->calendar.n_zones].id = "Berlin";
    p->calendar.zones[p->calendar.n_zones++].zone = "Europe/Berlin";
    p->calendar.zones[p->calendar.n_zones].id = "New York";
    p->calendar.zones[p->calendar.n_zones++].zone = "America/New_York";

    /* the notifications' bell, from the icon theme */
    p->notify.bell_icon = "notifications-symbolic;preferences-system-notifications-symbolic";
    p->notify.bell_icon_dnd = "notifications-disabled-symbolic";
    c->notifications.activate_urgent = 1;

    /** OSD offset from the bottom */
    p->osd.dy = -40;

    /* the popups */
    c->popup.border_width   = c->border_px;
    c->popup.font           = "sans:size=";
    AWL_SET(c->popup.font_size,       10);

    /* the tray's menus */
    AWL_SET(c->popup.menu.border_width, 2);
    AWL_SET(c->popup.menu.radius,       4);
    AWL_SET(c->popup.menu.blur,         1);

    /* the desktop file list */
    c->desktop.font         = "sans:size=";
    AWL_SET(c->desktop.font_size,     10);
    c->desktop.margin       = 25;
    c->desktop.columns      = 1;

    /* keyboard */
    c->keyboard.xkb.model   = "pc105";
    c->keyboard.xkb.layout  = "de";
    c->keyboard.xkb.variant = "nodeadkeys";

    /* the built-in speaker, muted on its own (MOD+F1) */
    p->volume.speaker = "alsa_output.pci-0000_00_1f.3-platform-skl_hda_dsp_generic.HiFi__Speaker__sink";

    /* the battery's colors by its charge: {at, color}, at 0 to 1,
     * linearly in between */
    p->colors.battery = (awl_colormap_t)COLOR_MAP( { 0.1f, molokai_red }, { 0.2f, molokai_orange },
                                                  { 0.3f, 0xf5efffff } );

    /* the launcher (plugins/launcher.h) */
    p->launcher.strip_at     = AWL_WINDOW_AT_STRIP_TOP; /* or _AT_BAR, _AT_STRIP_BOTTOM */
    p->launcher.terminal     = launcher_terminal;
}

/* ======================================================================
 * CUSTOM end: below is the library's again.
 * ====================================================================== */

void awl_config_init( awl_plugin_data_t* p ) {
    awl_host->config_defaults( &p->config );
    p->plugin_config = awl_plugin_config_defaults;
    configure( &p->config, &p->plugin_config );
    awl_config_fill_defaults( &p->config );
    awl_plugin_config_fill_defaults( &p->plugin_config, &p->config );
}

void awl_plugin_config_fill_defaults( awl_plugin_config_t* p, const awl_config_t* c ) {
    awl_plugin_colors_t* k = &p->colors;
    const awl_colors_t* ak = &c->colors;
    AWL_FILL( k->launcher_match, ak->popup_fg );
    AWL_FILL( k->launcher_dim, ak->popup_dim );
    AWL_FILL( k->launcher_prompt, k->launcher_dim.v );
    AWL_FILL( k->launcher_query, ak->popup_fg );
    AWL_FILL( k->notify_low_fg, ak->popup_fg );
    AWL_FILL( k->notify_low_bg, ak->popup_bg );
    AWL_FILL( k->notify_low_frame, ak->popup_border );
    AWL_FILL( k->notify_normal_fg, ak->popup_fg );
    AWL_FILL( k->notify_normal_bg, ak->popup_bg );
    AWL_FILL( k->notify_normal_frame, ak->popup_border );
    AWL_FILL( k->notify_critical_fg, ak->popup_fg );
    AWL_FILL( k->notify_critical_bg, ak->popup_bg );
    AWL_FILL( k->notify_critical_frame, ak->popup_border );
    AWL_FILL( k->osd_progress, AWL_OR( k->notify_progress, k->notify_low_fg.v ) );
    AWL_FILL( p->osd.width, p->notify.width );
    AWL_FILL( p->osd.image_size, p->notify.image_size );
}

void awl_config_fill( const awl_plugin_data_t* p, awl_config_t* c ) {
    if (p) {
        *c = p->config;
    } else {
        awl_host->config_defaults( c );
        awl_config_fill_defaults( c );
    }
}
