#!/bin/kjs
import * as sys from 'sys';
import * as gfx from 'gfx';
import { accounts, loadUser, userLabel, userInitials, login } from 'user';

if (!gfx.open(800, 600)) { sys.write(2, 'logon: framebuffer unavailable\n'); sys.exit(1); }
gfx.wallpaper('solid:#17252f');
gfx.cursorVisible(true);

const list = accounts();
let selected = Math.max(0, list.indexOf(sys.user()?.name));
let password = '';
let message = 'Enter password — press Enter for passwordless root';
let error = false;
let hover = false;
let mx = 320, my = 240;
let px = 140, py = 70, pw = 360, ph = 340;

function inside(x, y, r) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }
const button = () => ({ x: px + pw - 66, y: py + 198, w: 42, h: 34 });
const field = () => ({ x: px + 28, y: py + 150, w: pw - 56, h: 34 });

function textCenter(y, s, color, flags = 0) {
    gfx.text(px + Math.floor((pw - gfx.textWidth(String(s))) / 2), y, String(s), color, -1, flags);
}

function paint() {
    const s = gfx.size();
    px = Math.floor((s.width - pw) / 2);
    py = Math.floor((s.height - ph) / 2);

    gfx.fill(0, 0, s.width, s.height, 0x17252f);
    gfx.roundBlend(px + 5, py + 8, pw, ph, 0x000000, 70, 14);
    gfx.roundBlend(px, py, pw, ph, 0x202b31, 248, 14);
    gfx.roundFrame(px, py, pw, ph, 0x3d565b, 14);

    const user = loadUser(list[selected]);
    gfx.roundBlend(px + pw / 2 - 34, py + 24, 68, 68, 0x4cc2ff, 255, 34);
    textCenter(py + 70, userInitials(user), 0xffffff, gfx.BOLD);

    textCenter(py + 112, userLabel(user), 0xf3f7f6, gfx.BOLD);
    textCenter(py + 132, list[selected], 0x9db0b3);

    const f = field();
    gfx.roundBlend(f.x, f.y, f.w, f.h, hover && inside(mx, my, f) ? 0x26383f : 0x10191d, 255, 7);
    gfx.roundFrame(f.x, f.y, f.w, f.h, 0x66868a, 7);
    gfx.text(f.x + 12, f.y + 10, password ? '*'.repeat(password.length) : 'Password', password ? 0xffffff : 0x91a7aa);

    const b = button();
    gfx.roundBlend(b.x, b.y, b.w, b.h, hover && inside(mx, my, b) ? 0x63cdf3 : 0x3ca8d1, 255, 8);
    gfx.text(b.x + 16, b.y + 9, '>', 0xffffff, -1, gfx.BOLD);

    textCenter(py + 258, message, error ? 0xff8b86 : 0xc4d2d3);
    textCenter(py + 288, 'Tab: switch account   Enter: sign in', 0x91a7aa);

    gfx.fill(18, s.height - 38, s.width - 36, 26, 0x111e23);
    gfx.roundFrame(18, s.height - 38, s.width - 36, 26, 0x29424a, 8);
    gfx.text(30, s.height - 30, 'Kiwi Logon', 0xdde7e6);
    gfx.text(s.width - 210, s.height - 30, 'GPU ' + (gfx.gpuDriverActive() ? 'ready' : 'fallback') + '   SOD armed', 0x7dc9c0);

    gfx.cursor(mx, my);
    gfx.flush();
}

function signIn() {
    const name = list[selected];
    try {
        login(name, password);
    } catch (e) {
        error = true;
        password = '';
        message = 'Incorrect password for ' + name;
        paint();
        return;
    }
    message = 'Signing in...';
    paint();
    gfx.close();

    if (sys.argv.includes('--desktop') || sys.argv.includes('-d')) {
        const existingDeskie = sys.ps().find(p => p.name === 'deskie' && p.state !== 'Z');
        if (existingDeskie) {
            try {
                sys.writeFile('/tmp/kjs-sod.log',
                    'component=deskie\ncode=323\nDuplicate Deskie session attempted (pid ' + existingDeskie.pid + ')\n');
            } catch {}
            sys.sleep(1000);
            sys.exit(1);
        }
        const nul = sys.open('/dev/null', sys.O_RDWR);
        try {
            const pid = sys.spawn('/bin/deskie', ['deskie'], { stdin: nul, stdout: nul, stderr: nul });
            sys.wait(pid);
        } catch (e) { sys.write(2, 'logon: ' + e.message + '\n'); }
        finally { sys.close(nul); }
    }
    sys.exit(0);
}

paint();
let pressed = 0;
let lastMove = sys.uptime();
let inputRevision = 0;
for (;;) {
    const ev = gfx.poll(100);
    if (!ev) {
        continue;
    }

    if (ev.type === 'mouse') {
        // This is Deskie's proven cursor model: accumulate relative deltas,
        // clamp to the framebuffer, and expose the absolute position through gfx.cursor.
        mx = Math.max(0, Math.min(gfx.size().width - 1, mx + (ev.dx || 0)));
        my = Math.max(0, Math.min(gfx.size().height - 1, my + (ev.dy || 0)));
        gfx.cursor(mx, my);
        hover = true;

        const b = button();
        const f = field();
        const nowPressed = ev.buttons & 1;

        if (nowPressed && !(pressed & 1)) {
            if (inside(mx, my, b)) {
                signIn();
            } else if (inside(mx, my, f)) {
                message = 'Type your password';
                error = false;
                paint();
            } else if (my < py + 145) {
                selected = (selected + 1) % list.length;
                password = '';
                message = 'Enter password — press Enter for passwordless root';
                error = false;
                paint();
            }
        }

        pressed = nowPressed;
        lastMove = sys.uptime();
        inputRevision++;
        paint();
        continue;
    }

    if (ev.type === 'key' && ev.down) {
        if ((ev.mods & gfx.MOD_CTRL) && ev.code === gfx.KEY_ESC) {
            gfx.close(); sys.poweroff();
        }
        if (ev.code === gfx.KEY_ENTER) { signIn(); continue; }
        if (ev.code === gfx.KEY_TAB || ev.code === gfx.KEY_DOWN || ev.code === gfx.KEY_UP) {
            selected = (ev.code === gfx.KEY_UP ? (selected + list.length - 1) : (selected + 1)) % list.length;
            password = '';
            message = 'Enter password — press Enter for passwordless root';
            error = false;
            paint();
            continue;
        }
        if (ev.code === gfx.KEY_BACKSPACE) password = password.slice(0, -1);
        else if (ev.ch && ev.ch >= ' ' && !(ev.mods & gfx.MOD_CTRL)) password += ev.ch;
        paint();
    }
}
