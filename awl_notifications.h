#pragma once

typedef struct awl_server_t awl_server_t;

/**
 * The notification server, part of awl: org.freedesktop.Notifications on
 * the session bus (the Desktop Notifications Specification 1.2), on awl's
 * main loop, with sd-bus (awl_bus.h). It lives in awl itself, not in the
 * plugin library, like the tray's watcher (awl_sni.h): the name, the ids,
 * the open notifications and the actions clients wait on outlive a plugin
 * reload, and clients that block on Notify get their answer even without
 * the library. It keeps what came (:c:type:`awl_notif_t`, awl_host.h), expires
 * it and tells the clients what became of it; showing it is the
 * library's (:c:member:`awl_host_t.notif_list` and the :c:member:`~awl_plugin_api_t.notifications_changed`
 * hook).
 *
 * - Notify: replaces_id replaces an open one in place (same id, place and
 *   generation + 1); a closed id it gave out comes back as a new one with
 *   that id. The hints x-canonical-private-synchronous and
 *   x-dunst-stack-tag replace the open one with the same tag and app.
 *   Hints taken: urgency, category, desktop-entry, image-data (image_data,
 *   icon_data), image-path (image_path), transient, resident, value; the
 *   rest is ignored. Image data is checked and copied, rows packed; a bad
 *   one is dropped, the notification still comes.
 * - The timeout: the client's, the config's by urgency for -1
 *   (:c:member:`awl_config_t.notifications`), none for 0 and for critical ones.
 * - Capped: 256 open (a new one closes the oldest that isn't critical,
 *   else the oldest, reason 4), 64 MiB of image data (beyond, the image
 *   is dropped), the strings' lengths.
 * - awl's own (:c:func:`awl_notifications_send`, :c:member:`awl_host_t.notif_send`) skip
 *   D-Bus: they come even without a bus or the name, and with what a D-Bus
 *   client can't set (:c:type:`awl_notif_look_t`, a timeout for critical ones), flagged
 *   :c:enumerator:`AWL_NOTIF_AWL`. No client replaces (by id or tag) or closes them, no
 *   signal tells of them; they replace each other by tag.
 * - The history (:c:member:`awl_host_t.notif_history`) keeps the closed ones'
 *   contents but their actions (no client waits on those), image data up
 *   to 16 MiB for all of them (the oldest's goes first).
 *   :c:func:`awl_notifications_show` opens one again under a new id, flagged
 *   :c:enumerator:`AWL_NOTIF_SHOWN`: as awl's own, no client replaces or closes it, no
 *   signal tells of it; its timeout starts over.
 * - The name is requested with SD_BUS_NAME_QUEUE: another server that has
 *   it keeps it (logged), awl's waits behind it. A lost bus is connected to
 *   again; the notifications stay.
 *
 * Main thread only.
 */

#include <stdint.h>
#include "awl_host.h"


/** the server's state, :c:member:`awl_server_t.notifs` */
typedef struct awl_notifs awl_notifs_t;

/** Makes :c:member:`awl_server_t.notifs` and starts it on
 * :c:member:`srv->event_loop <awl_server_t.event_loop>`; it connects from the loop. changed, if not NULL, is
 * called with :c:member:`srv->proc <awl_server_t.proc>` once per loop round
 * after the open notifications changed; action, if not NULL, with it, the
 * id and the key when the user chose an action of awl's own one
 * (:c:func:`awl_notifications_invoke`), after it closed. Returns 0, or -1 (logged). */
int awl_notifications_start( awl_server_t* srv, void (*changed)( awl_process_t* proc ),
                            void (*action)( awl_process_t* proc, uint32_t id, const char* key ) );
/** Stops it, letting go of the name; the open notifications are dropped
 * without a signal, :c:member:`awl_server_t.notifs` freed. Nothing if it
 * isn't running. */
void awl_notifications_stop( awl_server_t* srv );

/** :c:member:`awl_host_t.notif_list` */
int awl_notifications_list( awl_server_t* srv, const awl_notif_t** out, int max );
/** :c:member:`awl_host_t.notif_close` */
void awl_notifications_close( awl_server_t* srv, uint32_t id, awl_notif_reason_t reason );
/** :c:member:`awl_host_t.notif_invoke` */
void awl_notifications_invoke( awl_server_t* srv, uint32_t id, const char* key, const char* token );
/** :c:member:`awl_host_t.notif_send`: awl's own notifications, the library's and
 * the core's (awl_alert.c) */
uint32_t awl_notifications_send( awl_server_t* srv, const awl_notif_send_t* send );
/** :c:member:`awl_host_t.notif_history` */
int awl_notifications_history( awl_server_t* srv, const awl_notif_past_t** out, int max );
/** :c:member:`awl_host_t.notif_forget` */
void awl_notifications_forget( awl_server_t* srv, uint64_t seq );
/** :c:member:`awl_host_t.notif_show` */
uint32_t awl_notifications_show( awl_server_t* srv, uint64_t seq );
/** :c:member:`awl_host_t.notif_hold` */
void awl_notifications_hold( awl_server_t* srv, uint32_t id, int held );
/** a key or the pointer moved: timeouts stopped for idleness
 * (:c:member:`awl_config_t.notifications.idle_pause`) resume. Cheap enough for
 * every motion. */
void awl_notifications_activity( awl_server_t *srv );
/** as if idle_pause had passed now (the test FIFO's nidle): the timeouts
 * stop until the next activity */
void awl_notifications_idle( awl_server_t *srv );
