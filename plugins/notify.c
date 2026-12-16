/* The notifications' windows, see notify.h. Main thread only. */

#include "notify.h"
#include "../icons/icon.h"
#include "../plugins.h"
#include "markup.h"
#include "notify_image.h"
#include "notify_menu.h"
#include "osd.h"

#include <fcft/fcft.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CFG (&ns->p->plugin_config.notify)
/** the config dictionary's key for do-not-disturb, a number */
#define DND_KEY "notify_dnd"

/** what the server keeps open at most (awl_notifications.c) */
enum { MAX_OPEN = 256 };
/** the action buttons at most (the server takes 16 pairs) */
enum { MAX_ACTIONS = 16 };
/** a new notification waits this long for its image from a file or an
 * icon name, so it doesn't grow right after it shows; the thread is looked
 * at this often meanwhile */
enum { IMAGE_WAIT_MS = 100, IMAGE_POLL_MS = 10 };
/** the bar's icons kept, by names and size (the bell's two and the dock
 * widget's five per monitor's scale), the oldest go */
enum { MAX_BAR_ICONS = 16 };

/** icon names (a copy of our own) at px, asked of the image thread once
 * as serial; img NULL while it is on the way, or if none of the names was
 * found */
typedef struct {
    char* names;
    int px;
    bool done:1;
    bool symbolic:1;
    uint64_t serial;
    pixman_image_t* img;
} bar_icon_t;

typedef struct { int x, y, w, h; } box_t;

/** a notification's window and what it shows, copied from its record */
typedef struct {
    uint32_t id;
    uint64_t generation;
    awl_window_t* win;
    awl_notif_urgency_t urgency;
    int value;
    /** the record's AWL_NOTIF_* flags */
    unsigned flags;
    /** shown on request though do-not-disturb (:c:func:`awl_notify_reveal`) */
    bool revealed:1;
    /** actions has a "default" one */
    bool has_default:1;
    /** the pointer is on it: its timeout is held (notif_hold) */
    bool held:1;
    /** an image is shown or on its way: has_data or a source */
    bool has_image:1;
    /** img is a symbolic icon, drawn in the text's color */
    bool img_symbolic:1;
    /** the image comes from the image-data */
    bool has_data:1;
    /** may be shown: no image wanted, or it came, or not by ready_by
     * (monotonic ms) */
    bool ready:1;
    /** its look, filled in (look_filled()) */
    awl_notif_look_t look;
    /** the summary, its runs' styles in bold (markup the spec allows only
     * in the body, but as other servers do: bold italic for <i>) */
    awl_markup_t summary;
    /** "{app}" after the summary (show_app), NULL none */
    char* app;
    awl_markup_t body;
    /** the buttons' keys and labels, "default" left out (it is the click
     * on the window): actions[2 * i] the key, [2 * i + 1] the label */
    char** actions;
    int nactions;
    /** the image at img_px (the image-data's, or what notify_image.h
     * found), NULL if none (or not yet converted, or not come) */
    pixman_image_t* img;
    int img_px;
    /** the image-data's (has_data), else the first of these sources'
     * (image_path, app_icon, desktop_entry; NULL none), img_serial counting
     * their changes; img_want the size asked for and not come, 0 none */
    char* src[3];
    uint64_t img_serial;
    int img_want;
    long long ready_by;

    /* measure()'s, physical pixels from the content's top left */
    struct fcft_font* font;
    /** font in each style (AWL_MARKUP_FONT); [0] is font, not held */
    struct fcft_font* fonts[4];
    float scale;
    /** the body laid out for text_w and laid_lines at generation laid */
    awl_markup_layout_t layout;
    uint64_t laid;
    int laid_w, laid_lines;
    /** the summary laid out on one line for text_w at generation title_laid */
    awl_markup_layout_t title;
    uint64_t title_laid;
    int title_laid_w;
    /** the title line's baseline from its top */
    int sum_asc;
    /** the content's height at most (restack(): what room is left), 0 any */
    int max_h;
    int w, h, img_sz, text_x, text_w, sum_y, sum_h, body_y, bar_y, bar_h;
    box_t act[MAX_ACTIONS];
    /** the notifications' state, which it is one of */
    awl_notify_t* ns;
} note_t;

struct awl_notify {
    /** the root */
    awl_plugin_data_t* p;
    /** the image thread (plugins/notify_image.h) and the menu
     * (plugins/notify_menu.h) */
    awl_notify_images_t* img;
    awl_notify_menu_t* menu;
    /** newest first, as notif_list() has them */
    note_t* v[MAX_OPEN];
    int n;
    /** "+k more" under the shown ones */
    awl_window_t* more;
    /** restacks after awl hid a window (its monitor went) */
    awl_timer_t* timer;
    /** restack() runs: its own hides don't count */
    bool restacking;
    /** looks for what the image thread did while anything waits for it */
    awl_timer_t* img_timer;
    uint64_t img_serial;
    /** :c:func:`awl_notify_bar_icon`'s, oldest first; the last one's serial */
    bar_icon_t icons[MAX_BAR_ICONS];
    int nicons;
    uint64_t icon_serial;
};

/** id's record in what the server keeps open now, NULL if it closed */
static const awl_notif_t* record( uint32_t id ) {
    const awl_notif_t* open[MAX_OPEN];
    int k = awl_host->notif_list( awl_host->srv, open, MAX_OPEN );
    for (int i = 0; i < k && i < MAX_OPEN; i++)
        if (open[i]->id == id) return open[i];
    return NULL;
}

/** :c:type:`awl_plugin_colors_t`'s notify_* of an urgency */
typedef struct { uint32_t fg, bg, frame; } urgency_colors_t;

static urgency_colors_t urgency_colors( const awl_notify_t* ns, int urgency ) {
    const awl_plugin_colors_t* k = &ns->p->plugin_config.colors;
    switch (urgency) {
    case AWL_NOTIF_LOW:
        return (urgency_colors_t){ k->notify_low_fg.v, k->notify_low_bg.v, k->notify_low_frame.v };
    case AWL_NOTIF_CRITICAL:
        return (urgency_colors_t){ k->notify_critical_fg.v, k->notify_critical_bg.v, k->notify_critical_frame.v };
    default:
        return (urgency_colors_t){ k->notify_normal_fg.v, k->notify_normal_bg.v, k->notify_normal_frame.v };
    }
}

/** l with what it leaves unset filled in from the config, for urgency */
static awl_notif_look_t look_filled( const awl_notify_t* ns, awl_notif_look_t l, int urgency ) {
    const awl_plugin_colors_t* k = &ns->p->plugin_config.colors;
    const urgency_colors_t u = urgency_colors( ns, urgency );
    AWL_FILL( l.max_lines, CFG->max_lines );
    AWL_FILL( l.width, CFG->width );
    AWL_FILL( l.image_size, CFG->image_size );
    AWL_FILL( l.fg, u.fg );
    AWL_FILL( l.bg, u.bg );
    AWL_FILL( l.frame, u.frame );
    AWL_FILL( l.progress, AWL_OR( k->notify_progress, l.frame.v ) );
    AWL_FILL( l.over_color, k->bad );
    AWL_FILL( l.image, l.fg.v );
    AWL_FILL( l.frame_width, ns->p->config.popup.border_width );
    return l;
}

/* ---- fonts and the layout ---- */

static void fonts_release( note_t* n ) {
    for (int i = 1; i < 4; i++) {
        /* font itself too, when a style didn't load: a reference each */
        if (n->fonts[i]) awl_host->font_release( awl_host->srv, n->fonts[i] );
        n->fonts[i] = NULL;
    }
    n->fonts[0] = n->font = NULL;
}

/** n's fonts for font (the popups'), the styles from the registry */
static void fonts_for( note_t* n, struct fcft_font* font ) {
    if (font == n->font) return;
    fonts_release( n );
    n->font = n->fonts[0] = font;
    for (int i = 1; i < 4; i++) n->fonts[i] = awl_host->font_style( awl_host->srv, font, i );
    n->laid = n->title_laid = 0;
}

static struct fcft_font* italic( const note_t* n ) {
    return n->fonts[AWL_MARKUP_ITALIC] ? n->fonts[AWL_MARKUP_ITALIC] : n->font;
}

static int same_src( const char* a, const char* b ) {
    return a ? b && !strcmp( a, b ) : !b;
}

static void image_drop( note_t* n ) {
    if (n->img) pixman_image_unref( n->img );
    n->img = NULL;
    n->img_px = 0;
    n->img_symbolic = 0;
}

/** asks the image thread for n's sources at px */
static void image_want( awl_notify_t* ns, note_t* n, int px ) {
    if (n->img_want == px) return;
    if (!awl_notify_image_want( ns->img, n->id, n->img_serial, px, n->src[0], n->src[1], n->src[2] )) return;
    n->img_want = px;
    awl_host->timer_set( ns->img_timer, IMAGE_POLL_MS );
}

/** the image fitted into the image's square: the image-data's from the
 * record, else asked for from the thread at full, the square's size uncut
 * (anything else is drawn scaled: a cut window doesn't ask anew each
 * restack) */
static void image_for( awl_notify_t* ns, note_t* n, int full ) {
    if (!n->has_image) return;
    if (!n->has_data) {
        if (full > 0 && n->img_px != full) image_want( ns, n, full );
        return;
    }
    if (n->img && n->img_px == n->img_sz) return;
    if (n->img) pixman_image_unref( n->img );
    n->img = NULL;
    n->img_px = n->img_sz;
    const awl_notif_t* r = record( n->id );
    if (!r || !r->image_data.data) return;
    const int s = r->image_data.stride;
    n->img = awl_icon_from_rgba( r->image_data.data, (size_t)s * (size_t)r->image_data.h, r->image_data.w,
                                 r->image_data.h, s, r->image_data.has_alpha, 8, r->image_data.channels,
                                 n->img_sz, n->img_sz );
}

/* ---- the painter ---- */

/** the title's line: the summary on one line, cut first, down to half the
 * line, then the app in italic, on one baseline (sum_asc); 0 when out of
 * memory */
static int title_lay( note_t* n ) {
    struct fcft_font* i = italic( n );
    int asc = 0, desc = 0;
    if (n->summary.len && (n->title_laid != n->generation || n->title_laid_w != n->text_w)) {
        int room = n->text_w;
        if (n->app) {
            room -= (int)awl_host->text_width( i, n->app ) + (int)awl_host->text_width( i, " " );
            if (room < n->text_w / 2) room = n->text_w / 2;
        }
        if (!awl_markup_layout( &n->title, &n->summary, n->fonts, awl_host->text_width, room, 1, 0 )) return 0;
        n->title_laid = n->generation;
        n->title_laid_w = n->text_w;
    }
    if (n->summary.len && n->title.nlines) {
        asc = n->title.lines[0].baseline;
        desc = n->title.lines[0].h - asc;
    }
    if (n->app) {
        if (i->ascent > asc) asc = i->ascent;
        if (i->height - i->ascent > desc) desc = i->height - i->ascent;
    }
    n->sum_asc = asc;
    n->sum_h = asc + desc;
    return 1;
}

/** the parts' places below the summary, the body cut at lines (0 any, < 0
 * none); returns the content's height, -1 when out of memory */
static int stack( note_t* n, struct fcft_font* font, int lines ) {
    const awl_notify_t* ns = n->ns;
    const int osd = (n->flags & AWL_NOTIF_OSD) && !n->nactions;
    int gap = px( n, 6 );
    n->bar_h = 0;
    if (n->value >= 0) {
        n->bar_h = px( n, (float)CFG->progress_height );
        if (n->bar_h < 1) n->bar_h = 1;
    }
    /* an OSD's title over its bar: closer if need be, not higher than the
     * image */
    if (osd && n->sum_h && n->bar_h && !n->body.len && n->img_sz) {
        const int room = n->img_sz - n->sum_h - n->bar_h;
        if (room < gap) gap = room > 0 ? room : 0;
    }
    n->sum_y = 0;
    int y = n->sum_h;
    n->body_y = 0;
    if (n->body.len && lines >= 0) {
        if (n->laid != n->generation || n->laid_w != n->text_w || n->laid_lines != lines) {
            if (!awl_markup_layout( &n->layout, &n->body, n->fonts, awl_host->text_width, n->text_w, lines, 0 ))
                return -1;
            n->laid = n->generation;
            n->laid_w = n->text_w;
            n->laid_lines = lines;
        }
        n->body_y = y ? y + px( n, 2 ) : 0;
        y = n->body_y + n->layout.h;
    } else {
        /* none drawn */
        awl_markup_layout_free( &n->layout );
        n->laid = 0;
    }
    if (n->bar_h) {
        n->bar_y = y ? y + gap : 0;
        y = n->bar_y + n->bar_h;
    }
    /* the buttons, in rows as wide as the text */
    const int bh = font->height + px( n, 6 ), bpad = px( n, 8 );
    int bx = 0, by = y ? y + gap : 0;
    for (int i = 0; i < n->nactions; i++) {
        int bw = (int)awl_host->text_width( font, n->actions[2 * i + 1] ) + 2 * bpad;
        if (bw > n->text_w) bw = n->text_w;
        if (bx && bx + bw > n->text_w) {
            bx = 0;
            by += bh + gap;
        }
        n->act[i] = (box_t){ n->text_x + bx, by, bw, bh };
        bx += bw + gap;
        y = by + bh;
    }
    if (!y) y = font->height;
    /* a bar alone, or an OSD's parts: in the middle of the image */
    if ((osd || (n->bar_h && y == n->bar_h)) && y < n->img_sz) {
        const int top = (n->img_sz - y) / 2;
        n->sum_y += top;
        n->body_y += top;
        n->bar_y += top;
    }
    return y > n->img_sz ? y : n->img_sz;
}

static int measure( void* data, struct fcft_font* font, float scale, int max_w, int max_h, int* w, int* h ) {
    note_t* n = data;
    awl_notify_t* ns = n->ns;
    if (!font) return 0;
    if (scale != n->scale) n->laid = n->title_laid = 0;
    n->scale = scale;
    fonts_for( n, font );
    const int pad = px( n, (float)ns->p->config.popup.padding );
    if (n->max_h > 0 && n->max_h < max_h) max_h = n->max_h;

    n->w = px( n, (float)n->look.width.v );
    if (n->w > max_w) n->w = max_w;
    const int full =
        n->has_image ? px( n, (float)n->look.image_size.v ) : 0;
    n->img_sz = full > max_h ? max_h : full;
    image_for( ns, n, full );
    if (!n->img) n->img_sz = 0;
    n->text_x = n->img_sz ? n->img_sz + pad : 0;
    n->text_w = n->w - n->text_x;
    if (n->text_w < 1) return 0;
    if (!title_lay( n )) return 0;

    int y = stack( n, font, n->look.max_lines.v > 0 ? n->look.max_lines.v : 0 );
    if (y > max_h && n->layout.nlines) {
        /* too high: the body's lines that fit, the last ending in "…" */
        const int keep = n->layout.h - (y - max_h);
        int k = (int)n->layout.nlines;
        while (k > 0 && n->layout.lines[k - 1].y + n->layout.lines[k - 1].h > keep) k--;
        y = stack( n, font, k ? k : -1 );
    }
    if (y < 0) return 0;
    n->h = y > max_h ? max_h : y;
    *w = n->w;
    *h = n->h;
    return 1;
}

static int inside( box_t b, int x, int y ) {
    return x >= b.x && y >= b.y && x < b.x + b.w && y < b.y + b.h;
}

/** part 0 is the notification, part i + 1 its action i's button */
static int hit( void* data, int x, int y ) {
    const note_t* n = data;
    for (int i = 0; i < n->nactions; i++)
        if (inside( n->act[i], x, y )) return i + 1;
    return 0;
}

static int part_box( void* data, int part, int* x, int* y, int* w, int* h ) {
    const note_t* n = data;
    if (part < 0 || part > n->nactions) return 0;
    const box_t b = part ? n->act[part - 1] : (box_t){ 0, 0, n->w, n->h };
    *x = b.x;
    *y = b.y;
    *w = b.w;
    *h = b.h;
    return 1;
}

/** line of L's pieces from x (dx into the text's width) on baseline, in fg
 * but where a piece has its own color */
static void paint_line( const note_t* n, pixman_image_t* pix, const awl_markup_layout_t* L,
                        const awl_markup_line_t* line, int x0, int dx, int baseline, uint32_t fg ) {
    for (unsigned k = line->first; k < line->first + line->n; k++) {
        const awl_markup_piece_t* p = &L->pieces[k];
        struct fcft_font* f = awl_markup_font( n->fonts, p->style );
        const uint32_t c = p->style & AWL_MARKUP_COLOR ? p->color : fg;
        const int x = x0 + dx + p->x;
        const int room = n->text_w - dx - p->x;
        if (room <= 0) continue;
        awl_host->text_over( pix, f, x, baseline - f->ascent, (unsigned)room, (unsigned)f->height, p->text, c );
        if (p->style & AWL_MARKUP_UNDERLINE) {
            const int t = f->underline.thickness > 0 ? f->underline.thickness : 1;
            awl_fill_shape( pix, (float)x, (float)(baseline - f->underline.position), (float)p->w, (float)t, 0, 0,
                            c );
        }
    }
}

static void paint_body( note_t* n, pixman_image_t* pix, int x0, int y0, uint32_t fg ) {
    const awl_markup_layout_t* L = &n->layout;
    for (unsigned l = 0; l < L->nlines; l++) {
        const awl_markup_line_t* line = &L->lines[l];
        if (n->body_y + line->y >= n->h) break;
        paint_line( n, pix, L, line, x0 + n->text_x, 0, y0 + n->body_y + line->y + line->baseline, fg );
    }
}

/** the title's line as title_lay() laid it out */
static void paint_title( note_t* n, pixman_image_t* pix, int x0, int y0, uint32_t fg ) {
    struct fcft_font* i = italic( n );
    const int has_sum = n->summary.len && n->title.nlines;
    const int sum_w = has_sum ? n->title.w : 0;
    const int sep = has_sum && n->app ? (int)awl_host->text_width( i, " " ) : 0;
    int dx = 0;
    const int baseline = y0 + n->sum_y + n->sum_asc;
    x0 += n->text_x;
    /* an OSD's text alone: centered */
    if ((n->flags & AWL_NOTIF_OSD) && !n->app && n->value < 0 && !n->body.len && !n->nactions)
        dx = (n->text_w - sum_w) / 2;
    if (has_sum) paint_line( n, pix, &n->title, &n->title.lines[0], x0, dx, baseline, fg );
    const int ax = dx + sum_w + sep, left = n->text_w - ax;
    if (n->app && left > 0)
        awl_host->text_over( pix, i, x0 + ax, baseline - i->ascent, (unsigned)left, (unsigned)i->height, n->app, fg );
}

/** the image centered in its square: scaled if it came at another size
 * (until the right one comes), a symbolic one's shape in look.image */
static void paint_image( const note_t* n, pixman_image_t* pix, int x0, int y0 ) {
    const uint32_t fg = n->look.image.v;
    int iw = pixman_image_get_width( n->img ), ih = pixman_image_get_height( n->img );
    const int scaled = n->img_px > 0 && n->img_px != n->img_sz;
    if (scaled) {
        const double f = (double)n->img_sz / n->img_px;
        pixman_transform_t t;
        pixman_transform_init_scale( &t, pixman_double_to_fixed( 1 / f ), pixman_double_to_fixed( 1 / f ) );
        pixman_image_set_transform( n->img, &t );
        pixman_image_set_filter( n->img, PIXMAN_FILTER_BILINEAR, NULL, 0 );
        iw = (int)lround( iw * f );
        ih = (int)lround( ih * f );
    }
    const int x = x0 + (n->img_sz - iw) / 2, y = y0 + (n->img_sz - ih) / 2;
    if (n->img_symbolic) {
        const uint16_t a = (uint16_t)((fg & 0xff) * 0x101);
        const pixman_color_t col = { (uint16_t)((fg >> 24) * 0x101 * a / 0xffff),
                                     (uint16_t)(((fg >> 16) & 0xff) * 0x101 * a / 0xffff),
                                     (uint16_t)(((fg >> 8) & 0xff) * 0x101 * a / 0xffff), a };
        pixman_image_t* solid = pixman_image_create_solid_fill( &col );
        if (solid) {
            pixman_image_composite32( PIXMAN_OP_OVER, solid, n->img, pix, 0, 0, 0, 0, x, y, iw, ih );
            pixman_image_unref( solid );
        }
    } else {
        pixman_image_composite32( PIXMAN_OP_OVER, n->img, NULL, pix, 0, 0, 0, 0, x, y, iw, ih );
    }
    if (scaled) pixman_image_set_transform( n->img, NULL );
}

static void paint( void* data, pixman_image_t* pix, struct fcft_font* font, float scale, int x0, int y0, int hover ) {
    note_t* n = data;
    const awl_config_t* c = &n->ns->p->config;
    const uint32_t fg = n->look.fg.v;
    if (n->img) paint_image( n, pix, x0, y0 );
    if (n->sum_h) paint_title( n, pix, x0, y0, fg );
    if (n->body.len) paint_body( n, pix, x0, y0, fg );
    if (n->bar_h) {
        const float x = (float)(x0 + n->text_x), y = (float)(y0 + n->bar_y), r = (float)n->bar_h / 2;
        awl_fill_shape( pix, x, y, (float)n->text_w, (float)n->bar_h, r, 0, c->colors.popup_dim );
        if (n->value > 0)
            awl_fill_shape( pix, x, y, (float)n->text_w * (float)n->value / 100.f, (float)n->bar_h, r, 0,
                            n->look.progress.v );
        if (n->look.over > 0)
            awl_fill_shape( pix, x, y, (float)n->text_w * (float)MIN( n->look.over, 100 ) / 100.f, (float)n->bar_h,
                            r, 0, n->look.over_color.v );
    }
    for (int i = 0; i < n->nactions; i++) {
        const box_t b = n->act[i];
        const float r = (float)b.h / 4;
        awl_fill_shape( pix, (float)(x0 + b.x), (float)(y0 + b.y), (float)b.w, (float)b.h, r, 0, c->colors.popup_hover );
        if (hover == i + 1)
            awl_fill_shape( pix, (float)(x0 + b.x), (float)(y0 + b.y), (float)b.w, (float)b.h, r, 0,
                            c->colors.popup_hover );
        const char* label = n->actions[2 * i + 1];
        const int lw = (int)awl_host->text_width( font, label );
        const int lx = lw < b.w ? b.x + (b.w - lw) / 2 : b.x;
        awl_host->text_over( pix, font, x0 + lx, y0 + b.y, (unsigned)(lw < b.w ? lw + 1 : b.w), (unsigned)b.h,
                             label, fg );
    }
    (void)scale;
}

static const awl_window_painter_t painter = {
    .measure = measure, .paint = paint, .hit = hit, .box = part_box,
};

/* ---- input ---- */

void awl_notify_dismiss_all( awl_notify_t* ns ) {
    if (!ns) return;
    uint32_t ids[MAX_OPEN];
    int k = 0;
    /* copied first: a close changes the list */
    for (int i = 0; i < ns->n; i++) ids[k++] = ns->v[i]->id;
    for (int i = 0; i < k; i++) awl_host->notif_close( awl_host->srv, ids[i], AWL_NOTIF_DISMISSED );
}

static void click( awl_window_t* win, int row, int col, uint32_t button, void* data ) {
    note_t* n = data;
    awl_notify_t* ns = n->ns;
    (void)win;
    (void)col;
    if (button == BTN_MIDDLE) awl_notify_dismiss_all( ns );
    else if (button == BTN_RIGHT) awl_host->notif_close( awl_host->srv, n->id, AWL_NOTIF_DISMISSED );
    else if (button != BTN_LEFT) return;
    else if (row >= 1 && row <= n->nactions) awl_host->notif_invoke( awl_host->srv, n->id, n->actions[2 * (row - 1)] );
    else if (n->has_default) awl_host->notif_invoke( awl_host->srv, n->id, "default" );
    else awl_host->notif_close( awl_host->srv, n->id, AWL_NOTIF_DISMISSED );
}

static void hover( awl_window_t* win, int row, int in, void* data ) {
    note_t* n = data;
    (void)win;
    (void)row;
    if (in == n->held) return;
    n->held = in;
    awl_host->notif_hold( awl_host->srv, n->id, in );
}

/* ---- the windows ---- */

static void restack( awl_notify_t* ns );

/** awl hid a window (its monitor went): placed again once it is done */
static void hidden( awl_window_t* win, void* data ) {
    awl_notify_t* ns = data;
    (void)win;
    if (!ns->restacking && ns->timer) awl_host->timer_set( ns->timer, 1 );
}

static void restack_timer( void* data ) {
    awl_notify_t* ns = data;
    restack( ns );
}

static note_t* note_of( awl_notify_t* ns, uint32_t id ) {
    for (int i = 0; i < ns->n; i++)
        if (ns->v[i]->id == id) return ns->v[i];
    return NULL;
}

/** what the image thread did: into the windows, which show once ready */
static void image_timer( void* data ) {
    awl_notify_t* ns = data;
    awl_notify_image_t* done = awl_notify_image_take( ns->img );
    int changed = 0, waiting = 0;
    for (awl_notify_image_t* r = done; r; r = r->next) {
        note_t* n = note_of( ns, r->id );
        /* closed, or its sources changed since */
        if (!n || n->img_serial != r->serial || n->has_data) continue;
        if (r->img || r->px == n->img_want) {
            image_drop( n );
            n->img = r->img;
            n->img_px = r->px;
            n->img_symbolic = r->symbolic;
            r->img = NULL;
        }
        if (r->px == n->img_want) n->img_want = 0;
        n->ready = 1;
        awl_host->window_redraw( awl_host->srv, n->win );
        changed = 1;
    }
    awl_notify_image_free( done );
    const long long now = awl_now_ms();
    for (int i = 0; i < ns->n; i++) {
        note_t* n = ns->v[i];
        if (!n->ready && now >= n->ready_by) {
            n->ready = 1;
            changed = 1;
        }
        waiting |= n->img_want || !n->ready;
    }
    if (changed) restack( ns );
    if (waiting) awl_host->timer_set( ns->img_timer, IMAGE_POLL_MS );
}

/** r's image sources into n: the image-data converted anew, files and names
 * asked for if they changed (what was found before shows meanwhile); a new
 * notification that waits for one isn't ready */
static void sources( awl_notify_t* ns, note_t* n, const awl_notif_t* r ) {
    const int data = r->image_data.data != NULL;
    const char* src[3] = { NULL, NULL, NULL };
    if (!data) {
        const char* s[3] = { r->image_path, r->app_icon, r->desktop_entry };
        for (int i = 0; i < 3; i++) src[i] = s[i] && *s[i] ? s[i] : NULL;
    }
    int same = data == n->has_data;
    for (int i = 0; i < 3; i++) same &= same_src( n->src[i], src[i] );
    n->has_data = data;
    if (data) image_drop( n );
    if (same) {
        n->ready = 1;
        return;
    }
    int any = 0;
    for (int i = 0; i < 3; i++) {
        free( n->src[i] );
        n->src[i] = src[i] ? strdup( src[i] ) : NULL;
        any |= n->src[i] != NULL;
    }
    n->img_serial = ++ns->img_serial;
    n->img_want = 0;
    n->has_image = data || any;
    if (!any) {
        if (!data) image_drop( n );
        n->ready = 1;
        return;
    }
    /* at the size measure() will want on the selected monitor */
    const float scale = awl_host->monitor_scale( awl_host->monitor_selected( awl_host->srv ) );
    image_want( ns, n, (int)lroundf( (float)n->look.image_size.v * scale ) );
    if (!n->img_want) n->ready = 1;
    else if (!n->ready) n->ready_by = awl_now_ms() + IMAGE_WAIT_MS;
}

/** r's summary into m, in bold, with markup as other servers take it; a
 * warning if it has any (the spec allows it only in the body). 0 when out
 * of memory. */
static int summary_parse( awl_markup_t* m, const awl_notif_t* r ) {
    awl_markup_t plain;
    if (!awl_markup_parse( m, r->summary, 1 )) return 0;
    if (!awl_markup_parse( &plain, r->summary, 0 )) {
        awl_markup_free( m );
        return 0;
    }
    int marked = strcmp( m->text, plain.text ) != 0;
    for (unsigned i = 0; i < m->nruns; i++) {
        marked |= m->runs[i].style != 0;
        m->runs[i].style |= AWL_MARKUP_BOLD;
    }
    awl_markup_free( &plain );
    if (marked)
        awl_wrn_printf( "notify: %s sent markup in a summary, where the spec allows only plain text: %.80s\n",
                        *r->app ? r->app : "an app", r->summary );
    return 1;
}

/** copies r into n; returns 0 when out of memory */
static int fill( awl_notify_t* ns, note_t* n, const awl_notif_t* r ) {
    awl_markup_t summary = { 0 };
    char* app = NULL;
    if (CFG->show_app && *r->app && !(r->flags & AWL_NOTIF_OSD) && (app = malloc( strlen( r->app ) + 3 )))
        sprintf( app, "(%s)", r->app );
    char** actions = calloc( (size_t)(r->nactions ? r->nactions : 1) * 2, sizeof(*actions) );
    awl_markup_t body = { 0 };
    if (!actions || !summary_parse( &summary, r ) || !awl_markup_parse( &body, r->body, 1 )) {
        awl_markup_free( &summary );
        free( app );
        free( actions );
        return 0;
    }
    int k = 0, has_default = 0;
    for (int i = 0; i < r->nactions && k < MAX_ACTIONS; i++) {
        if (!strcmp( r->actions[2 * i], "default" )) {
            has_default = 1;
            continue;
        }
        actions[2 * k] = strdup( r->actions[2 * i] );
        actions[2 * k + 1] = strdup( r->actions[2 * i + 1] );
        if (!actions[2 * k] || !actions[2 * k + 1]) {
            free( actions[2 * k] );
            free( actions[2 * k + 1] );
            continue;
        }
        k++;
    }
    awl_markup_free( &n->summary );
    free( n->app );
    for (int i = 0; i < 2 * n->nactions; i++) free( n->actions[i] );
    free( n->actions );
    awl_markup_free( &n->body );
    n->summary = summary;
    n->app = app;
    n->actions = actions;
    n->nactions = k;
    n->has_default = has_default;
    n->body = body;
    n->generation = r->generation;
    n->urgency = r->urgency <= AWL_NOTIF_CRITICAL ? r->urgency : AWL_NOTIF_NORMAL;
    n->value = r->value;
    n->look = look_filled( ns, r->look, n->urgency );
    n->flags = r->flags;
    sources( ns, n, r );
    n->laid = n->title_laid = 0;
    awl_host->window_set_colors( awl_host->srv, n->win, n->look.bg.v, n->look.fg.v, n->look.frame.v );
    awl_host->window_set_border_width( awl_host->srv, n->win, n->look.frame_width.v );
    return 1;
}

static void note_free( note_t* n ) {
    if (!n) return;
    if (n->held) awl_host->notif_hold( awl_host->srv, n->id, 0 );
    awl_host->window_destroy( awl_host->srv, n->win );
    fonts_release( n );
    awl_markup_layout_free( &n->layout );
    awl_markup_layout_free( &n->title );
    awl_markup_free( &n->body );
    awl_markup_free( &n->summary );
    free( n->app );
    for (int i = 0; i < 2 * n->nactions; i++) free( n->actions[i] );
    free( n->actions );
    for (int i = 0; i < 3; i++) free( n->src[i] );
    if (n->img) pixman_image_unref( n->img );
    free( n );
}

static note_t* note_new( awl_notify_t* ns, const awl_notif_t* r ) {
    note_t* n = calloc( 1, sizeof(*n) );
    if (!n || !(n->win = awl_host->window_create( awl_host->srv ))) {
        free( n );
        return NULL;
    }
    n->ns = ns;
    n->id = r->id;
    n->scale = 1;
    if (!fill( ns, n, r )) {
        awl_host->window_destroy( awl_host->srv, n->win );
        free( n );
        return NULL;
    }
    awl_host->window_set_persistent( awl_host->srv, n->win, 1 );
    awl_host->window_set_painter( awl_host->srv, n->win, &painter, n );
    awl_host->window_set_click( awl_host->srv, n->win, click, n );
    awl_host->window_set_hover( n->win, hover, n );
    awl_host->window_set_hidden( n->win, hidden, ns );
    return n;
}

/** whether at stacks down (the top's spots) */
static int downward( int at ) {
    return at == AWL_WINDOW_AT_TOP || at == AWL_WINDOW_AT_TOP_LEFT || at == AWL_WINDOW_AT_TOP_RIGHT;
}

/** a click on "+k more": the menu in the stack's place */
static void more_click( awl_window_t* win, int row, int col, uint32_t button, void* data ) {
    awl_notify_t* ns = data;
    (void)row;
    (void)col;
    if (button == BTN_LEFT) awl_notify_menu_at( ns->menu, awl_host->window_monitor( win ), CFG->at, CFG->dx, CFG->dy );
}

/** the "+k more" window's height for the newest k, shown; 0 if it can't */
static int more_show( awl_notify_t* ns, Monitor* m, int k, int off ) {
    char text[32];
    int x, y, w, h;
    if (!ns->more) {
        if (!(ns->more = awl_host->window_create( awl_host->srv ))) return 0;
        awl_host->window_set_persistent( awl_host->srv, ns->more, 1 );
        awl_host->window_set_click( awl_host->srv, ns->more, more_click, ns );
    }
    snprintf( text, sizeof text, "+%d more", k );
    awl_host->window_set_text( awl_host->srv, ns->more, text );
    awl_host->window_show_at( awl_host->srv, ns->more, m, CFG->at, CFG->dx, CFG->dy + (downward( CFG->at ) ? off : -off) );
    return awl_host->window_box( awl_host->srv, ns->more, &x, &y, &w, &h ) ? h : 0;
}

/** caps n's window to h logical pixels, its frame included, shown at off;
 * returns whether anything of it fits */
static int cap( note_t* n, Monitor* m, int h, int off ) {
    const awl_notify_t* ns = n->ns;
    int x, y, w, wh;
    if (!awl_host->window_box( awl_host->srv, n->win, &x, &y, &w, &wh )) return 0;
    /* the frame as drawn, physical pixels, around measure()'s content */
    const int frame = (int)lroundf( (float)wh * n->scale ) - n->h;
    n->max_h = (int)floorf( (float)h * n->scale ) - frame;
    if (n->max_h < 1) {
        n->max_h = 0;
        return 0;
    }
    awl_host->window_redraw( awl_host->srv, n->win );
    awl_host->window_show_at( awl_host->srv, n->win, m, CFG->at, CFG->dx, CFG->dy + (downward( CFG->at ) ? off : -off) );
    return 1;
}

/** whether n was shown on request: again from the history
 * (:c:enumerator:`AWL_NOTIF_SHOWN`), with :c:func:`awl_notify_reveal`, or as feedback to what
 * the user did (:c:enumerator:`AWL_NOTIF_OSD`) */
static int asked_for( const note_t* n ) {
    return n->revealed || (n->flags & (AWL_NOTIF_SHOWN | AWL_NOTIF_OSD));
}

/** whether n may show: ready (its image came, or not in time), and
 * critical, asked for or not while do-not-disturb */
static int showable( const note_t* n, int dnd ) {
    return n->ready && (!dnd || n->urgency == AWL_NOTIF_CRITICAL || asked_for( n ));
}

/** hides n's window, releasing its hold: the pointer can't leave it now */
static void note_hide( note_t* n ) {
    awl_host->window_hide( awl_host->srv, n->win );
    if (n->held) awl_host->notif_hold( awl_host->srv, n->id, 0 );
    n->held = 0;
}

/** shows the newest max_shown on the selected monitor, one after the
 * other from the corner, as many as its window area has room for: the
 * last one that fits cut to the room left (the body's lines; "…"), the
 * rest hidden behind "+k more", which always fits. Those not showable
 * don't count, nor do OSDs, which show at :c:member:`osd.at
 * <awl_plugin_config_t.osd.at>` instead. An open menu covers them
 * (awl_popup.c). */
static void restack( awl_notify_t* ns ) {
    Monitor* m = awl_host->monitor_selected( awl_host->srv );
    const int down = downward( CFG->at ), max = CFG->max_shown > 0 ? CFG->max_shown : MAX_OPEN;
    const int osd_at = ns->p->plugin_config.osd.at, osd_down = downward( osd_at );
    int osd_off = 0, off = 0, shown = 0, full = 0, base = 0, more_h = -1, x, y, w, h, rx = 0, ry = 0, rw = 0, rh = 0;
    int ready = 0, seen = 0;
    const int dnd = awl_notify_dnd();
    ns->restacking = 1;
    if (m && ns->n) awl_host->window_room( awl_host->srv, ns->v[0]->win, m, &rx, &ry, &rw, &rh );
    for (int i = 0; i < ns->n; i++) ready += showable( ns->v[i], dnd ) && !(ns->v[i]->flags & AWL_NOTIF_OSD);
    for (int i = 0; i < ns->n; i++) {
        note_t* n = ns->v[i];
        if (!showable( n, dnd ) || (!m && (n->flags & AWL_NOTIF_OSD))) {
            note_hide( n );
            continue;
        }
        if (n->flags & AWL_NOTIF_OSD) {
            awl_host->window_show_at( awl_host->srv, n->win, m, osd_at, ns->p->plugin_config.osd.dx,
                    ns->p->plugin_config.osd.dy + (osd_down ? osd_off : -osd_off) );
            if (awl_host->window_box( awl_host->srv, n->win, &x, &y, &w, &h )) osd_off += h + CFG->gap;
            continue;
        }
        seen++;
        if (!m || shown >= max || full) {
            note_hide( n );
            continue;
        }
        if (n->max_h) {
            /* whole again, unless it still doesn't fit */
            n->max_h = 0;
            awl_host->window_redraw( awl_host->srv, n->win );
        }
        awl_host->window_show_at( awl_host->srv, n->win, m, CFG->at, CFG->dx, CFG->dy + (down ? off : -off) );
        if (!awl_host->window_box( awl_host->srv, n->win, &x, &y, &w, &h )) continue;
        if (!shown) base = down ? y : y + h;
        /* from where it belongs (the placement keeps it inside, on top of
         * the others) to the room's far edge */
        const int room = down ? ry + rh - (base + off) : base - off - ry;
        int need = h;
        if (seen < ready) {
            /* what comes after it: at least "+k more" */
            if (more_h < 0) more_h = more_show( ns, m, ns->n, off );
            need += CFG->gap + more_h;
        }
        if (need > room) {
            full = 1;
            /* no less than a line of it (as high as "+k more") */
            if (more_h < 0) more_h = more_show( ns, m, ns->n, off );
            const int left = room - (need - h);
            if (left < more_h || !cap( n, m, left, off ) || !awl_host->window_box( awl_host->srv, n->win, &x, &y, &w, &h )) {
                note_hide( n );
                continue;
            }
        }
        off += h + CFG->gap;
        shown++;
    }
    if (m && shown < ready) more_show( ns, m, ready - shown, off );
    else if (ns->more) awl_host->window_hide( awl_host->srv, ns->more );
    ns->restacking = 0;
}

void awl_notify_changed( awl_notify_t* ns ) {
    const awl_notif_t* open[MAX_OPEN];
    note_t* next[MAX_OPEN];
    if (!ns) return;
    int k = awl_host->notif_list( awl_host->srv, open, MAX_OPEN );
    if (k > MAX_OPEN) k = MAX_OPEN;
    int nn = 0;
    for (int i = 0; i < k; i++) {
        note_t* n = NULL;
        for (int j = 0; j < ns->n; j++)
            if (ns->v[j] && ns->v[j]->id == open[i]->id) {
                n = ns->v[j];
                ns->v[j] = NULL;
                break;
            }
        if (!n) {
            if (!(n = note_new( ns, open[i] ))) continue;
        } else if (n->generation != open[i]->generation) {
            if (fill( ns, n, open[i] )) awl_host->window_redraw( awl_host->srv, n->win );
        }
        next[nn++] = n;
    }
    /* what is left closed */
    for (int j = 0; j < ns->n; j++) note_free( ns->v[j] );
    memcpy( ns->v, next, (size_t)nn * sizeof(*next) );
    ns->n = nn;
    restack( ns );
    awl_notify_menu_changed( ns->menu );
    /* the bar's widget */
    awl_host->redraw_request( awl_host->srv );
}

awl_notify_menu_t* awl_notify_menu( awl_notify_t* ns ) {
    return ns ? ns->menu : NULL;
}

int awl_notify_dnd( void ) {
    awl_dict_val_t v;
    return AWL_HOST_CFG_GET( awl_host, DND_KEY, &v ) == AWL_DICT_OK && v.kind == AWL_DICT_KIND_NUM && v.num;
}

void awl_notify_set_dnd( awl_notify_t* ns, int on, int osd ) {
    awl_dict_val_t v = AWL_DICT_NUM( !!on );
    if (on == awl_notify_dnd()) return;
    if (AWL_HOST_CFG_SET( awl_host, DND_KEY, v ) != AWL_DICT_OK) return;
    awl_log_printf( "notify: do-not-disturb %s\n", on ? "on" : "off" );
    if (ns) {
        if (osd) awl_osd_dnd( ns->p->osd, on );
        restack( ns );
        awl_notify_menu_changed( ns->menu );
    }
    awl_host->redraw_request( awl_host->srv );
}

int awl_notify_count( awl_notify_t* ns, int* critical ) {
    int c = 0, k = 0;
    if (critical) *critical = 0;
    if (!ns) return 0;
    for (int i = 0; i < ns->n; i++) {
        if (ns->v[i]->flags & AWL_NOTIF_OSD) continue;
        c += ns->v[i]->urgency == AWL_NOTIF_CRITICAL;
        k++;
    }
    if (critical) *critical = c;
    return k;
}

int awl_notify_unread( awl_notify_t* ns ) {
    int c = 0;
    if (!ns) return 0;
    for (int i = 0; i < ns->n; i++) c += !asked_for( ns->v[i] );
    return c;
}

int awl_notify_hidden( awl_notify_t* ns, uint32_t id ) {
    const note_t* n = ns ? note_of( ns, id ) : NULL;
    return n && awl_notify_dnd() && n->urgency != AWL_NOTIF_CRITICAL && !asked_for( n );
}

void awl_notify_reveal( awl_notify_t* ns, uint32_t id ) {
    note_t* n = ns ? note_of( ns, id ) : NULL;
    if (!n || asked_for( n )) return;
    n->revealed = 1;
    /* its timeout starts over, as the history's: a hold released does that */
    if (!n->held) {
        awl_host->notif_hold( awl_host->srv, id, 1 );
        awl_host->notif_hold( awl_host->srv, id, 0 );
    }
    restack( ns );
    awl_notify_menu_changed( ns->menu );
    awl_host->redraw_request( awl_host->srv );
}

/** the icons the image thread is done with into ns->icons */
static void bar_icons_take( awl_notify_t* ns ) {
    awl_notify_image_t* done = awl_notify_image_icon_take( ns->img );
    for (awl_notify_image_t* r = done; r; r = r->next)
        for (int i = 0; i < ns->nicons; i++) {
            bar_icon_t* b = &ns->icons[i];
            if (b->serial != r->serial || b->done) continue;
            b->done = 1;
            b->img = r->img;
            b->symbolic = r->symbolic;
            r->img = NULL;
            if (!b->img) awl_wrn_printf( "notify: none of the icons '%s' found at %d px\n", b->names, b->px );
            break;
        }
    awl_notify_image_free( done );
}

static void bar_icon_free( bar_icon_t* b ) {
    if (b->img) pixman_image_unref( b->img );
    free( b->names );
}

static void bar_icons_free( awl_notify_t* ns ) {
    for (int i = 0; i < ns->nicons; i++) bar_icon_free( &ns->icons[i] );
    ns->nicons = 0;
}

pixman_image_t* awl_notify_bar_icon( awl_notify_t* ns, const char* names, int px, int* symbolic ) {
    *symbolic = 0;
    if (!ns || !names || !*names || px < 1) return NULL;
    bar_icons_take( ns );
    for (int i = 0; i < ns->nicons; i++) {
        const bar_icon_t* b = &ns->icons[i];
        if (b->px != px || strcmp( b->names, names )) continue;
        *symbolic = b->symbolic;
        return b->img;
    }
    if (ns->nicons == MAX_BAR_ICONS) {
        bar_icon_free( &ns->icons[0] );
        memmove( ns->icons, ns->icons + 1, (MAX_BAR_ICONS - 1) * sizeof *ns->icons );
        ns->nicons--;
    }
    /* none if it can't be asked for: not asked again */
    char* copy = strdup( names );
    if (!copy) return NULL;
    const uint64_t serial = ++ns->icon_serial;
    const int asked = awl_notify_image_icon_want( ns->img, serial, px, names );
    ns->icons[ns->nicons++] = (bar_icon_t){ .names = copy, .px = px, .serial = serial, .done = !asked };
    return NULL;
}

pixman_image_t* awl_notify_bell( awl_notify_t* ns, int px, int dnd, int* symbolic ) {
    return awl_notify_bar_icon( ns, dnd ? CFG->bell_icon_dnd : CFG->bell_icon, px, symbolic );
}

awl_notify_t* awl_notify_start( awl_plugin_data_t* p ) {
    awl_notify_t* ns = calloc( 1, sizeof *ns );
    if (!ns) return NULL;
    ns->p = p;
    awl_dict_val_t v; /* only the main thread writes it */
    if (AWL_HOST_CFG_GET( awl_host, DND_KEY, &v ) != AWL_DICT_OK)
        AWL_HOST_CFG_SET( awl_host, DND_KEY, AWL_DICT_NUM( CFG->dnd ) );
    ns->img = awl_notify_image_new( p->config.tray.icon_theme );
    ns->menu = awl_notify_menu_new( ns, p );
    ns->timer = awl_host->timer_add( awl_host->srv, restack_timer, ns );
    ns->img_timer = awl_host->timer_add( awl_host->srv, image_timer, ns );
    awl_notify_changed( ns );
    return ns;
}

int awl_notify_stop( awl_notify_t* ns ) {
    if (!ns) return 0;
    awl_notify_menu_stop( ns->menu );
    for (int i = 0; i < ns->n; i++) note_free( ns->v[i] );
    awl_host->window_destroy( awl_host->srv, ns->more );
    awl_host->timer_remove( ns->timer );
    awl_host->timer_remove( ns->img_timer );
    bar_icons_free( ns );
    awl_notify_images_t* img = ns->img;
    free( ns );
    return awl_notify_image_stop( img );
}
