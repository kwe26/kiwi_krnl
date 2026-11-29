/* Fluent controls with automatic classic Windows-95/Kiwi fallback. */
#include <gfx/ui.h>
#include <string.h>

static int modern(void) { return gfx_gpu_driver_active(); }
static gfx_color ui_face(void) { return modern() ? UI_FACE : GFX_SILVER; }
static gfx_color ui_text(void) { return modern() ? UI_TEXT : GFX_BLACK; }
static gfx_color ui_field_color(void) { return modern() ? UI_FIELD : GFX_WHITE; }
static int ui_border(void) { return modern() ? UI_BORDER : 4; }
static int ui_title(void) { return modern() ? UI_TITLE_H : 18; }

static void edge(gfx_surface *s, int x, int y, int w, int h, gfx_color tl, gfx_color br)
{
    gfx_hline(s, x, y, w - 1, tl); gfx_vline(s, x, y, h - 1, tl);
    gfx_hline(s, x, y + h - 1, w, br); gfx_vline(s, x + w - 1, y, h, br);
}

void ui_bevel(gfx_surface *s, int x, int y, int w, int h, int style)
{
    if (!modern()) {
        switch (style) {
        case UI_RAISED: edge(s, x, y, w, h, GFX_WHITE, GFX_GRAY); break;
        case UI_SUNKEN: edge(s, x, y, w, h, GFX_GRAY, GFX_WHITE); break;
        case UI_BUTTON_UP: edge(s, x, y, w, h, GFX_WHITE, GFX_BLACK); edge(s, x + 1, y + 1, w - 2, h - 2, 0xDFDFDF, GFX_GRAY); break;
        case UI_BUTTON_DOWN: edge(s, x, y, w, h, GFX_BLACK, GFX_WHITE); edge(s, x + 1, y + 1, w - 2, h - 2, GFX_GRAY, 0xDFDFDF); break;
        case UI_FIELD_EDGE: edge(s, x, y, w, h, GFX_GRAY, GFX_WHITE); edge(s, x + 1, y + 1, w - 2, h - 2, GFX_BLACK, 0xDFDFDF); break;
        case UI_WINDOW_EDGE: edge(s, x, y, w, h, 0xDFDFDF, GFX_BLACK); edge(s, x + 1, y + 1, w - 2, h - 2, GFX_WHITE, GFX_GRAY); break;
        case UI_GROOVE: gfx_frame(s, x, y, w - 1, h - 1, GFX_GRAY); gfx_frame(s, x + 1, y + 1, w - 1, h - 1, GFX_WHITE); break;
        } return;
    }
    switch (style) {
    case UI_RAISED: gfx_hline(s, x, y, w, UI_HILIGHT); break;
    case UI_SUNKEN: case UI_FIELD_EDGE: gfx_round_frame(s, x, y, w, h, UI_OUTLINE, 3); break;
    case UI_BUTTON_UP: case UI_BUTTON_DOWN: gfx_round_frame(s, x, y, w, h, style == UI_BUTTON_DOWN ? UI_ACCENT : UI_OUTLINE, 4); break;
    case UI_WINDOW_EDGE: gfx_round_frame(s, x, y, w, h, UI_OUTLINE, 8); break;
    case UI_GROOVE: gfx_round_frame(s, x, y, w, h, UI_OUTLINE, 3); break;
    }
}

static const char *const glyphs[] = {
    [UI_GLYPH_CLOSE] = "11....11" ".11..11." "..1111.." "...11..." "..1111.." ".11..11." "11....11" "........",
    [UI_GLYPH_MIN] = "........" "........" "........" "........" "........" "........" "111111.." "111111..",
    [UI_GLYPH_MAX] = "11111111" "11111111" "1......1" "1......1" "1......1" "1......1" "11111111" "........",
    [UI_GLYPH_UP] = "........" "...1...." "..111..." ".11111.." "1111111." "........" "........" "........",
    [UI_GLYPH_DOWN] = "........" "1111111." ".11111.." "..111..." "...1...." "........" "........" "........",
    [UI_GLYPH_LEFT] = "....1..." "...11..." "..111..." ".1111..." "..111..." "...11..." "....1..." "........",
    [UI_GLYPH_RIGHT] = ".1......" ".11....." ".111...." ".1111..." ".111...." ".11....." ".1......" "........",
    [UI_GLYPH_CHECK] = "......1." ".....11." "1...111." "11.111.." "11111..." ".111...." "..1....." "........",
};

void ui_glyph(gfx_surface *s, int x, int y, int glyph, gfx_color c) { gfx_color pal[2] = { 0, c }; gfx_bitmap(s, x, y, 8, 8, glyphs[glyph], pal); }

static void caption_button(gfx_surface *s, int x, int y, int glyph, int hot)
{
    if (!modern()) {
        gfx_fill(s, x, y, 16, 14, ui_face()); edge(s, x, y, 16, 14, GFX_WHITE, GFX_BLACK);
        edge(s, x + 1, y + 1, 14, 12, 0xDFDFDF, GFX_GRAY); ui_glyph(s, x + 4, y + 3, glyph, GFX_BLACK); return;
    }
    gfx_color bg = hot ? (glyph == UI_GLYPH_CLOSE ? GFX_RED : UI_HOVER) : UI_FACE;
    gfx_round_blend(s, x + 7, y + 4, 32, 24, bg, hot ? 255 : 0, 4); ui_glyph(s, x + 19, y + 12, glyph, hot ? GFX_WHITE : UI_TEXT);
}

void ui_client(int x, int y, int w, int h, gfx_rect *c)
{
    int border = ui_border(), title = ui_title();
    c->x = x + border; c->y = y + border + title; c->w = w - 2 * border; c->h = h - 2 * border - title;
}

void ui_window(gfx_surface *s, int x, int y, int w, int h, const char *title, int active)
{
    int border = ui_border(), title_h = ui_title();
    if (modern()) {
        gfx_round_blend(s, x, y, w, h, UI_WINDOW, active ? 220 : 190, 8); gfx_round_frame(s, x, y, w, h, UI_OUTLINE, 8);
        int ty = y + border, tw = w - 2 * border;
        gfx_rect saved = s->clip; gfx_clip(s, x + 8, ty, tw - 46 * 3 - 8, title_h);
        int x0 = s->clip.x > saved.x ? s->clip.x : saved.x, y0 = s->clip.y > saved.y ? s->clip.y : saved.y;
        int x1 = s->clip.x + s->clip.w < saved.x + saved.w ? s->clip.x + s->clip.w : saved.x + saved.w;
        int y1 = s->clip.y + s->clip.h < saved.y + saved.h ? s->clip.y + saved.h : saved.y + saved.h;
        s->clip = (gfx_rect){ x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0 };
        gfx_text(s, x + 8, ty + 8, title, active ? UI_TITLE_TEXT : UI_DISABLED, GFX_TRANSPARENT, 0); s->clip = saved;
        caption_button(s, x + w - 138, ty, UI_GLYPH_MIN, 0); caption_button(s, x + w - 92, ty, UI_GLYPH_MAX, 0); caption_button(s, x + w - 46, ty, UI_GLYPH_CLOSE, 0);
    } else {
        gfx_fill(s, x, y, w, h, ui_face()); ui_bevel(s, x, y, w, h, UI_WINDOW_EDGE);
        int tx = x + border, ty = y + border, tw = w - 2 * border;
        gfx_color tc1 = active ? GFX_NAVY : GFX_GRAY, tc2 = active ? 0x1084D0 : 0xB5B5B5;
        gfx_gradient(s, tx, ty, tw, title_h, tc1, tc2);
        gfx_rect saved = s->clip; gfx_clip(s, tx, ty, tw - 40, title_h);
        int x0 = s->clip.x > saved.x ? s->clip.x : saved.x, y0 = s->clip.y > saved.y ? s->clip.y : saved.y;
        int x1 = s->clip.x + s->clip.w < saved.x + saved.w ? s->clip.x + s->clip.w : saved.x + saved.w;
        int y1 = s->clip.y + s->clip.h < saved.y + saved.h ? s->clip.y + saved.h : saved.y + saved.h;
        s->clip = (gfx_rect){ x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0 };
        gfx_text(s, tx + 4, ty + 1, title, active ? GFX_WHITE : GFX_SILVER, GFX_TRANSPARENT, GFX_BOLD); s->clip = saved;
        caption_button(s, x + w - 5 - 16, ty + 2, UI_GLYPH_CLOSE, 0); caption_button(s, x + w - 5 - 16 - 18, ty + 2, UI_GLYPH_MIN, 0);
    }
}

int ui_window_hit(int x, int y, int w, int h, int px, int py)
{
    if (px < x || py < y || px >= x + w || py >= y + h) return 0;
    int border = ui_border(), title_h = ui_title(), ty = y + border;
    if (modern()) {
        if (py >= ty && py < ty + title_h) {
            if (px >= x + w - 46) return 2; if (px >= x + w - 92) return 7; if (px >= x + w - 138) return 6;
        }
    } else if (py >= ty + 2 && py < ty + 16) {
        if (px >= x + w - 5 - 16 && px < x + w - 5) return 2; if (px >= x + w - 5 - 34 && px < x + w - 5 - 18) return 6;
    }
    if (px >= x + w - 12 && py >= y + h - 12) return 5;
    if (py >= ty && py < ty + title_h && px >= x + border && px < x + w - border) return 1;
    gfx_rect c; ui_client(x, y, w, h, &c);
    if (px >= c.x && py >= c.y && px < c.x + c.w && py < c.y + c.h) return 3; return 4;
}

void ui_button(gfx_surface *s, int x, int y, int w, int h, const char *label, int pressed, int focused)
{
    if (!modern()) {
        gfx_fill(s, x, y, w, h, ui_face()); ui_bevel(s, x, y, w, h, pressed ? UI_BUTTON_DOWN : UI_BUTTON_UP);
        int tw = gfx_text_width(label), tx = x + (w - tw) / 2 + (pressed ? 1 : 0), ty = y + (h - GFX_FONT_H) / 2 + (pressed ? 1 : 0);
        gfx_text(s, tx, ty, label, ui_text(), GFX_TRANSPARENT, 0);
        if (focused) { for (int i = x + 4; i < x + w - 4; i += 2) { gfx_pixel(s, i, y + 4, GFX_BLACK); gfx_pixel(s, i, y + h - 5, GFX_BLACK); } for (int j = y + 4; j < y + h - 4; j += 2) { gfx_pixel(s, x + 4, j, GFX_BLACK); gfx_pixel(s, x + w - 5, j, GFX_BLACK); } }
        return;
    }
    gfx_round_blend(s, x, y, w, h, pressed ? UI_ACCENT : UI_FIELD, pressed ? 255 : 150, 4);
    gfx_round_frame(s, x, y, w, h, pressed || focused ? UI_ACCENT : UI_OUTLINE, 4);
    int tw = gfx_text_width(label), tx = x + (w - tw) / 2, ty = y + (h - GFX_FONT_H) / 2;
    gfx_text(s, tx, ty, label, pressed ? UI_SELECT_TEXT : UI_TEXT, GFX_TRANSPARENT, 0);
    if (focused && !pressed && h >= 8) gfx_hline(s, x + 4, y + h - 3, w - 8, UI_ACCENT);
}

void ui_field(gfx_surface *s, int x, int y, int w, int h)
{
    if (!modern()) { gfx_fill(s, x, y, w, h, ui_field_color()); ui_bevel(s, x, y, w, h, UI_FIELD_EDGE); return; }
    gfx_round_blend(s, x, y, w, h, UI_FIELD, 235, 4); gfx_round_frame(s, x, y, w, h, UI_OUTLINE, 4);
}

void ui_checkbox(gfx_surface *s, int x, int y, const char *label, int checked)
{
    if (!modern()) { ui_field(s, x, y + 1, 13, 13); if (checked) ui_glyph(s, x + 3, y + 4, UI_GLYPH_CHECK, GFX_BLACK); gfx_text(s, x + 19, y, label, ui_text(), GFX_TRANSPARENT, 0); return; }
    gfx_round_blend(s, x, y + 1, 13, 13, checked ? UI_ACCENT : UI_FIELD, checked ? 255 : 220, 3);
    gfx_round_frame(s, x, y + 1, 13, 13, checked ? UI_ACCENT : UI_OUTLINE, 3); if (checked) ui_glyph(s, x + 3, y + 4, UI_GLYPH_CHECK, GFX_WHITE);
    gfx_text(s, x + 19, y, label, UI_TEXT, GFX_TRANSPARENT, 0);
}

void ui_scrollbar(gfx_surface *s, int x, int y, int len, int vertical, int total, int visible, int pos)
{
    int b = UI_SCROLL_W, bx2 = vertical ? x : x + len - b, by2 = vertical ? y + len - b : y;
    if (!modern()) {
        gfx_color face = ui_face();
        if (vertical) gfx_dither(s, x, y + b, b, len - 2 * b, face, GFX_WHITE); else gfx_dither(s, x + b, y, len - 2 * b, b, face, GFX_WHITE);
        gfx_fill(s, x, y, b, b, face); ui_bevel(s, x, y, b, b, UI_BUTTON_UP); ui_glyph(s, x + 4, y + 4, vertical ? UI_GLYPH_UP : UI_GLYPH_LEFT, GFX_BLACK);
        gfx_fill(s, bx2, by2, b, b, face); ui_bevel(s, bx2, by2, b, b, UI_BUTTON_UP); ui_glyph(s, bx2 + 4, by2 + 4, vertical ? UI_GLYPH_DOWN : UI_GLYPH_RIGHT, GFX_BLACK);
    } else {
        gfx_round_blend(s, x, y, vertical ? b : len, vertical ? len : b, UI_FACE, 80, 3); gfx_round_blend(s, x, y, b, b, UI_FACE, 120, 3);
        ui_glyph(s, x + 2, y + 4, vertical ? UI_GLYPH_UP : UI_GLYPH_LEFT, UI_TEXT); gfx_round_blend(s, bx2, by2, b, b, UI_FACE, 120, 3); ui_glyph(s, bx2 + 2, by2 + 4, vertical ? UI_GLYPH_DOWN : UI_GLYPH_RIGHT, UI_TEXT);
    }
    int track = len - 2 * b; if (total <= visible || track < 8) return;
    int th = track * visible / total; if (th < 8) th = 8; int maxpos = total - visible; if (pos > maxpos) pos = maxpos; if (pos < 0) pos = 0; int off = (track - th) * pos / maxpos;
    if (!modern()) {
        if (vertical) { gfx_fill(s, x, y + b + off, b, th, ui_face()); ui_bevel(s, x, y + b + off, b, th, UI_BUTTON_UP); }
        else { gfx_fill(s, x + b + off, y, th, b, ui_face()); ui_bevel(s, x + b + off, y, th, b, UI_BUTTON_UP); }
    } else if (vertical) gfx_round_blend(s, x + 2, y + b + off, b - 4, th, UI_DISABLED, 180, 3);
    else gfx_round_blend(s, x + b + off, y + 2, th, b - 4, UI_DISABLED, 180, 3);
}

void ui_progress(gfx_surface *s, int x, int y, int w, int h, int permille)
{
    if (permille < 0) permille = 0; if (permille > 1000) permille = 1000; int inner = w - 4, filled = inner * permille / 1000;
    if (!modern()) { gfx_fill(s, x, y, w, h, ui_face()); ui_bevel(s, x, y, w, h, UI_SUNKEN); for (int bx = 0; bx + 2 < filled; bx += 10) { int bw = filled - bx < 8 ? filled - bx : 8; gfx_fill(s, x + 2 + bx, y + 2, bw, h - 4, GFX_NAVY); } return; }
    gfx_round_blend(s, x, y, w, h, UI_FIELD, 220, 3); gfx_round_frame(s, x, y, w, h, UI_OUTLINE, 3); if (filled > 0) gfx_round_blend(s, x + 2, y + 2, filled, h - 4, UI_ACCENT, 255, 3);
}

void ui_groupbox(gfx_surface *s, int x, int y, int w, int h, const char *label)
{
    ui_bevel(s, x, y + 7, w, h - 7, UI_GROOVE);
    if (label && *label) { int tw = gfx_text_width(label); gfx_fill(s, x + 8, y, tw + 4, GFX_FONT_H, ui_face()); gfx_text(s, x + 10, y, label, ui_text(), GFX_TRANSPARENT, 0); }
}