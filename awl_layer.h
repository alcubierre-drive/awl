#pragma once

/**
 * Layer-shell surfaces, part of awl: panels, notifications, launchers. Each
 * monitor keeps its own in :c:member:`Monitor.layers`; :c:func:`arrange_layers`
 * places them, gives what is left to the windows, and hands the keyboard to an
 * exclusive keyboard interactive one, or to an on demand one when it maps or is
 * clicked (awl_layer.c). Main thread only.
 */

// TODO why are these functions called the way they are?!

#include "awl_server.h"

/** the layer shell's new surfaces */
void create_layer_surface( struct wl_listener *listener, void *data );
/** places m's layer surfaces; arranges m if the window area changed */
void arrange_layers( awl_server_t *srv, Monitor *m );
/** gives l the keyboard: an exclusive one in :c:func:`arrange_layers`, an on
 * demand one when it maps or is clicked */
void layer_focus( awl_server_t *srv, LayerSurface *l );
