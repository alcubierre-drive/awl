#include <float.h>

#include "awl_layout.h"
#include "awl_bar.h"
#include "awl_client.h"
#include "awl_cursor.h"
#include "awl_input.h"
#include "awl_output.h"

static size_t per_tag_slot( const Monitor *m );
static void tags_changed( awl_server_t *srv, Monitor *m );
static const Layout *layout_moved( const awl_config_t *cfg, const Layout *l, const Layout *old, size_t n_old );

void arrange( awl_server_t *srv, Monitor *m ) {
    Client *c;

    if (!m->wlr_output->enabled)
        return;

    wl_list_for_each(c, &srv->clients.list, link) {
        if (c->mon == m) {
            wlr_scene_node_set_enabled(&c->scene->node, client_visible_on_active(c, m));
            client_set_suspended(c, !client_visible_on_active(c, m));
        }
    }

    wlr_scene_node_set_enabled(&m->fullscreen_bg->node,
            (c = focus_top(srv, m)) && c->is_fullscreen);

    strncpy(m->layout_symbol, selected_layout(m)->symbol, LENGTH(m->layout_symbol)-1);

    /* We move all clients (except fullscreen and unmanaged) to LyrTile while
     * in floating layout to avoid "real" floating clients be always on top */
    wl_list_for_each(c, &srv->clients.list, link) {
        if (c->mon != m || c->scene->node.parent == srv->layers[LyrFS])
            continue;

        wlr_scene_node_reparent(&c->scene->node,
                c->is_on_top ? srv->layers[LyrTop] :
                (!selected_layout(m)->arrange && c->is_floating)
                        ? srv->layers[LyrTile]
                        : (selected_layout(m)->arrange && c->is_floating)
                                ? srv->layers[LyrFloat]
                                : c->scene->node.parent);
    }

    if (selected_layout(m)->arrange)
        selected_layout(m)->arrange(srv, m);
    motion_notify(srv, 0, NULL, 0, 0, 0, 0);
    check_idle_inhibitor(srv, NULL);
    /* layout symbol, taskbar order and window states may have changed */
    bars_dirty(srv);
    border_clock(srv);
}

/** where cell i of n begins in a length len: integer edges, so the cells fill len without gaps */
static int grid_edge( unsigned i, unsigned n, int len ) {
    return (int)((long long)i * len / n);
}

void gapless_grid( awl_server_t *srv, Monitor *m ) {
    unsigned L = 0;
    Client *c = NULL;
    wl_list_for_each(c, &srv->clients.list, link)
        if (client_visible_on_active(c, m) && !c->is_floating && !c->is_maximized && !c->is_fullscreen) L++;
    if (!L) return;

    float a_optimal = 16.f/10.f;
    float W = m->w.width, H = m->w.height;
    float M = sqrtf((float)L/W*H*a_optimal);
    unsigned Mi = roundf(M);   Mi = MAX(Mi,1);
    unsigned Ni = roundf(L/M); Ni = MAX(Ni,1);

    if ((Mi*Ni) < L) {
        float w = W/(float)Ni, h = H/(float)Mi;
        unsigned Madd = 0; while (((Mi+Madd)*Ni) < L) Madd++;
        float aM = w/(H/(float)(Mi+Madd));
        unsigned Nadd = 0; while ((Mi*(Ni+Nadd)) < L) Nadd++;
        float aN = (W/(float)(Ni+Nadd))/h;
        if (fabsf(aM-a_optimal) < fabsf(aN-a_optimal)) Mi += Madd;
        else                                           Ni += Nadd;
    } else { // make sure we have the minimal values
        while (((Mi-1)*Ni) >= L) Mi--;
        while (((Ni-1)*Mi) >= L) Ni--;
    }
    // now we know the grid (N: cols, M: rows), Mi, Ni <= L. Do we do a balanced
    // fill of cols or rows?

    // first try: M division, the rows hold L/Mi clients, the last L%Mi one more
    unsigned Mcounts[Mi]; for (unsigned row=0; row<Mi; ++row) Mcounts[row] = L/Mi + (row >= Mi-L%Mi);
    float aM_min = FLT_MAX, aM_max = 0.0;
    for (unsigned row=0; row<Mi; ++row) {
        float a = (W/(float)Mcounts[row]) / (H/(float)Mi);
        aM_min = MIN(aM_min, a);
        aM_max = MAX(aM_max, a);
    }

    // second try: N division, the cols hold L/Ni clients, the last L%Ni one more
    unsigned Ncounts[Ni]; for (unsigned col=0; col<Ni; ++col) Ncounts[col] = L/Ni + (col >= Ni-L%Ni);
    float aN_min = FLT_MAX, aN_max = 0.0;
    for (unsigned col=0; col<Ni; ++col) {
        float a = (W/(float)Ni) / (H/(float)Ncounts[col]);
        aN_min = MIN(aN_min, a);
        aN_max = MAX(aN_max, a);
    }

    bool use_Ndiv = (fabsf(aN_min-a_optimal)+fabsf(aN_max-a_optimal)) <
                    (fabsf(aM_min-a_optimal)+fabsf(aM_max-a_optimal));

    // lines: the cols (N division) or rows (M division); a client's cell is
    // its place in its line. Clients go column-wise: down a column, then the
    // next to the right. In rows, a column is the cells with the same index.
    unsigned nlines = use_Ndiv ? Ni : Mi;
    const unsigned *counts = use_Ndiv ? Ncounts : Mcounts;
    int along  = use_Ndiv ? m->w.height : m->w.width,  // a line's length
        across = use_Ndiv ? m->w.width : m->w.height;  // shared by the lines
    unsigned line = 0, cell = 0;
    wl_list_for_each(c, &srv->clients.list, link) {
        if (!client_visible_on_active(c, m) || c->is_floating || c->is_maximized || c->is_fullscreen)
            continue;
        int a0 = grid_edge(cell, counts[line], along), a1 = grid_edge(cell+1, counts[line], along),
            b0 = grid_edge(line, nlines, across),      b1 = grid_edge(line+1, nlines, across);
        struct wlr_box box = use_Ndiv
            ? (struct wlr_box){ .x = m->w.x + b0, .y = m->w.y + a0, .width = b1 - b0, .height = a1 - a0 }
            : (struct wlr_box){ .x = m->w.x + a0, .y = m->w.y + b0, .width = a1 - a0, .height = b1 - b0 };
        client_resize(srv, c, box, 0);
        if (use_Ndiv) { if (++cell == counts[line]) { cell = 0; line++; } }
        else if (++line == nlines) // next column, from the first row that has it
            for (cell++, line = 0; line < nlines && counts[line] <= cell; line++);
    }
}

void bottom_stack( awl_server_t *srv, Monitor *m ) {
    int n = 0;
    Client *c;
    const struct PertagLayout *l = mon_tag_layout(m);

    wl_list_for_each(c, &srv->clients.list, link)
        if (client_visible_on_active(c, m) && !c->is_floating && !c->is_maximized && !c->is_fullscreen)
            n++;
    if (n == 0)
        return;

    int mh = m->w.height, tw = m->w.width, ty = m->w.y;
    if (n > l->master_count) {
        mh = (int)round(l->master_count ? l->master_factor * m->w.height : 0);
        tw = m->w.width / (n - l->master_count);
        ty = m->w.y + mh;
    }

    int i = 0, mx = 0, tx = m->w.x;
    wl_list_for_each(c, &srv->clients.list, link) {
        if (!client_visible_on_active(c, m) || c->is_floating || c->is_maximized || c->is_fullscreen)
            continue;
        if (i < l->master_count) {
            int w = (m->w.width - mx) / (MIN(n, l->master_count) - i);
            client_resize(srv, c, (struct wlr_box) { .x = m->w.x + mx, .y = m->w.y, .width = w, .height = mh }, 0);
            mx += c->geom.width;
        } else {
            int h = m->w.height - mh;
            client_resize(srv, c, (struct wlr_box) { .x = tx, .y = ty, .width = tw, .height = h }, 0);
            if (tw != m->w.width)
                tx += c->geom.width;
        }
        i++;
    }
}

void change_master_count_aa( awl_server_t *srv, Monitor *m, int n ) {
    mon_tag_layout(m)->master_count = MIN(MAX(n, 0), AWL_MAX_MASTER_COUNT);
    arrange(srv, m);
}

void monocle( awl_server_t *srv, Monitor *m ) {
    Client *c;
    int n = 0;

    wl_list_for_each(c, &srv->clients.list, link) {
        if (!client_visible_on_active(c, m) || c->is_floating || c->is_fullscreen || c->is_maximized)
            continue;
        client_resize(srv, c, m->w, 0);
        n++;
    }
    if (n)
        snprintf(m->layout_symbol, LENGTH(m->layout_symbol), "[%d]", n);
    if ((c = focus_top(srv, m)))
        wlr_scene_node_raise_to_top(&c->scene->node);
}

int layout_index( const awl_config_t *cfg, const Layout *l ) {
    uintptr_t p = (uintptr_t)l, first = (uintptr_t)cfg->layouts.v;
    if (p < first || p >= first + cfg->layouts.n * sizeof(Layout))
        return -1;
    return (int)((p - first) / sizeof(Layout));
}

/** m's tag_layouts[] slot for what it shows: 1+t for tag t alone, 0 for several */
static size_t per_tag_slot( const Monitor *m ) {
    uint32_t ts = m->tagset[m->sel_tags];
    return ts && !(ts & (ts - 1)) ? (size_t)__builtin_ctz(ts) + 1 : 0;
}

struct PertagLayout *mon_tag_layout( Monitor *m ) {
    return &m->tag_layouts[m->per_tag ? per_tag_slot(m) : 0];
}

const Layout *selected_layout( Monitor *m ) {
    struct PertagLayout *l = mon_tag_layout(m);
    return l->lt[l->sel_layout_index];
}

void toggle_per_tag_aa( awl_server_t *srv, Monitor *m, int per_tag ) {
    size_t slot = per_tag_slot(m);
    if (m->per_tag == !!per_tag)
        return;
    m->per_tag = !!per_tag;
    if (m->per_tag)
        m->tag_layouts[slot] = m->tag_layouts[0];
    else
        m->tag_layouts[0] = m->tag_layouts[slot];
    bars_dirty(srv);
}

void mon_set_layout( awl_server_t *srv, Monitor *m, const Layout *l ) {
    struct PertagLayout *ml = mon_tag_layout(m);
    if (!l || l != ml->lt[ml->sel_layout_index])
        ml->sel_layout_index ^= 1;
    if (l)
        ml->lt[ml->sel_layout_index] = l;
    arrange(srv, m);
    bars_dirty(srv);
}

/** l, pointing into the old layouts table, moved to the same index in the
 * new one, or its first */
static const Layout *layout_moved( const awl_config_t *cfg, const Layout *l, const Layout *old, size_t n_old ) {
    size_t idx = l >= old && l < old + n_old ? (size_t)(l - old) : 0;
    return &cfg->layouts.v[MIN(idx, cfg->layouts.n - 1)];
}

void tags_configure( awl_server_t *srv ) {
    Monitor *m; FOR_EACH_MON(m, srv)
        for (size_t i = 0; i < LENGTH(m->tagset); i++)
            if (!(m->tagset[i] &= TAG_MASK(srv->cfg)))
                m->tagset[i] = 1;
    Client *c; wl_list_for_each(c, &srv->clients.list, link)
        if (!(c->tags &= TAG_MASK(srv->cfg)))
            c->tags = 1;
}

void layouts_moved( awl_server_t *srv, const Layout *old, size_t n_old ) {
    Monitor *m; FOR_EACH_MON(m, srv) {
        for (size_t j = 0; j < LENGTH(m->tag_layouts); j++)
            for (size_t i = 0; i < LENGTH(m->tag_layouts[j].lt); i++)
                m->tag_layouts[j].lt[i] = layout_moved(srv->cfg, m->tag_layouts[j].lt[i], old, n_old);
        arrange(srv, m);
    }
}

void set_master_factor_aa( awl_server_t *srv, Monitor *m, float f ) {
    if (!selected_layout(m)->arrange || !(f >= 0.1 && f <= 0.9))
        return;
    mon_tag_layout(m)->master_factor = f;
    arrange(srv, m);
}

void client_set_tags( awl_server_t *srv, Client *c, uint32_t tags ) {
    if (!(tags &= TAG_MASK(srv->cfg)))
        return;
    c->tags = tags;
    tags_changed(srv, c->mon);
}

void tile( awl_server_t *srv, Monitor *m ) {
    int n = 0;
    Client *c;
    const struct PertagLayout *l = mon_tag_layout(m);

    wl_list_for_each(c, &srv->clients.list, link)
        if (client_visible_on_active(c, m) && !c->is_floating && !c->is_fullscreen && !c->is_maximized)
            n++;
    if (n == 0)
        return;

    unsigned int mw = m->w.width, my = 0, ty = 0;
    int i = 0;
    if (n > l->master_count)
        mw = l->master_count ? (int)roundf(m->w.width * l->master_factor) : 0;
    wl_list_for_each(c, &srv->clients.list, link) {
        if (!client_visible_on_active(c, m) || c->is_floating || c->is_fullscreen || c->is_maximized)
            continue;
        if (i < l->master_count) {
            client_resize(srv, c, (struct wlr_box){.x = m->w.x, .y = m->w.y + my, .width = mw,
                .height = (m->w.height - my) / (MIN(n, l->master_count) - i)}, 0);
            my += c->geom.height;
        } else {
            client_resize(srv, c, (struct wlr_box){.x = m->w.x + mw, .y = m->w.y + ty,
                .width = m->w.width - mw, .height = (m->w.height - ty) / (n - i)}, 0);
            ty += c->geom.height;
        }
        i++;
    }
}

void toggle_view_aa( awl_server_t *srv, Monitor *m, uint32_t tags ) {
    if (!(tags &= TAG_MASK(srv->cfg)))
        return;
    m->tagset[m->sel_tags] = tags;
    tags_changed(srv, m);
}

void view_aa( awl_server_t *srv, Monitor *m, uint32_t tags ) {
    tags &= TAG_MASK(srv->cfg);
    if (tags == m->tagset[m->sel_tags])
        return;
    m->sel_tags ^= 1; /* toggle sel tagset */
    if (tags)
        m->tagset[m->sel_tags] = tags;
    tags_changed(srv, m);
}

void cycle_view_aa( awl_server_t *srv, Monitor *m, int dir ) {
    int tmax = -1;
    int tmin = 32;
    int nt = TAG_COUNT(srv->cfg);
    for (int t=0; t<nt; ++t)
        if (m->tagset[m->sel_tags] & (1 << t)) {
            tmax = MAX(tmax, t);
            tmin = MIN(tmin, t);
        }

    m->sel_tags ^= 1; /* toggle sel tagset */
    int next = dir > 0 ? (tmax + 1)%nt : (tmin - 1 + nt)%nt;
    m->tagset[m->sel_tags] = (1 << next) & TAG_MASK(srv->cfg);
    tags_changed(srv, m);
}

/* after m's view or its windows' tags changed */
static void tags_changed( awl_server_t *srv, Monitor *m ) {
    client_focus(srv, focus_top(srv, m), 1);
    arrange(srv, m);
    bars_dirty(srv);
}
