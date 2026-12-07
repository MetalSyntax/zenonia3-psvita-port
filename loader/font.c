/**
 * @brief Font raster backend for GFA bridge (NexusFont.java).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../lib/stb/stb_truetype.h"

#include "font.h"

extern void game_log(const char *fmt, ...);

static unsigned char *font_blob = NULL;
static stbtt_fontinfo font_info;
static int font_ok = 0;

int gfa_font_init(const char *path) {
    if (font_ok) return 1;

    FILE *f = fopen(path, "rb");
    if (!f) {
        game_log("[FONT] no se pudo abrir %s\n", path);
        return 0;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    font_blob = (unsigned char *) malloc(size);
    if (!font_blob) { fclose(f); return 0; }
    fread(font_blob, 1, size, f);
    fclose(f);

    if (!stbtt_InitFont(&font_info, font_blob,
                        stbtt_GetFontOffsetForIndex(font_blob, 0))) {
        game_log("[FONT] stbtt_InitFont fallo para %s\n", path);
        free(font_blob);
        font_blob = NULL;
        return 0;
    }
    font_ok = 1;
    game_log("[FONT] %s cargada (%ld bytes)\n", path, size);
    return 1;
}

int gfa_font_ready(void) {
    return font_ok;
}

static float px_scale(float px) {
    return stbtt_ScaleForMappingEmToPixels(&font_info, px);
}

int gfa_font_ascent(float px) {
    if (!font_ok) return (int) px;
    int a, d, lg;
    stbtt_GetFontVMetrics(&font_info, &a, &d, &lg);
    return (int) ceilf(a * px_scale(px));
}

int gfa_font_descent(float px) {
    if (!font_ok) return 0;
    int a, d, lg;
    stbtt_GetFontVMetrics(&font_info, &a, &d, &lg);
    return (int) ceilf(-d * px_scale(px)); // d es negativo en stb
}

/* Latin-1 letters NanumGothic lacks (U+00C0-00FF): base letter + mark, both drawn from this same
 * font so they match the rest of the text. Marks: a=acute, g=grave,
 * c=circumflex ^, t=tilde ~, d=diaeresis (two '.'), C=cedilla ','. '-' = not composed. */
static const char latin1_base[] = "AAAAAA-CEEEEIIII-NOOOOO-OUUUUY--";
static const char latin1_mark[] = "gactd--Cgacdgacd-tgactd--gacda--";

static int compose(uint32_t cp, uint32_t *base) {
    if (cp < 0xC0 || cp > 0xFF || cp == 0xD7 || cp == 0xF7) return 0;
    int i = (cp - 0xC0) & 0x1F;
    char m = cp == 0xFF ? 'd' : latin1_mark[i], b = cp == 0xFF ? 'Y' : latin1_base[i];
    if (m == '-' || b == '-') return 0;
    *base = cp >= 0xE0 ? (uint32_t) (b | 0x20) : (uint32_t) b;
    return m;
}

uint32_t gfa_font_fold(uint32_t cp) {
    uint32_t base;
    return compose(cp, &base) ? base : cp;
}

float gfa_font_advance(float px, uint32_t cp) {
    if (!font_ok) return px * 0.6f;
    uint32_t base;
    if (compose(cp, &base)) cp = base;
    int adv, lsb;
    int g = stbtt_FindGlyphIndex(&font_info, (int) cp);
    if (g == 0 && cp != ' ') {
/**
 * @brief Paint.
 * @note See `docs/loader/font.md:78` for detailed design rationale.
 */
        stbtt_GetCodepointHMetrics(&font_info, 0x3000, &adv, &lsb);
        if (adv == 0) stbtt_GetCodepointHMetrics(&font_info, 'M', &adv, &lsb);
    } else {
        stbtt_GetGlyphHMetrics(&font_info, g, &adv, &lsb);
    }
    return adv * px_scale(px);
}

float gfa_font_text_width(float px, const uint32_t *cps, int n) {
    float w = 0.0f;
    for (int i = 0; i < n; i++)
        w += gfa_font_advance(px, cps[i]);
    return w;
}

int gfa_font_break_text(float px, const uint32_t *cps, int n, float max_width) {
    float w = 0.0f;
    int i;
    for (i = 0; i < n; i++) {
        w += gfa_font_advance(px, cps[i]);
        if (w > max_width) break;
    }
    return i;
}

/* Blits glyph @p g with its top-left at (x0, y0); rows above @p clip_top are skipped
 * (dotless i). */
static void blit_glyph(int g, float scale, int x0, int y0, int clip_top,
                       uint32_t *buf, int bw, int bh, uint32_t col_a, uint32_t col_r,
                       uint32_t col_g, uint32_t col_b) {
    int gw, gh, xoff, yoff;
    unsigned char *gray = stbtt_GetGlyphBitmap(&font_info, scale, scale, g, &gw, &gh, &xoff, &yoff);
    if (!gray) return;
    for (int y = 0; y < gh; y++) {
        int dy = y0 + y;
        if (dy < 0 || dy >= bh || dy < clip_top) continue;
        for (int x = 0; x < gw; x++) {
            int dx = x0 + x;
            if (dx < 0 || dx >= bw) continue;
            uint32_t cov = gray[y * gw + x];
            if (!cov) continue;
            uint32_t a = cov * col_a / 255;
            uint32_t old = buf[dy * bw + dx];
            if (a >= old >> 24) /* premultiplied, same as an ARGB_8888 Bitmap */
                buf[dy * bw + dx] = (a << 24) | ((col_r * a / 255) << 16) |
                                    ((col_g * a / 255) << 8) | (col_b * a / 255);
        }
    }
    stbtt_FreeBitmap(gray, NULL);
}

/* Ink box of glyph @p g at @p scale, relative to pen/baseline. */
static void glyph_box(int g, float scale, int *x0, int *y0, int *x1, int *y1) {
    stbtt_GetGlyphBitmapBox(&font_info, g, scale, scale, x0, y0, x1, y1);
}

/* Draws accented letter @p cp (compose() != 0) at pen/baseline. */
static void draw_composed(uint32_t cp, float scale, int px0, int by, uint32_t *buf, int bw, int bh,
                          uint32_t ca, uint32_t cr, uint32_t cg, uint32_t cb) {
    uint32_t base = cp;
    int m = compose(cp, &base);
    int g = stbtt_FindGlyphIndex(&font_info, (int) base);
    float bs = scale;
    int bx0, by0, bx1, by1;
    if (base < 'a' && m != 'C') { /* capitals: the glyph cell has no room above them, so shrink */
        int adv, lsb, x0, y0, x1, y1;
        stbtt_GetGlyphHMetrics(&font_info, g, &adv, &lsb);
        glyph_box(g, scale, &x0, &y0, &x1, &y1);
        bs = scale * 0.78f;
        glyph_box(g, bs, &bx0, &by0, &bx1, &by1);
        px0 += (int) (adv * scale - adv * bs + 1) / 2; /* centered in the full-size advance */
    } else {
        glyph_box(g, scale, &bx0, &by0, &bx1, &by1);
    }
    int clip = -0x7fff, top = by + by0;
    if (base == 'i') { /* dotless: cut the dot off at x-height */
        int x0, y0, x1, y1;
        glyph_box(stbtt_FindGlyphIndex(&font_info, 'x'), scale, &x0, &y0, &x1, &y1);
        clip = top = by + y0;
    }
    blit_glyph(g, bs, px0 + bx0, by + by0, clip, buf, bw, bh, ca, cr, cg, cb);

    /* NanumGothic's ` is an empty glyph: acute/grave are its own / and \ at half size */
    int mc = m == 'a' ? '/' : m == 'g' ? '\\' : m == 'c' ? '^' : m == 't' ? '~' : m == 'd' ? '.' : ',';
    float ms = m == 'a' || m == 'g' ? scale * 0.45f : scale;
    int mg = stbtt_FindGlyphIndex(&font_info, mc);
    int mx0, my0, mx1, my1;
    glyph_box(mg, ms, &mx0, &my0, &mx1, &my1);
    int mw = mx1 - mx0, mh = my1 - my0, cx = px0 + (bx0 + bx1) / 2;
    if (m == 'C') { /* cedilla: comma hanging from the baseline */
        blit_glyph(mg, scale, cx - mw / 2, by, -0x7fff, buf, bw, bh, ca, cr, cg, cb);
        return;
    }
    int y = top - 1 - mh; /* just above the letter... */
    if (y < 0) y = 0;
    if (m == 'd') {
        int gap = mw + 1;
        blit_glyph(mg, scale, cx - gap - mw + 1, y, -0x7fff, buf, bw, bh, ca, cr, cg, cb);
        blit_glyph(mg, scale, cx + gap - 1, y, -0x7fff, buf, bw, bh, ca, cr, cg, cb);
    } else {
        blit_glyph(mg, ms, cx - mw / 2, y, -0x7fff, buf, bw, bh, ca, cr, cg, cb);
    }
}

float gfa_font_draw_line(float px, const uint32_t *cps, int n,
                         uint32_t *buf, int bw, int bh,
                         float pen_x, float baseline_y, uint32_t color) {
    if (!font_ok || !buf) return 0.0f;

    float scale = px_scale(px);
    float start_x = pen_x;

    uint32_t col_a = (color >> 24) & 0xff;
    uint32_t col_r = (color >> 16) & 0xff;
    uint32_t col_g = (color >> 8) & 0xff;
    uint32_t col_b = color & 0xff;
    if (col_a == 0) col_a = 255; // el motor a veces manda 0x00RRGGBB

    for (int i = 0; i < n; i++) {
        uint32_t base;
        if (compose(cps[i], &base)) {
            draw_composed(cps[i], scale, (int) (pen_x + 0.5f), (int) (baseline_y + 0.5f),
                          buf, bw, bh, col_a, col_r, col_g, col_b);
            pen_x += gfa_font_advance(px, cps[i]);
            continue;
        }
        int g = stbtt_FindGlyphIndex(&font_info, (int) cps[i]);
        int adv, lsb;
        if (g != 0) {
            stbtt_GetGlyphHMetrics(&font_info, g, &adv, &lsb);
            int gw, gh, xoff, yoff;
            unsigned char *gray = stbtt_GetGlyphBitmap(&font_info, scale, scale,
                                                       g, &gw, &gh, &xoff, &yoff);
            if (gray) {
                int gx0 = (int) (pen_x + 0.5f) + xoff;
                int gy0 = (int) (baseline_y + 0.5f) + yoff;
                for (int y = 0; y < gh; y++) {
                    int dy = gy0 + y;
                    if (dy < 0 || dy >= bh) continue;
                    for (int x = 0; x < gw; x++) {
                        int dx = gx0 + x;
                        if (dx < 0 || dx >= bw) continue;
                        uint32_t cov = gray[y * gw + x];
                        if (!cov) continue;
                        uint32_t a = cov * col_a / 255;
                        uint32_t old = buf[dy * bw + dx];
                        uint32_t old_a = old >> 24;
                        if (a >= old_a) {
/**
 * @brief Premultiplied, same as an ARGB_8888 Bitmap.
 */
                            buf[dy * bw + dx] = (a << 24) |
                                                ((col_r * a / 255) << 16) |
                                                ((col_g * a / 255) << 8) |
                                                (col_b * a / 255);
                        }
                    }
                }
                stbtt_FreeBitmap(gray, NULL);
            }
            pen_x += adv * scale;
        } else {
            pen_x += gfa_font_advance(px, cps[i]);
        }
    }
    return pen_x - start_x;
}
