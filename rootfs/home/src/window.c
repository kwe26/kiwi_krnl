/* window.c - a window with the Kiwi GUI library.
 *     cc -o window window.c && ./window
 * Inside the desktop (run it from the Command Prompt as "./window &") it
 * becomes a desktop window; from the text console it uses the whole screen
 * and draws its own classic frame.  Esc, Enter, OK or the close box quits.
 */
#include <stdio.h>
#include <gfx/gfx.h>
#include <gfx/ui.h>

#define CW 312
#define CH 150

static int inside(int px, int py, int x, int y, int w, int h)
{
    return px >= x && px < x + w && py >= y && py < y + h;
}

int main(void)
{
    int ox = 0, oy = 0;                     /* client area origin on our surface */
    if (gfx_open_window("Built by cc inside Kiwi", CW, CH) < 0) {
        if (gfx_open(640, 480) != 0) {
            perror("gfx_open");
            return 1;
        }
        gfx_rect c;
        ui_client(160, 120, CW + 8, CH + 30, &c);
        ox = c.x;
        oy = c.y;
        gfx_cursor_show(1);
    }
    gfx_surface *s = gfx_screen();
    int bx = ox + CW / 2 - 40, by = oy + CH - 44, bw = 80, bh = 26, pressed = 0;
    for (;;) {
        if (!gfx_windowed()) {
            gfx_fill(s, 0, 0, s->w, s->h, UI_DESKTOP);
            ui_window(s, 160, 120, CW + 8, CH + 30, "Built by cc inside Kiwi", 1);
        }
        gfx_fill(s, ox, oy, CW, CH, UI_FACE);
        gfx_text(s, ox + 24, oy + 24, "This program was compiled by", UI_TEXT, GFX_TRANSPARENT, 0);
        gfx_text(s, ox + 24, oy + 44, "TinyCC running on Kiwi itself.", UI_TEXT, GFX_TRANSPARENT, 0);
        ui_button(s, bx, by, bw, bh, "OK", pressed, 1);
        gfx_flush_all();

        gfx_event ev;
        int r = gfx_poll(&ev, -1);
        if (r < 0 || ev.type == EV_CLOSE)
            break;
        if (ev.type == EV_KEY && ev.value && (ev.code == KEY_ESC || ev.code == KEY_ENTER))
            break;
        if (ev.type == EV_MOUSE) {
            int mx, my;
            gfx_mouse(&mx, &my);
            gfx_cursor_move(mx, my);
            int down = ev.buttons & BTN_LEFT;
            if (pressed && !down && inside(mx, my, bx, by, bw, bh))
                break;
            pressed = down && inside(mx, my, bx, by, bw, bh);
        }
    }
    gfx_close();
    puts("window closed");
    return 0;
}
