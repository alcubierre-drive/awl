#pragma once

/**
 * The clients, part of awl: xdg-shell toplevels and XWayland windows
 * (awl_xwayland.h), from their creation to their destruction, the rules,
 * their geometry, borders and states (floating, fullscreen, maximized,
 * minimized, on top), the focus, and the xdg popups of clients and layer
 * surfaces (awl_client.c). Main thread only.
 */

// TODO this file still has some naming issues

#include "awl_server.h"

/** whether client C is on monitor M and one of its shown tags */
bool client_visible_on( Client *C, Monitor *M );
bool client_visible_on_active( Client *C, Monitor *M );

/* xdg-shell's new toplevels, popups and decorations, xdg-activation's
 * requests */
void create_notify( struct wl_listener *listener, void *data );
void create_popup( struct wl_listener *listener, void *data );
void create_decoration( struct wl_listener *listener, void *data );
/** xdg-toplevel-tag's set_tag: keeps the tag in :c:member:`Client.xdg_tag` */
void set_xdg_tag( struct wl_listener *listener, void *data );
void urgent( struct wl_listener *listener, void *data );
/** a new xdg-activation token of awl's own, for a client to activate a
 * window with because the user asked (a notification's action): such a
 * request gets the focus, switching to its tags (unless
 * :c:member:`cfg->notifications.activate_urgent <awl_config_t.notifications.activate_urgent>`); others only mark the window urgent. Valid for xdg-activation's timeout or until used; NULL
 * if it couldn't be made. */
const char *activation_token( awl_server_t *srv );
/* a client's events, XWayland's too */
void map_notify( struct wl_listener *listener, void *data );
void unmap_notify( struct wl_listener *listener, void *data );
void destroy_notify( struct wl_listener *listener, void *data );
void fullscreen_notify( struct wl_listener *listener, void *data );
void update_title( struct wl_listener *listener, void *data );

/** focuses c (NULL: none) and, if lift, raises it */
void client_focus( awl_server_t *srv, Client *c, int lift );
/** shows c, or minimizes it (Client.is_visible), and arranges its monitor */
void client_set_visible( awl_server_t *srv, Client *c, int visible );
/** the topmost visible client of m in focus order, NULL if none */
Client *focus_top( awl_server_t *srv, Monitor *m );
/** c to geo (layout coordinates, with its border), within the layout's box
 * if interact (the user moves it), else within its monitor's window area */
void client_resize( awl_server_t *srv, Client *c, struct wlr_box geo, int interact );
/** floats c, or tiles it */
void client_set_floating( awl_server_t *srv, Client *c, int floating );
/** makes c fullscreen on its monitor, or gives it back its size */
void client_set_fullscreen( awl_server_t *srv, Client *c, int fullscreen );
/** maximizes c to its monitor's window area, or gives it back to the layout */
void maximize_aa( awl_server_t *srv, Client *c, int maximized );
/** minimizes c and focuses the next one, or shows c again and focuses it;
 * :c:func:`client_set_visible` without the focus */
void client_set_minimized( awl_server_t *srv, Client *c, int minimized );
/** the topmost minimized client on the shown tags of m, NULL if none */
Client *hidden_top( awl_server_t *srv, Monitor *m );
/** puts c above the floating windows, or back */
void toggle_on_top_aa( awl_server_t *srv, Client *c, int on_top );
/** changes the radius of a client, clamped to :c:macro:`AWL_MAX_RADIUS`; 0 brings the
 * border back */
void change_radius_aa( awl_server_t *srv, Client *c, unsigned r );
/** gives c a border bw wide (clamped to :c:macro:`AWL_MAX_BORDER_WIDTH`),
 * unless it is fullscreen */
void client_set_border_width( awl_server_t *srv, Client *c, int bw );
/** sets the translucency of c, clamped to 0 to 1, and gives it a blur */
void change_opacity_aa( awl_server_t *srv, Client *c, float one_minus_alpha );
/** focuses the next (dir > 0) or previous visible client after sel in
 * tiling order, on its monitor */
void focus_stack_aa( awl_server_t *srv, Client *sel, int dir );
/** moves sel past the next (dir > 0) or previous client on its monitor in
 * tiling order */
void move_stack_aa( awl_server_t *srv, Client *sel, int dir );
/** sig 0: asks c to close, which a hung client never answers; else sends sig
 * to its process, whose windows go with it. Without a process of its own:
 * disconnects it, or for X11 has the X server drop its connection. */
void kill_client_aa( awl_server_t *srv, Client *c, int sig );
/** c to m (NULL: none), on new_tags (0: m's shown ones) */
void client_set_mon( awl_server_t *srv, Client *c, Monitor *m, uint32_t new_tags );
/** wlr_scene_node_for_each_buffer()'s: data's (a Client's) translucency */
void scene_buffer_set_opacity( struct wlr_scene_buffer *buffer, int sx, int sy, void *data );
/** after plugins_config.c changed: border widths and colors, the blur */
void clients_configure( awl_server_t *srv );
/** shows the border clock (:c:member:`awl_config_t.border_clock`) at the
 * current time where its mode puts it, on the focused window
 * (:c:func:`focus_top` of the selected monitor) or around each monitor's
 * tiled windows, and hides it elsewhere; again on its own every minute */
void border_clock( awl_server_t *srv );
/** sets the border clock's mode, an :c:enum:`awl_border_clock_mode`, or -1
 * the next one (off, the focused window, the screen); until a config reload,
 * which goes back to :c:member:`awl_config_t.border_clock.mode`. */
void border_clock_mode_aa( awl_server_t *srv, int mode );

/* the helpers that tell xdg-shell and XWayland clients apart that are used
 * outside awl_client.c */
/** the wlr_surface of c, xdg-shell or XWayland */
struct wlr_surface *client_surface( Client *c );
/** finds the client (into pc) or layer surface (into pl) that s, or the
 * popup s is part of, belongs to; returns its enum ClientType, -1 if none */
int toplevel_from_wlr_surface( struct wlr_surface *s, Client **pc, LayerSurface **pl );
/** tells the toplevel or X window of s that it is activated (or not) */
void client_activate_surface( struct wlr_surface *s, int activated );
/** the app id (X11: the class) of c, "broken" if it has none */
const char *client_get_appid( Client *c );
/** the title of c, "broken" if it has none */
const char *client_get_title( Client *c );
/** whether c is actually shown on m, not only assigned to it
 * (:c:func:`client_visible_on`, faster, usually suffices) */
int client_is_rendered_on_mon( Client *c, Monitor *m );
/** whether the process of c is stopped, or not a child of awl's (assumed
 * stopped); X11: never */
int client_is_stopped( Client *c );
/** whether c is an override-redirect X window */
int client_is_unmanaged( Client *c );
/** gives s the keyboard focus, with the pressed keys and modifiers of kb
 * (NULL: none) */
void client_notify_enter( awl_server_t *srv, struct wlr_surface *s, struct wlr_keyboard *kb );
/** colors the four border rects of c */
void client_set_border_color( Client *c, const float color[static 4] );
/** tells s its fractional scale and the preferred buffer scale (rounded
 * up) */
void client_set_scale( struct wlr_surface *s, float scale );
/** tells the toplevel of c whether it is suspended; xdg-shell only */
void client_set_suspended( Client *c, int suspended );
/** whether c is an override-redirect X window that wants the keyboard */
int client_wants_focus( Client *c );
