#pragma once

/**
 * Runs actions for other programs while :c:member:`awl_config_t.ipc` is
 * set: org.awl's method ``Action(s name, s arg)`` at /org/awl on the session
 * bus, with sd-bus (awl_bus.h). The library goes first
 * (:c:member:`awl_plugin_api_t.ipc_action`): its own actions and those of
 * awl's that don't read an int, arg read as each wants it. Otherwise it is
 * one of :c:macro:`AWL_ACTIONS` with :c:member:`Arg.i` atoi(arg) (a tag mask
 * for those that read :c:member:`Arg.ui`); each action checks its arg itself.
 * spawn and plugin_restart run only with the library's
 * :c:member:`awl_plugin_config_t.unsafe_ipc` (:c:macro:`AWL_UNSAFE_IPC_KEY`)::
 *
 *     busctl --user call org.awl /org/awl org.awl Action ss view 4
 *     busctl --user call org.awl /org/awl org.awl Action ss volume 0.05
 *     busctl --user call org.awl /org/awl org.awl Action ss spawn "foot -e htop"
 *
 * ``List() -> as`` names the actions Action runs now::
 *
 *     busctl --user call org.awl /org/awl org.awl List
 *
 * Stopping it from an action is fine as long as that goes through
 * plugin_restart: the reload that applies the config runs from an idle
 * callback, not inside the call. The name is requested with
 * SD_BUS_NAME_QUEUE: a nested awl waits for it. Main thread only.
 */

#include "awl_server.h"

/** the service's state, :c:member:`awl_server_t.ipc`; opaque */
typedef struct awl_ipc awl_ipc_t;

/** Starts connecting from srv's loop; the actions get srv. NULL (logged) if it can't. */
awl_ipc_t* awl_ipc_start( awl_server_t* srv );
/** Disconnects and frees I; NULL is fine. */
void awl_ipc_stop( awl_ipc_t* I );
