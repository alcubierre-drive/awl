#include "awl_window_draw.h"

#include <limits.h>
#include <math.h>
#include <string.h>

/** 0xRRGGBBAA as premultiplied floats, 0..1 */
static void unpack( uint32_t c, float out[4] ) {
    float a = (float)(c & 0xff) / 255.f;
    out[0] = (float)((c >> 24) & 0xff) / 255.f * a;
    out[1] = (float)((c >> 16) & 0xff) / 255.f * a;
    out[2] = (float)((c >> 8) & 0xff) / 255.f * a;
    out[3] = a;
}

/** the frame's pixel of coverages ci (inside the border) and kb (the border) */
static uint32_t frame_pixel( const float b[4], const float g[4], float kb, float ci ) {
    float out[4];
    for (int k = 0; k < 4; k++)
        out[k] = fminf( b[k] * kb + g[k] * ci, 1 );
    return (uint32_t)lroundf( out[3] * 255 ) << 24 | (uint32_t)lroundf( out[0] * 255 ) << 16 |
           (uint32_t)lroundf( out[1] * 255 ) << 8 | (uint32_t)lroundf( out[2] * 255 );
}

/** The background: bg inside the border, the border around it. Inside
 * the inner edge's straight parts every pixel is bg whole (both shapes
 * cover it), so only the band along the edges and the corners take the
 * coverage, the rest is one value. */
static void draw_frame( uint32_t* data, size_t stride, int w, int h, float bw, float r, uint32_t bg, uint32_t border ) {
    float b[4], g[4];
    unpack( bg, g );
    unpack( border, b );
    float ri = fmaxf( r - bw, 0 );
    const uint32_t solid = frame_pixel( b, g, 0, 1 );
    for (int y = 0; y < h; y++) {
        uint32_t* row = (uint32_t*)((char*)data + (size_t)y * stride);
        const float py = (float)y + 0.5f;
        /* the run every pixel of which is bg whole */
        int s0, s1;
        if (!awl_shape_inside( bw, (float)w - 2 * bw, (float)h - 2 * bw, ri, py - bw, &s0, &s1 )) s0 = w, s1 = w - 1;
        for (int x = 0; x < w; x++) {
            if (x == s0) {
                for (; x <= s1; x++) row[x] = solid;
                if (x >= w) break;
            }
            float px = (float)x + 0.5f;
            float co = awl_shape_coverage( px, py, (float)w, (float)h, r );
            float ci = bw > 0 ? awl_shape_coverage( px - bw, py - bw, (float)w - 2 * bw, (float)h - 2 * bw, ri ) : co;
            row[x] = frame_pixel( b, g, co - ci, ci );
        }
    }
}

/** calls f for each cell of text with its row and column; from the last
 * column of :c:macro:`AWL_WINDOW_MAX_COLUMNS` on, the rest of the row is one cell */
static void each_cell( const char* text, void (*f)( void* data, int row, int col, const char* s, size_t n ),
                       void* data ) {
    int row = 0, col = 0;
    for (const char* p = text;;) {
        size_t n = strcspn( p, col == AWL_WINDOW_MAX_COLUMNS - 1 ? "\n" : "\t\n" );
        char sep = p[n];
        f( data, row, col, p, n );
        if (!sep) break;
        p += n + 1;
        if (sep == '\n') {
            row++;
            col = 0;
        } else
            col++;
    }
}

/** each_cell()'s data: the layout being made or painted, and how */
typedef struct {
    awl_window_layout_t* L;
    const awl_window_layout_t* cL;
    pixman_image_t* pix;
    struct fcft_font* font;
    uint32_t fg;
} cells_t;

static void measure_cell( void* data, int row, int col, const char* s, size_t n ) {
    cells_t* C = data;
    awl_window_layout_t* L = C->L;
    char buf[1024];
    if (row >= L->max_rows) return;
    if (n >= sizeof buf) n = sizeof buf - 1;
    memcpy( buf, s, n );
    buf[n] = 0;
    int w = (int)awl_draw_text_width( C->font, buf );
    if (w > L->widths[col]) L->widths[col] = w;
    if (col + 1 > L->ncols) L->ncols = col + 1;
    if (row + 1 > L->nrows) L->nrows = row + 1;
}

static void draw_cell( void* data, int row, int col, const char* s, size_t n ) {
    cells_t* C = data;
    const awl_window_layout_t* L = C->cL;
    char buf[1024];
    if (!n || row >= L->max_rows) return;
    if (n >= sizeof buf) n = sizeof buf - 1;
    memcpy( buf, s, n );
    buf[n] = 0;
    int x = L->x0;
    for (int c = 0; c < col; c++) x += L->widths[c] + L->column_spacing;
    int h = C->font->height;
    awl_draw_text_over( C->pix, C->font, x, L->y0 + row * (h + L->row_spacing), (unsigned)L->widths[col], (unsigned)h,
                        buf, C->fg );
}

int awl_window_layout( awl_window_layout_t* L, const char* text, const awl_window_style_t* style,
                       struct fcft_font* font, float s, int max_w, int max_h ) {
    *L = (awl_window_layout_t){ .max_rows = INT_MAX };
    if (!font) return 0;
    if (!text) text = "";
    const int fh = L->fh = font->height;
    L->column_spacing = (int)lroundf( fmaxf( (float)style->column_spacing, 0 ) * s );
    L->row_spacing = (int)lroundf( fmaxf( (float)style->row_spacing, 0 ) * s );
    L->border_width = (int)lroundf( fmaxf( (float)style->border_width, 0 ) * s );
    L->radius = fmaxf( (float)style->radius, 0 ) * s;
    L->x0 = L->y0 = awl_window_inset( style, s );

    /* taller than allowed: the rows that fit, the last of them an ellipsis */
    int rows = 1;
    for (const char* p = text; *p; p++) rows += *p == '\n';
    const int fit = (max_h - 2 * L->y0 + L->row_spacing) / (fh + L->row_spacing);
    if (fit < 1) return 0;
    L->cut = rows > fit;
    if (L->cut) L->max_rows = fit - 1;
    cells_t C = { .L = L, .font = font };
    each_cell( text, measure_cell, &C );
    if (L->cut) {
        int ew = (int)awl_draw_text_width( font, AWL_WINDOW_ELLIPSIS );
        if (L->ncols < 1) L->ncols = 1;
        if (ew > L->widths[0]) L->widths[0] = ew;
        L->nrows = fit;
    }

    int width = 2 * L->x0 + (L->ncols - 1) * L->column_spacing;
    for (int c = 0; c < L->ncols; c++) width += L->widths[c];
    int height = 2 * L->y0 + L->nrows * fh + (L->nrows - 1) * L->row_spacing;
    /* wider than allowed: the last column is cut off */
    if (width > max_w) {
        L->widths[L->ncols - 1] -= width - max_w;
        if (L->widths[L->ncols - 1] < 0) L->widths[L->ncols - 1] = 0;
        width = max_w;
    }
    if (width <= 0 || height <= 0) return 0;
    L->width = width;
    L->height = height;
    return 1;
}

int awl_window_inset( const awl_window_style_t* style, float s ) {
    return (int)lroundf( fmaxf( (float)style->border_width, 0 ) * s ) +
           (int)lroundf( fmaxf( (float)style->padding, 0 ) * s );
}

int awl_window_layout_frame( awl_window_layout_t* L, const awl_window_style_t* style, float s, int content_w,
                             int content_h ) {
    *L = (awl_window_layout_t){ 0 };
    if (content_w <= 0 || content_h <= 0) return 0;
    L->border_width = (int)lroundf( fmaxf( (float)style->border_width, 0 ) * s );
    L->radius = fmaxf( (float)style->radius, 0 ) * s;
    L->x0 = L->y0 = awl_window_inset( style, s );
    L->width = content_w + 2 * L->x0;
    L->height = content_h + 2 * L->y0;
    return 1;
}

void awl_window_paint_frame( const awl_window_layout_t* L, const awl_window_style_t* style, uint32_t* data,
                             int32_t stride ) {
    draw_frame( data, (size_t)stride, L->width, L->height, (float)L->border_width, L->radius,
                style->bg, style->border );
}

/** c over the w x h box at x, y of data, clipped to the image */
static void blend_rect( uint32_t* data, int32_t stride, int iw, int ih, int x, int y, int w, int h, uint32_t c ) {
    float f[4];
    unpack( c, f );
    for (int yy = y < 0 ? 0 : y; yy < y + h && yy < ih; yy++) {
        uint32_t* row = (uint32_t*)((char*)data + (size_t)yy * stride);
        for (int xx = x < 0 ? 0 : x; xx < x + w && xx < iw; xx++) {
            uint32_t d = row[xx], out = 0;
            /* ARGB8888, premultiplied: out = c + d * (1 - c.alpha) */
            const int shift[4] = { 16, 8, 0, 24 };
            for (int k = 0; k < 4; k++) {
                float v = f[k] * 255 + (float)((d >> shift[k]) & 0xff) * (1 - f[3]);
                out |= (uint32_t)lroundf( fminf( v, 255 ) ) << shift[k];
            }
            row[xx] = out;
        }
    }
}

int awl_window_cell_box( const awl_window_layout_t* L, int row, int col, int* x, int* y, int* w, int* h ) {
    if (row < 0 || row >= L->nrows || col < 0 || col >= L->ncols) return 0;
    *x = L->x0;
    for (int c = 0; c < col; c++) *x += L->widths[c] + L->column_spacing;
    *w = L->widths[col] + (col < L->ncols - 1 ? L->column_spacing : 0);
    *y = L->y0 + row * (L->fh + L->row_spacing);
    *h = L->fh + (row < L->nrows - 1 ? L->row_spacing : 0);
    return 1;
}

int awl_window_cell_at( const awl_window_layout_t* L, int px, int py, int* row, int* col ) {
    *row = *col = -1;
    if (px < L->x0 || py < L->y0 || px >= L->width - L->x0 || py >= L->height - L->y0) return 0;
    int r = (py - L->y0) / (L->fh + L->row_spacing), c = 0, x = L->x0;
    if (r >= L->nrows) return 0;
    while (c < L->ncols - 1 && px >= x + L->widths[c] + L->column_spacing) x += L->widths[c++] + L->column_spacing;
    *row = r;
    *col = c;
    return 1;
}

void awl_window_paint( const awl_window_layout_t* L, const char* text, const awl_window_style_t* style,
                       struct fcft_font* font, int highlight_row, uint32_t* data, int32_t stride ) {
    int hx, hy, hw, hh;
    if (!text) text = "";
    draw_frame( data, (size_t)stride, L->width, L->height, (float)L->border_width, L->radius,
                style->bg, style->border );
    /* the row's band, across the padding up to halfway to the border and
     * half the row gap above and below */
    if (awl_window_cell_box( L, highlight_row, 0, &hx, &hy, &hw, &hh )) {
        const int inset = (L->border_width + L->x0) / 2;
        blend_rect( data, stride, L->width, L->height, inset, hy - L->row_spacing / 2, L->width - 2 * inset,
                    L->fh + L->row_spacing, style->highlight );
    }
    pixman_image_t* pix = font ? awl_draw_image( (unsigned)L->width, (unsigned)L->height, data, stride ) : NULL;
    if (!pix) return;
    cells_t C = { .cL = L, .pix = pix, .font = font, .fg = style->fg };
    each_cell( text, draw_cell, &C );
    if (L->cut)
        awl_draw_text_over( pix, font, L->x0, L->y0 + L->max_rows * (font->height + L->row_spacing),
                            (unsigned)L->widths[0], (unsigned)font->height, AWL_WINDOW_ELLIPSIS, style->fg );
    pixman_image_unref( pix );
}

int awl_window_margin( int margin, int extent ) {
    if (margin < 0 || extent <= 0) return 0;
    return margin < extent / 4 ? margin : extent / 4;
}

void awl_window_place( int mon_x, int mon_w, int area_y, int area_h, int lw, int lh, int center_x, int top, int margin,
                       int* x, int* y ) {
    int mx = awl_window_margin( margin, mon_w ), my = awl_window_margin( margin, area_h );
    /* what fits beside, and between the area's edge and the window */
    if (mx > (mon_w - lw) / 2) mx = lw < mon_w ? (mon_w - lw) / 2 : 0;
    if (my > area_h - lh) my = lh < area_h ? area_h - lh : 0;
    int dx = center_x - lw / 2;
    if (dx > mon_w - lw - mx) dx = mon_w - lw - mx;
    if (dx < mx) dx = mx;
    *x = mon_x + dx;
    *y = top ? area_y + my : area_y + area_h - lh - my;
}

void awl_window_place_beside( int mon_x, int mon_w, int area_y, int area_h, int lw, int lh, int ax, int ay, int aw,
                              int left, int margin, int* x, int* y ) {
    int mx = awl_window_margin( margin, mon_w ), my = awl_window_margin( margin, area_h );
    if (mx > (mon_w - lw) / 2) mx = lw < mon_w ? (mon_w - lw) / 2 : 0;
    if (my > (area_h - lh) / 2) my = lh < area_h ? (area_h - lh) / 2 : 0;
    const int right = mon_x + mon_w - mx - (ax + aw);
    const int room_left = ax - (mon_x + mx);
    int go_left;
    if (lw <= (left ? room_left : right)) go_left = left;
    else if (lw <= (left ? right : room_left)) go_left = !left;
    else go_left = room_left > right;
    *x = go_left ? ax - lw : ax + aw;
    if (*x > mon_x + mon_w - mx - lw) *x = mon_x + mon_w - mx - lw;
    if (*x < mon_x + mx) *x = mon_x + mx;
    *y = ay;
    if (*y > area_y + area_h - my - lh) *y = area_y + area_h - my - lh;
    if (*y < area_y + my) *y = area_y + my;
}

void awl_window_place_at( int mon_x, int mon_w, int area_y, int area_h, int lw, int lh, int at, int dx, int dy,
                          int margin, int* x, int* y ) {
    const int mx = awl_window_margin( margin, mon_w ), my = awl_window_margin( margin, area_h );
    int px, py;
    switch (at) {
    case AWL_WINDOW_AT_LEFT:
    case AWL_WINDOW_AT_TOP_LEFT:
    case AWL_WINDOW_AT_BOTTOM_LEFT:
        px = mx;
        break;
    case AWL_WINDOW_AT_RIGHT:
    case AWL_WINDOW_AT_TOP_RIGHT:
    case AWL_WINDOW_AT_BOTTOM_RIGHT:
        px = mon_w - mx - lw;
        break;
    default:
        px = (mon_w - lw) / 2;
        break;
    }
    switch (at) {
    case AWL_WINDOW_AT_CENTER:
    case AWL_WINDOW_AT_LEFT:
    case AWL_WINDOW_AT_RIGHT:
        py = (area_h - lh) / 2;
        break;
    case AWL_WINDOW_AT_BOTTOM:
    case AWL_WINDOW_AT_BOTTOM_LEFT:
    case AWL_WINDOW_AT_BOTTOM_RIGHT:
        py = area_h - my - lh;
        break;
    default:
        py = my;
        break;
    }
    px += dx;
    py += dy;
    if (px > mon_w - lw) px = mon_w - lw;
    if (px < 0) px = 0;
    if (py > area_h - lh) py = area_h - lh;
    if (py < 0) py = 0;
    *x = mon_x + px;
    *y = area_y + py;
}
