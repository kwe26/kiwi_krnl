/*
 * gfxdemo: the C GUI headers in action - a classic window with widgets.
 *
 * Inside the desktop it opens as a desktop window (gfx_open_window);
 * from the text console it takes the whole screen and draws its own
 * frame.  Move the mouse, click the buttons; Esc, Quit or the close box exits.
 */
#include <stdio.h>
#include <gfx/gfx.h>
#include <gfx/ui.h>
#include <kiwi/kiwi.h>

#define CW 432          /* client area size */
#define CH 270

static int ox, oy;      /* where the client area starts on our surface */
static int pressed, checked = 1, clicks;

static void paint(void)
{
    gfx_surface *s = gfx_screen();
    if (!gfx_windowed()) {              /* full screen: our own desktop and frame */
        gfx_fill(s, 0, 0, s->w, s->h, UI_DESKTOP);
        ui_window(s, 180, 120, 440, 300, "gfxdemo - C GUI headers", 1);
    }
    gfx_fill(s, ox, oy, CW, CH, UI_FACE);
    gfx_text(s, ox + 12, oy + 10, "Drawn with <gfx/gfx.h> and <gfx/ui.h>", UI_TEXT, GFX_TRANSPARENT, 0);
    ui_groupbox(s, ox + 10, oy + 36, 250, 120, "Widgets");
    ui_checkbox(s, ox + 24, oy + 60, "A check box", checked);
    ui_field(s, ox + 24, oy + 86, 200, 22);
    char buf[64];
    snprintf(buf, sizeof buf, "button clicks: %d", clicks);
    gfx_text(s, ox + 30, oy + 89, buf, UI_TEXT, GFX_TRANSPARENT, 0);
    ui_progress(s, ox + 24, oy + 120, 200, 20, (int)(kiwi_uptime_ms() / 10 % 1000));
    ui_scrollbar(s, ox + CW - 26, oy + 36, 160, 1, 100, 25, 40);
    ui_button(s, ox + 280, oy + 60, 100, 26, "Click me", pressed, 1);
    ui_button(s, ox + 280, oy + 96, 100, 26, "Quit", 0, 0);
    gfx_text(s, ox + 12, oy + CH - 26, gfx_windowed() ? "Running as a desktop window." :
             "Running full screen.", UI_TEXT, GFX_TRANSPARENT, 0);
    gfx_flush_all();
}

static int in(int mx, int my, int x, int y, int w, int h)
{
    return mx >= ox + x && my >= oy + y && mx < ox + x + w && my < oy + y + h;
}

int main(void)
{
    if (gfx_open_window("gfxdemo - C GUI headers", CW, CH) < 0) {
        if (gfx_open(800, 600) < 0) {
            printf("gfxdemo: no framebuffer\n");
            return 1;
        }
        gfx_rect c;
        ui_client(180, 120, 440, 300, &c);
        ox = c.x;
        oy = c.y;
    }
    paint();
    int buttons = 0;
    for (;;) {
        gfx_event ev;
        int r = gfx_poll(&ev, 50);
        if (r < 0 || (r > 0 && ev.type == EV_CLOSE))
            break;
        if (r == 0) {                   /* animate the progress bar */
            paint();
            continue;
        }
        if (ev.type == EV_KEY && ev.value && ev.code == KEY_ESC)
            break;
        if (ev.type != EV_MOUSE)
            continue;
        int mx, my;
        gfx_mouse(&mx, &my);
        gfx_cursor_move(mx, my);
        int down = (ev.buttons & BTN_LEFT) && !(buttons & BTN_LEFT);
        int up = !(ev.buttons & BTN_LEFT) && (buttons & BTN_LEFT);
        buttons = (int)ev.buttons;
        if (down && in(mx, my, 280, 60, 100, 26)) { pressed = 1; paint(); }
        if (up && pressed) { pressed = 0; clicks++; paint(); }
        if (down && in(mx, my, 24, 60, 13, 14)) { checked = !checked; paint(); }
        if (down && (in(mx, my, 280, 96, 100, 26) ||
                     (!gfx_windowed() && ui_window_hit(180, 120, 440, 300, mx, my) == 2)))
            break;
    }
    gfx_close();
    printf("gfxdemo: %d clicks\n", clicks);
    return 0;
}
