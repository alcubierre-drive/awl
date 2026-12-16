#pragma once

/**
 * Layouts, tags and views, part of awl: arranging a monitor's clients with
 * its layout, the layouts and their settings for each view
 * (:c:member:`Monitor.tag_layouts`), and what the actions change them with (awl_layout.c).
 * Main thread only.
 */

// TODO funciton naming is all over the place

#include "awl_config.h"

/** how many tags there are, cfg->ntags kept to 1..31 */
#define TAG_COUNT(cfg)           ((cfg)->ntags < 1 ? 1 : (cfg)->ntags > 31 ? 31 : (cfg)->ntags)
/** the tags, as a mask */
#define TAG_MASK(cfg)            ((1u << TAG_COUNT(cfg)) - 1)

/* the layouts' arrange functions (`Layout.arrange`) */
#define AWL_LAYOUT_REGISTER(name) void name(awl_server_t *srv, Monitor *m);
AWL_ARRANGES
#undef AWL_LAYOUT_REGISTER

/** lays out m's windows with its layout */
void arrange( awl_server_t *srv, Monitor *m );
/** m's selected layout */
const Layout *selected_layout( Monitor *m );
/** m's current layout and its settings: with per-tag layouts those of the
 * view's tag_layouts[] slot, else tag_layouts[0] */
struct PertagLayout *mon_tag_layout( Monitor *m );
/** like dwm: l for m, or back to its previous layout if l is NULL or the one
 * it has */
void mon_set_layout( awl_server_t *srv, Monitor *m, const Layout *l );
/** m's number of masters, kept to 0 to :c:macro:`AWL_MAX_MASTER_COUNT` */
void change_master_count_aa( awl_server_t *srv, Monitor *m, int n );
/** m's master factor, if from 0.1 to 0.9 and its layout tiles */
void set_master_factor_aa( awl_server_t *srv, Monitor *m, float f );
/** per-tag layouts on m on or off (:c:member:`MonitorRule.per_tag` sets where
 * it starts). Either way the current view keeps its layout, master_factor and
 * master_count; turned on, the other views get back the ones they had when it
 * was last on (except views of several tags: their tag_layouts[0] is also the
 * per_tag-off one), off, all views share the current ones. */
void toggle_per_tag_aa( awl_server_t *srv, Monitor *m, int per_tag );
/** shows tags on m, in place of the shown ones; none of them: ignored */
void toggle_view_aa( awl_server_t *srv, Monitor *m, uint32_t tags );
/** like dwm: views tags on m, the previous view if 0 */
void view_aa( awl_server_t *srv, Monitor *m, uint32_t tags );
/** views the tag after the last (dir > 0) or before the first shown one on
 * m, wrapping around */
void cycle_view_aa( awl_server_t *srv, Monitor *m, int dir );
/** puts c on tags; none of them: ignored */
void client_set_tags( awl_server_t *srv, Client *c, uint32_t tags );
/** l's index in :c:member:`cfg->layouts <awl_config_t.layouts>`, -1 if it isn't one of them */
int layout_index( const awl_config_t *cfg, const Layout *l );
/** After cfg changed: the monitors' layouts point into the old table (which
 * may be about to be unloaded); same index in the new one, or its first */
void layouts_moved( awl_server_t *srv, const Layout *old, size_t n_old );
/** After cfg changed: the views and windows on tags beyond :c:macro:`TAG_COUNT` go to
 * the first tag */
void tags_configure( awl_server_t *srv );
