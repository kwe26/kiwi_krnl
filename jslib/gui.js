// gui: a modern, translucent Windows 11-style desktop toolkit for Kiwi.
//
// The Desktop is also a window server: graphics programs written in C
// (libgfx, gfx_open) run as windows here (ProgramWindow, <kiwi/wm.h>).
// Right-click opens context menus; the background comes from
// /etc/desktop.conf (wallpaper=...), see the `wallpaper` command.
//
// Drawing goes through the native 'gfx' module (framebuffer, rounded
// source-over alpha blending, VGA font). This file has the window manager,
// widgets: Label Button CheckBox TextField ListView TextArea Tabs
// Progress Graph Canvas.
//
//   const d = new Desktop();
//   d.register({ id: 'hello', title: 'Hello', icon: 'info', create: (d) => new Window({...}) });
//   d.run();
import * as gfx from 'gfx';
import * as sys from 'sys';
import { loadUser, userLabel, drawUserTile } from 'user';

export const FONT_W = gfx.FONT_W, FONT_H = gfx.FONT_H;
export const C = {
    desktop: gfx.DESKTOP, face: gfx.FACE, hilight: gfx.HILIGHT, light: 0xDFDFDF,
    shadow: gfx.SHADOW, dark: gfx.DKSHADOW, text: gfx.TEXT, select: gfx.SELECT,
    selectText: gfx.SELECT_TEXT, field: gfx.FIELD, disabled: gfx.DISABLED, title: gfx.TITLE,
    black: 0x000000, white: 0xFFFFFF, navy: 0x000080, teal: 0x008080, green: 0x00FF00,
    // 2026 frosted obsidian + sky-cyan glass palette (alpha applied by gfx.blend)
    accent: 0x38BDF8, accentHover: 0x7DD3FC, accentText: 0xFFFFFF,
    surface: 0x161B22, window: 0x141921, windowActive: 0x1A222E, taskbar: 0x10151C,
    menu: 0x161D26, border: 0x2B3646, hover: 0x263242, subtle: 0x1E2734,
    accentBlue: 0x0EA5E9,
    dkgreen: 0x008000, red: 0xFF0000, maroon: 0x800000, yellow: 0xFFFF00, blue: 0x0000FF,
    gray: 0x808080, silver: 0xC0C0C0, purple: 0x800080, olive: 0x808000,
};
export const KEY = {
    ESC: gfx.KEY_ESC, BACKSPACE: gfx.KEY_BACKSPACE, TAB: gfx.KEY_TAB, ENTER: gfx.KEY_ENTER,
    UP: gfx.KEY_UP, DOWN: gfx.KEY_DOWN, LEFT: gfx.KEY_LEFT, RIGHT: gfx.KEY_RIGHT,
    HOME: gfx.KEY_HOME, END: gfx.KEY_END, PGUP: gfx.KEY_PGUP, PGDN: gfx.KEY_PGDN,
    DELETE: gfx.KEY_DELETE, F1: gfx.KEY_F1, F4: gfx.KEY_F1 + 3,
};

// ------------------------------------------------------------------ geometry
export function intersect(a, b) {
    const x = Math.max(a.x, b.x), y = Math.max(a.y, b.y);
    const x1 = Math.min(a.x + a.w, b.x + b.w), y1 = Math.min(a.y + a.h, b.y + b.h);
    return { x, y, w: Math.max(0, x1 - x), h: Math.max(0, y1 - y) };
}

export function union(a, b) {
    if (!a) return { ...b };
    const x = Math.min(a.x, b.x), y = Math.min(a.y, b.y);
    return { x, y, w: Math.max(a.x + a.w, b.x + b.w) - x, h: Math.max(a.y + a.h, b.y + b.h) - y };
}

const inside = (r, x, y) => x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;

// ------------------------------------------------------------------ graphics context
// Origin + clip rectangle on top of the native, global gfx clip.
let activeG = null;

export class G {
    constructor(ox, oy, clip) {
        this.ox = ox;
        this.oy = oy;
        this.clipRect = clip;
    }
    use() {
        if (activeG !== this) {
            const c = this.clipRect;
            gfx.clip(c.x, c.y, c.w, c.h);
            activeG = this;
        }
        return this;
    }
    sub(x, y, w, h) {
        return new this.constructor(this.ox + x, this.oy + y, intersect(this.clipRect, { x: this.ox + x, y: this.oy + y, w, h }));
    }
    get empty() { return this.clipRect.w <= 0 || this.clipRect.h <= 0; }
    fill(x, y, w, h, c) { this.use(); gfx.fill(this.ox + x, this.oy + y, w, h, c); }
    blend(x, y, w, h, c, alpha) { this.use(); gfx.blend(this.ox + x, this.oy + y, w, h, c, alpha); }
    roundBlend(x, y, w, h, c, alpha, radius = 8) { this.use(); gfx.roundBlend(this.ox + x, this.oy + y, w, h, c, alpha, radius); }
    roundFrame(x, y, w, h, c, radius = 8) { this.use(); gfx.roundFrame(this.ox + x, this.oy + y, w, h, c, radius); }
    blur(x, y, w, h, radius = 6) { this.use(); gfx.blur(this.ox + x, this.oy + y, w, h, radius); }
    roundBlur(x, y, w, h, radius = 6, cornerRadius = 8) { this.use(); gfx.roundBlur(this.ox + x, this.oy + y, w, h, radius, cornerRadius); }
    frame(x, y, w, h, c) { this.use(); gfx.frame(this.ox + x, this.oy + y, w, h, c); }
    line(x0, y0, x1, y1, c) { this.use(); gfx.line(this.ox + x0, this.oy + y0, this.ox + x1, this.oy + y1, c); }
    pixel(x, y, c) { this.use(); gfx.pixel(this.ox + x, this.oy + y, c); }
    text(x, y, s, fg = C.text, bg = -1, flags = 0) { this.use(); gfx.text(this.ox + x, this.oy + y, String(s), fg, bg, flags); }
    gradient(x, y, w, h, a, b) { this.use(); gfx.gradient(this.ox + x, this.oy + y, w, h, a, b); }
    dither(x, y, w, h, a, b) { this.use(); gfx.dither(this.ox + x, this.oy + y, w, h, a, b); }
    bevel(x, y, w, h, style) { this.use(); gfx.bevel(this.ox + x, this.oy + y, w, h, style); }
    glyph(x, y, gl, c = C.text) { this.use(); gfx.glyph(this.ox + x, this.oy + y, gl, c); }
    button(x, y, w, h, label, pressed = false, focused = false) { this.use(); gfx.button(this.ox + x, this.oy + y, w, h, label, pressed, focused); }
    field(x, y, w, h) { this.use(); gfx.field(this.ox + x, this.oy + y, w, h); }
    checkbox(x, y, label, checked) { this.use(); gfx.checkbox(this.ox + x, this.oy + y, label, checked); }
    scrollbar(x, y, len, vertical, total, visible, pos) { this.use(); gfx.scrollbar(this.ox + x, this.oy + y, len, vertical, total, visible, pos); }
    progress(x, y, w, h, frac) { this.use(); gfx.progress(this.ox + x, this.oy + y, w, h, Math.round(frac * 1000)); }
    groupbox(x, y, w, h, label) { this.use(); gfx.groupbox(this.ox + x, this.oy + y, w, h, label); }
    bitmap(x, y, w, h, art, pal) { this.use(); gfx.bitmap(this.ox + x, this.oy + y, w, h, art, pal); }
    window(x, y, w, h, title, active) { this.use(); gfx.window(this.ox + x, this.oy + y, w, h, title, active); }
    circle(cx, cy, r, c) {
        for (let dy = -r; dy <= r; dy++) {
            const w = Math.floor(Math.sqrt(r * r - dy * dy));
            this.fill(cx - w, cy + dy, 2 * w + 1, 1, c);
        }
    }
    textCenter(x, y, w, s, fg = C.text, flags = 0) {
        this.text(x + Math.floor((w - gfx.textWidth(String(s))) / 2), y, s, fg, -1, flags);
    }
}

export const textWidth = (s) => gfx.textWidth(String(s));

// ------------------------------------------------------------------ icons
// Modern 2026 Fluent-style layered icons on a 32x32 grid.
export function drawIcon(g, name, x, y, size = 32) {
    const k = size / 32;
    const s = g.sub(x, y, size, size);
    const sc = (v) => Math.round(v * k);
    const sc1 = (v) => Math.max(1, Math.round(v * k));
    const f = (a, b, w, h, c) => s.fill(sc(a), sc(b), sc1(w), sc1(h), c);
    const r = (a, b, w, h, c) => s.frame(sc(a), sc(b), sc1(w), sc1(h), c);
    const rb = (a, b, w, h, c, al = 255, rad = 4) => s.roundBlend(sc(a), sc(b), sc1(w), sc1(h), c, al, Math.max(1, Math.round(rad * k)));
    const rf = (a, b, w, h, c, rad = 4) => s.roundFrame(sc(a), sc(b), sc1(w), sc1(h), c, Math.max(1, Math.round(rad * k)));
    const circ = (cx, cy, rr, c) => s.circle(sc(cx), sc(cy), sc1(rr), c);
    switch (name) {
        case 'computer':
            rb(3, 3, 26, 19, 0x1E293B, 255, 4); rf(3, 3, 26, 19, 0x64748B, 4);
            rb(5, 5, 22, 15, 0x0EA5E9, 235, 3); rb(6, 6, 12, 5, 0x7DD3FC, 90, 2);
            f(13, 22, 6, 3, 0x64748B); rb(8, 25, 16, 4, 0x475569, 255, 2);
            break;
        case 'chip':
            for (let i = 0; i < 4; i++) {
                rb(3, 9 + i * 4, 5, 2, 0x94A3B8, 255, 1); rb(24, 9 + i * 4, 5, 2, 0x94A3B8, 255, 1);
                rb(9 + i * 4, 3, 2, 5, 0x94A3B8, 255, 1); rb(9 + i * 4, 24, 2, 5, 0x94A3B8, 255, 1);
            }
            rb(6, 6, 20, 20, 0x0F172A, 255, 4); rf(6, 6, 20, 20, 0x38BDF8, 4);
            rb(10, 10, 12, 12, 0x0284C7, 220, 3); rb(13, 13, 6, 6, 0x7DD3FC, 255, 2);
            break;
        case 'folder':
            rb(3, 5, 12, 6, 0xD97706, 255, 3);
            rb(3, 8, 26, 19, 0xF59E0B, 255, 5);
            rb(4, 11, 24, 15, 0xFBBF24, 240, 4);
            f(6, 12, 20, 1, 0xFDE68A);
            break;
        case 'file':
            rb(6, 2, 20, 28, 0xF1F5F9, 255, 4); rf(6, 2, 20, 28, 0x94A3B8, 4);
            rb(18, 2, 8, 8, 0xCBD5E1, 255, 2);
            for (let i = 0; i < 5; i++) rb(9, 12 + i * 3, 14 - (i % 2) * 4, 2, 0x64748B, 180, 1);
            break;
        case 'notepad':
            rb(5, 3, 22, 26, 0xF8FAFC, 255, 4); rf(5, 3, 22, 26, 0x64748B, 4);
            rb(5, 3, 22, 7, 0x0EA5E9, 255, 4);
            for (let i = 0; i < 4; i++) rb(8, 13 + i * 4, 16, 2, 0x475569, 180, 1);
            break;
        case 'chart':
            rb(3, 4, 26, 22, 0x0F172A, 255, 5); rf(3, 4, 26, 22, 0x334155, 5);
            for (let i = 1; i < 4; i++) f(5, 4 + i * 5, 22, 1, 0x1E293B);
            s.line(sc(6), sc(20), sc(12), sc(13), 0x38BDF8);
            s.line(sc(12), sc(13), sc(18), sc(17), 0x38BDF8);
            s.line(sc(18), sc(17), sc(25), sc(8), 0x22D3EE);
            circ(25, 8, 2, 0x7DD3FC);
            rb(10, 26, 12, 3, 0x475569, 255, 1);
            break;
        case 'calc':
            rb(6, 2, 20, 28, 0x1E293B, 255, 5); rf(6, 2, 20, 28, 0x475569, 5);
            rb(9, 5, 14, 6, 0x0EA5E9, 220, 2);
            for (let j = 0; j < 3; j++) for (let i = 0; i < 3; i++)
                rb(9 + i * 5, 13 + j * 5, 4, 4, (i === 2 && j === 2) ? 0x38BDF8 : 0x64748B, 230, 1);
            break;
        case 'run':
            rb(3, 5, 26, 22, 0x0B1120, 255, 5); rf(3, 5, 26, 22, 0x38BDF8, 5);
            rb(3, 5, 26, 5, 0x1E293B, 255, 3);
            s.line(sc(7), sc(14), sc(11), sc(17), 0x38BDF8);
            s.line(sc(11), sc(17), sc(7), sc(20), 0x38BDF8);
            rb(14, 19, 8, 2, 0x7DD3FC, 255, 1);
            break;
        case 'info':
            circ(16, 16, 13, 0x0284C7); circ(16, 16, 11, 0x0EA5E9);
            rb(14, 13, 4, 10, 0xFFFFFF, 255, 2); circ(16, 9, 2, 0xFFFFFF);
            break;
        case 'power':
            circ(16, 16, 13, 0xDC2626); circ(16, 16, 11, 0xEF4444);
            circ(16, 17, 6, 0xFFFFFF); circ(16, 17, 4, 0xEF4444);
            rb(14, 7, 4, 9, 0xFFFFFF, 255, 1);
            break;
        case 'windows':
            rb(3, 3, 12, 12, 0x38BDF8, 255, 3); rb(17, 3, 12, 12, 0x0EA5E9, 255, 3);
            rb(3, 17, 12, 12, 0x0EA5E9, 255, 3); rb(17, 17, 12, 12, 0x0284C7, 255, 3);
            break;
        case 'user':
            circ(16, 16, 13, 0x1E293B);
            circ(16, 12, 5, 0x38BDF8);
            rb(8, 19, 16, 7, 0x0EA5E9, 255, 4);
            break;
        case 'kiwi':
            circ(16, 16, 14, 0x5C3D24); circ(16, 16, 12, 0x4ADE80); circ(16, 16, 8, 0x86EFAC); circ(16, 16, 3, 0xECFCCB);
            for (let i = 0; i < 8; i++) {
                const a = i * Math.PI / 4;
                f(16 + Math.cos(a) * 5.5 - 0.5, 16 + Math.sin(a) * 5.5 - 0.5, 1.5, 1.5, 0x0F172A);
            }
            break;
        case 'memory':
            rb(2, 9, 28, 13, 0x1E293B, 255, 3); rf(2, 9, 28, 13, 0x475569, 3);
            for (let i = 0; i < 4; i++) rb(4 + i * 7, 12, 5, 6, 0x0EA5E9, 230, 1);
            for (let i = 0; i < 8; i++) f(4 + i * 3, 22, 2, 3, 0xFBBF24);
            break;
        case 'drive':
            rb(3, 8, 26, 16, 0x334155, 255, 4); rf(3, 8, 26, 16, 0x94A3B8, 4);
            rb(5, 10, 22, 7, 0x475569, 255, 2);
            rb(6, 19, 12, 2, 0x1E293B, 255, 1);
            circ(24, 20, 2, 0x38BDF8);
            break;
        case 'settings':
            circ(16, 16, 12, 0x334155); circ(16, 16, 10, 0x38BDF8);
            circ(16, 16, 5, 0x0F172A);
            for (let i = 0; i < 8; i++) {
                const a = i * Math.PI / 4;
                rb(14 + Math.cos(a) * 11, 14 + Math.sin(a) * 11, 4, 4, 0x7DD3FC, 255, 1);
            }
            break;
        default:
            rb(5, 5, 22, 22, 0x334155, 255, 5); rf(5, 5, 22, 22, 0x64748B, 5);
    }
}

// ------------------------------------------------------------------ widgets
const modernWidget = (w) => w.window?.desktop?.modern !== false;

export class Widget {
    constructor(x = 0, y = 0, w = 0, h = 0) {
        this.x = x; this.y = y; this.w = w; this.h = h;
        this.visible = true;
        this.focusable = false;
        this.window = null;
    }
    contains(px, py) { return this.visible && px >= this.x && py >= this.y && px < this.x + this.w && py < this.y + this.h; }
    move(x, y, w = this.w, h = this.h) { Object.assign(this, { x, y, w, h }); return this; }
    get focused() { return this.window?.focus === this; }
    invalidate() { this.window?.invalidate(); }
    paint(g) {}
    mouseDown(x, y, ev) {}
    mouseMove(x, y, ev) {}
    mouseUp(x, y, ev) {}
    key(ev) { return false; }
}

export class Label extends Widget {
    constructor(x, y, text, { color = C.text, bold = false, bg = -1, maxW = Infinity } = {}) {
        super(x, y, 0, FONT_H);
        Object.assign(this, { text, color, bold, bg, maxW });
        this.fit();
    }
    fit() {
        const lines = String(this.text).split('\n');
        this.w = Math.min(this.maxW, Math.max(...lines.map(textWidth)));
        this.h = lines.length * FONT_H;
    }
    set(text) { this.text = text; this.fit(); this.invalidate(); }
    paint(g) {
        String(this.text).split('\n').forEach((l, i) => g.text(0, i * FONT_H, l, this.color, this.bg, this.bold ? gfx.BOLD : 0));
    }
}

export class Button extends Widget {
    constructor(x, y, w, h, label, onClick) {
        super(x, y, w, h);
        Object.assign(this, { label, onClick, pressed: false, armed: false, hover: false, focusable: true });
    }
    paint(g) { g.button(0, 0, this.w, this.h, this.label, this.pressed, this.focused || this.hover); }
    mouseDown() { this.pressed = this.armed = true; this.invalidate(); }
    mouseMove(x, y) {
        this.hover = x >= 0 && y >= 0 && x < this.w && y < this.h;
        const p = this.armed && this.hover;
        if (p !== this.pressed) { this.pressed = p; this.invalidate(); }
    }
    mouseUp(x, y) {
        const hit = this.pressed;
        this.pressed = this.armed = false;
        this.invalidate();
        if (hit) this.onClick?.(this);
    }
    key(ev) {
        if (ev.code === KEY.ENTER || ev.ch === ' ') { this.onClick?.(this); return true; }
        return false;
    }
}

export class CheckBox extends Widget {
    constructor(x, y, label, checked = false, onChange) {
        super(x, y, 19 + textWidth(label), 16);
        Object.assign(this, { label, checked, onChange, focusable: true });
    }
    paint(g) { g.checkbox(0, 0, this.label, this.checked); }
    mouseUp(x, y) {
        if (x >= 0 && y >= 0 && x < this.w && y < this.h) this.toggle();
    }
    toggle() { this.checked = !this.checked; this.invalidate(); this.onChange?.(this.checked); }
    key(ev) { if (ev.ch === ' ') { this.toggle(); return true; } return false; }
}

export class TextField extends Widget {
    constructor(x, y, w, text = '', { onEnter, onChange } = {}) {
        super(x, y, w, 22);
        Object.assign(this, { text, pos: text.length, scroll: 0, onEnter, onChange, focusable: true, secret: !!arguments[3]?.secret });
    }
    set value(t) { this.text = t; this.pos = t.length; this.invalidate(); }
    get value() { return this.text; }
    paint(g) {
        g.field(0, 0, this.w, this.h);
        const cols = Math.floor((this.w - 8) / FONT_W);
        if (this.pos < this.scroll) this.scroll = this.pos;
        if (this.pos > this.scroll + cols) this.scroll = this.pos - cols;
        const inner = g.sub(3, 2, this.w - 6, this.h - 4);
        const shown = this.secret ? '*'.repeat(this.text.length) : this.text;
        inner.text(1, 1, shown.slice(this.scroll, this.scroll + cols + 1));
        if (this.focused) inner.fill(1 + (this.pos - this.scroll) * FONT_W, 1, 1, FONT_H, C.accent);
    }
    mouseDown(x) {
        this.pos = Math.max(0, Math.min(this.text.length, this.scroll + Math.round((x - 4) / FONT_W)));
        this.invalidate();
    }
    key(ev) {
        const t = this.text, p = this.pos;
        switch (ev.code) {
            case KEY.LEFT: this.pos = Math.max(0, p - 1); break;
            case KEY.RIGHT: this.pos = Math.min(t.length, p + 1); break;
            case KEY.HOME: this.pos = 0; break;
            case KEY.END: this.pos = t.length; break;
            case KEY.BACKSPACE: if (p > 0) { this.text = t.slice(0, p - 1) + t.slice(p); this.pos--; this.onChange?.(this.text); } break;
            case KEY.DELETE: this.text = t.slice(0, p) + t.slice(p + 1); this.onChange?.(this.text); break;
            case KEY.ENTER: this.onEnter?.(this.text); break;
            default:
                if (ev.ch && ev.ch >= ' ' && !(ev.mods & gfx.MOD_CTRL)) {
                    this.text = t.slice(0, p) + ev.ch + t.slice(p);
                    this.pos++;
                    this.onChange?.(this.text);
                } else return false;
        }
        this.invalidate();
        return true;
    }
}

// shared scroll bar arithmetic (mirrors ui_scrollbar in lib/gfxui.c)
function scrollHit(len, total, visible, pos, p) {
    const b = gfx.SCROLL_W;
    if (p < b) return { part: 'up' };
    if (p >= len - b) return { part: 'down' };
    const track = len - 2 * b;
    if (total <= visible) return { part: 'none' };
    const th = Math.max(8, Math.floor(track * visible / total));
    const maxpos = total - visible;
    const off = Math.floor((track - th) * Math.min(pos, maxpos) / maxpos);
    if (p < b + off) return { part: 'pageup' };
    if (p >= b + off + th) return { part: 'pagedown' };
    return { part: 'thumb', grab: p - b - off, track, th, maxpos };
}

export class ListView extends Widget {
    constructor(x, y, w, h, { columns = [{ title: '', w: 200 }], rows = [], onSelect, onActivate, header = true } = {}) {
        super(x, y, w, h);
        Object.assign(this, { columns, rows, onSelect, onActivate, header, selected: -1, top: 0, focusable: true, rowH: 18 });
    }
    setRows(rows, keepSelection = true) {
        this.rows = rows;
        if (!keepSelection || this.selected >= rows.length) this.selected = rows.length ? Math.min(this.selected, rows.length - 1) : -1;
        this.top = Math.max(0, Math.min(this.top, rows.length - this.pageSize));
        this.invalidate();
    }
    get headerH() { return this.header ? 20 : 0; }
    get pageSize() { return Math.max(1, Math.floor((this.h - 4 - this.headerH) / this.rowH)); }
    get needScroll() { return this.rows.length > this.pageSize; }
    get selectedRow() { return this.rows[this.selected]; }
    select(i) {
        if (!this.rows.length) return;
        i = Math.max(0, Math.min(this.rows.length - 1, i));
        this.selected = i;
        if (i < this.top) this.top = i;
        if (i >= this.top + this.pageSize) this.top = i - this.pageSize + 1;
        this.invalidate();
        this.onSelect?.(this.rows[i], i);
    }
    paint(g) {
        g.field(0, 0, this.w, this.h);
        const sw = this.needScroll ? gfx.SCROLL_W : 0;
        const inner = g.sub(2, 2, this.w - 4 - sw, this.h - 4);
        let x = 0;
        if (this.header) {
            for (const col of this.columns) {
                inner.button(x, 0, col.w, 20, '');
                inner.sub(x, 0, col.w - 4, 20).text(6, 2, col.title);
                x += col.w;
            }
            inner.button(x, 0, Math.max(2, this.w - x), 20, '');
        }
        const body = inner.sub(0, this.headerH, this.w - 4 - sw, this.h - 4 - this.headerH);
        const end = Math.min(this.rows.length, this.top + this.pageSize + 1);
        for (let i = this.top; i < end; i++) {
            const row = this.rows[i];
            const cells = Array.isArray(row) ? row : row.cells;
            const y = (i - this.top) * this.rowH;
            const sel = i === this.selected;
            const fg = sel ? C.selectText : (row.color ?? C.text);
            let cx = 0;
            this.columns.forEach((col, ci) => {
                const cell = body.sub(cx, y, col.w, this.rowH);
                let tx = 4;
                if (ci === 0 && row.icon) {
                    drawIcon(cell, row.icon, 2, 1, 16);
                    tx = 22;
                }
                const s = String(cells[ci] ?? '');
                if (sel && ci === 0) cell.fill(tx - 2, 0, Math.min(col.w - tx + 2, textWidth(s) + 4), this.rowH, C.select);
                else if (sel) cell.fill(0, 0, col.w, this.rowH, C.select);
                const w = textWidth(s);
                cell.text(col.align === 'r' ? col.w - w - 6 : tx, 1, s, fg);
                cx += col.w;
            });
            if (sel && this.focused) {
                for (let px = 0; px < this.w - 4 - sw; px += 2) { body.pixel(px, y, C.accent); body.pixel(px, y + this.rowH - 1, C.accent); }
            }
        }
        if (sw) g.scrollbar(this.w - 2 - sw, 2, this.h - 4, true, this.rows.length, this.pageSize, this.top);
    }
    scrollTo(top) {
        this.top = Math.max(0, Math.min(this.rows.length - this.pageSize, top));
        this.invalidate();
    }
    mouseDown(x, y, ev) {
        const sw = this.needScroll ? gfx.SCROLL_W : 0;
        if (sw && x >= this.w - 2 - sw) {
            const h = scrollHit(this.h - 4, this.rows.length, this.pageSize, this.top, y - 2);
            this.drag = h.part === 'thumb' ? h : null;
            const step = { up: -1, down: 1, pageup: -this.pageSize, pagedown: this.pageSize }[h.part];
            if (step) this.scrollTo(this.top + step);
            return;
        }
        if (y < 2 + this.headerH) return;
        const i = this.top + Math.floor((y - 2 - this.headerH) / this.rowH);
        if (i < this.rows.length) {
            this.select(i);
            if (ev.double) this.onActivate?.(this.rows[i], i);
        }
    }
    mouseMove(x, y, ev) {
        if (!this.drag || !(ev.buttons & 1)) return;
        const d = this.drag;
        const off = y - 2 - gfx.SCROLL_W - d.grab;
        this.scrollTo(Math.round(off * d.maxpos / Math.max(1, d.track - d.th)));
    }
    mouseUp() { this.drag = null; }
    key(ev) {
        const map = { [KEY.UP]: -1, [KEY.DOWN]: 1, [KEY.PGUP]: -this.pageSize, [KEY.PGDN]: this.pageSize };
        if (map[ev.code] !== undefined) { this.select(this.selected + map[ev.code]); return true; }
        if (ev.code === KEY.HOME) { this.select(0); return true; }
        if (ev.code === KEY.END) { this.select(this.rows.length - 1); return true; }
        if (ev.code === KEY.ENTER && this.selected >= 0) { this.onActivate?.(this.rows[this.selected], this.selected); return true; }
        return false;
    }
}

export class TextArea extends Widget {
    constructor(x, y, w, h, { text = '', readonly = false, onChange, color = C.text, bg = C.field } = {}) {
        super(x, y, w, h);
        Object.assign(this, { readonly, onChange, color, bg, focusable: true, cx: 0, cy: 0, top: 0, left: 0 });
        this.setText(text);
    }
    setText(t) { this.lines = String(t).split('\n'); this.cx = this.cy = this.top = this.left = 0; this.invalidate(); }
    get text() { return this.lines.join('\n'); }
    append(t) {
        const parts = String(t).split('\n');
        this.lines[this.lines.length - 1] += parts[0];
        this.lines.push(...parts.slice(1));
        if (this.lines.length > 2000) this.lines.splice(0, this.lines.length - 2000);
        this.cy = this.lines.length - 1;
        this.cx = this.lines[this.cy].length;
        this.ensure();
        this.invalidate();
    }
    get rowsVisible() { return Math.max(1, Math.floor((this.h - 4) / FONT_H)); }
    get colsVisible() { return Math.max(1, Math.floor((this.w - 8 - gfx.SCROLL_W) / FONT_W)); }
    ensure() {
        if (this.cy < this.top) this.top = this.cy;
        if (this.cy >= this.top + this.rowsVisible) this.top = this.cy - this.rowsVisible + 1;
        if (this.cx < this.left) this.left = this.cx;
        if (this.cx >= this.left + this.colsVisible) this.left = this.cx - this.colsVisible + 1;
    }
    paint(g) {
        if (modernWidget(this)) { g.roundBlend(0, 0, this.w, this.h, this.bg, 235, 4); g.roundFrame(0, 0, this.w, this.h, C.border, 4); }
        else { g.fill(0, 0, this.w, this.h, this.bg); g.bevel(0, 0, this.w, this.h, gfx.FIELD_EDGE); }
        const body = g.sub(4, 2, this.w - 6 - gfx.SCROLL_W, this.h - 4);
        for (let r = 0; r < this.rowsVisible; r++) {
            const l = this.lines[this.top + r];
            if (l === undefined) break;
            body.text(0, r * FONT_H, l.slice(this.left, this.left + this.colsVisible + 1), this.color);
        }
        if (this.focused && !this.readonly)
            body.fill((this.cx - this.left) * FONT_W, (this.cy - this.top) * FONT_H, 2, FONT_H, C.accent);
        g.scrollbar(this.w - 2 - gfx.SCROLL_W, 2, this.h - 4, true, this.lines.length, this.rowsVisible, this.top);
    }
    mouseDown(x, y) {
        if (x >= this.w - 2 - gfx.SCROLL_W) {
            const h = scrollHit(this.h - 4, this.lines.length, this.rowsVisible, this.top, y - 2);
            const step = { up: -1, down: 1, pageup: -this.rowsVisible, pagedown: this.rowsVisible }[h.part];
            if (step) this.top = Math.max(0, Math.min(this.lines.length - this.rowsVisible, this.top + step));
            this.drag = h.part === 'thumb' ? h : null;
            this.invalidate();
            return;
        }
        this.cy = Math.min(this.lines.length - 1, this.top + Math.floor((y - 2) / FONT_H));
        this.cx = Math.min(this.lines[this.cy].length, this.left + Math.round((x - 4) / FONT_W));
        this.invalidate();
    }
    mouseMove(x, y, ev) {
        if (!this.drag || !(ev.buttons & 1)) return;
        const d = this.drag;
        const off = y - 2 - gfx.SCROLL_W - d.grab;
        this.top = Math.max(0, Math.min(d.maxpos, Math.round(off * d.maxpos / Math.max(1, d.track - d.th))));
        this.invalidate();
    }
    mouseUp() { this.drag = null; }
    key(ev) {
        const L = this.lines;
        let { cx, cy } = this;
        const edit = (fn) => { if (this.readonly) return; fn(); this.onChange?.(); };
        switch (ev.code) {
            case KEY.UP: cy = Math.max(0, cy - 1); break;
            case KEY.DOWN: cy = Math.min(L.length - 1, cy + 1); break;
            case KEY.PGUP: cy = Math.max(0, cy - this.rowsVisible); break;
            case KEY.PGDN: cy = Math.min(L.length - 1, cy + this.rowsVisible); break;
            case KEY.LEFT: if (cx > 0) cx--; else if (cy > 0) { cy--; cx = L[cy].length; } break;
            case KEY.RIGHT: if (cx < L[cy].length) cx++; else if (cy < L.length - 1) { cy++; cx = 0; } break;
            case KEY.HOME: cx = 0; break;
            case KEY.END: cx = L[cy].length; break;
            case KEY.ENTER: edit(() => { L.splice(cy + 1, 0, L[cy].slice(cx)); L[cy] = L[cy].slice(0, cx); cy++; cx = 0; }); break;
            case KEY.BACKSPACE:
                edit(() => {
                    if (cx > 0) { L[cy] = L[cy].slice(0, cx - 1) + L[cy].slice(cx); cx--; }
                    else if (cy > 0) { cx = L[cy - 1].length; L[cy - 1] += L[cy]; L.splice(cy, 1); cy--; }
                });
                break;
            case KEY.DELETE:
                edit(() => {
                    if (cx < L[cy].length) L[cy] = L[cy].slice(0, cx) + L[cy].slice(cx + 1);
                    else if (cy < L.length - 1) { L[cy] += L[cy + 1]; L.splice(cy + 1, 1); }
                });
                break;
            case KEY.TAB: edit(() => { L[cy] = L[cy].slice(0, cx) + '    ' + L[cy].slice(cx); cx += 4; }); break;
            default:
                if (ev.ch && ev.ch >= ' ' && !(ev.mods & gfx.MOD_CTRL)) {
                    edit(() => { L[cy] = L[cy].slice(0, cx) + ev.ch + L[cy].slice(cx); cx++; });
                } else return false;
        }
        this.cy = cy;
        this.cx = Math.min(cx, L[cy].length);
        this.ensure();
        this.invalidate();
        return true;
    }
}

export class Tabs extends Widget {
    constructor(x, y, w, h, tabs, onChange) {
        super(x, y, w, h);
        Object.assign(this, { tabs, onChange, index: 0, focusable: true });
    }
    tabRects() {
        let x = 2;
        return this.tabs.map(t => { const w = textWidth(t) + 16; const r = { x, w }; x += w; return r; });
    }
    get panel() { return { x: this.x + 2, y: this.y + 24, w: this.w - 4, h: this.h - 26 }; }
    paint(g) {
        if (!modernWidget(this)) {
            g.fill(0, 21, this.w, this.h - 21, C.silver); g.bevel(0, 21, this.w, this.h - 21, gfx.WINDOW_EDGE);
            this.tabRects().forEach((r, i) => { const sel = i === this.index, y = sel ? 0 : 2, x0 = r.x - (sel ? 2 : 0), w = r.w + (sel ? 4 : 0); g.fill(x0, y, w, 23 - y, C.silver); g.fill(x0, y + 2, 1, 21 - y, C.hilight); g.fill(x0 + 2, y, w - 4, 1, C.hilight); g.pixel(x0 + 1, y + 1, C.hilight); g.fill(x0 + w - 1, y + 2, 1, 19 - y, C.dark); g.fill(x0 + w - 2, y + 1, 1, 20 - y, C.shadow); g.text(r.x + 8, y + 3, this.tabs[i], C.text, -1, sel && this.focused ? gfx.UNDERLINE : 0); if (sel) g.fill(x0 + 1, 21, w - 2, 2, C.silver); });
            return;
        }
        g.roundBlend(0, 21, this.w, this.h - 21, C.surface, 210, 6); g.roundFrame(0, 21, this.w, this.h - 21, C.border, 6);
        this.tabRects().forEach((r, i) => { const sel = i === this.index, y = sel ? 0 : 2; if (sel) g.roundBlend(r.x, y, r.w, 23 - y, C.subtle, 240, 4); g.text(r.x + 8, y + 3, this.tabs[i], sel ? C.text : C.disabled, -1, sel ? gfx.BOLD : 0); if (sel) g.fill(r.x + 5, 20, r.w - 10, 2, C.accent); });
    }
    mouseDown(x, y) {
        this.tabRects().forEach((r, i) => { if (y < 22 && x >= r.x && x < r.x + r.w) this.set(i); });
    }
    set(i) {
        if (i === this.index) return;
        this.index = (i + this.tabs.length) % this.tabs.length;
        this.invalidate();
        this.onChange?.(this.index);
    }
    key(ev) {
        if (ev.code === KEY.LEFT) { this.set(this.index - 1); return true; }
        if (ev.code === KEY.RIGHT) { this.set(this.index + 1); return true; }
        return false;
    }
}

export class Progress extends Widget {
    constructor(x, y, w, h, value = 0) { super(x, y, w, h); this.value = value; }
    set(v) { if (v !== this.value) { this.value = v; this.invalidate(); } }
    paint(g) { g.progress(0, 0, this.w, this.h, this.value); }
}

// a black "oscilloscope" graph with a green grid, like old task managers
export class Graph extends Widget {
    constructor(x, y, w, h, { series = [], max = 1, samples = 60, label = '' } = {}) {
        super(x, y, w, h);
        Object.assign(this, { series, max, samples, label, scrollPhase: 0 });
    }
    push(values) {
        values.forEach((v, i) => { const s = this.series[i]; s.values.push(v); if (s.values.length > this.samples) s.values.shift(); });
        this.scrollPhase = (this.scrollPhase + 1) % 4;
        this.invalidate();
    }
    paint(g) {
        if (modernWidget(this)) { g.roundBlend(0, 0, this.w, this.h, C.black, 220, 4); g.roundFrame(0, 0, this.w, this.h, C.border, 4); }
        else { g.fill(0, 0, this.w, this.h, C.black); g.bevel(0, 0, this.w, this.h, gfx.SUNKEN); }
        const step = (this.w - 4) / (this.samples - 1);
        for (let x = this.w - 3 - this.scrollPhase * step * 3; x > 2; x -= step * 12) g.fill(Math.round(x), 2, 1, this.h - 4, C.disabled);
        for (let i = 1; i < 4; i++) g.fill(2, 2 + Math.round((this.h - 4) * i / 4), this.w - 4, 1, C.disabled);
        const max = Math.max(this.max, ...this.series.flatMap(s => s.values)) || 1;
        for (const s of this.series) {
            const off = this.samples - s.values.length;
            for (let i = 1; i < s.values.length; i++) {
                const x0 = 2 + Math.round((off + i - 1) * step), x1 = 2 + Math.round((off + i) * step);
                const y0 = this.h - 3 - Math.round((this.h - 6) * s.values[i - 1] / max);
                const y1 = this.h - 3 - Math.round((this.h - 6) * s.values[i] / max);
                g.line(x0, y0, x1, y1, s.color);
            }
        }
        if (this.label) g.text(6, 4, this.label, C.accent);
    }
}

export class Canvas extends Widget {
    constructor(x, y, w, h, paintFn, { onMouse } = {}) {
        super(x, y, w, h);
        Object.assign(this, { paintFn, onMouse });
    }
    paint(g) { this.paintFn(g, this.w, this.h); }
    mouseDown(x, y, ev) { this.onMouse?.('down', x, y, ev); }
    mouseMove(x, y, ev) { this.onMouse?.('move', x, y, ev); }
    mouseUp(x, y, ev) { this.onMouse?.('up', x, y, ev); }
}

// ------------------------------------------------------------------ windows
function windowMetrics(modern = true) { return modern ? { titleH: 32, border: 1 } : { titleH: 18, border: 4 }; }

export class Window {
    constructor({ title = 'Window', x = 80, y = 60, w = 400, h = 300, icon = 'file', resizable = true, minW = 180, minH = 120 } = {}) {
        Object.assign(this, { title, x, y, w, h, icon, resizable, minW, minH });
        this.widgets = [];
        this.focus = null;
        this.capture = null;
        this.minimized = false;
        this.maximized = null;          // saved rectangle while maximized
        this.timers = [];
        this.desktop = null;
        this.hoverPart = 'none';       // title, minimize, maximize, close, resize
        this.hoverWidget = null;
    }
    add(w) { w.window = this; this.widgets.push(w); return w; }
    get client() { return gfx.client(this.x, this.y, this.w, this.h); }
    get rect() { return { x: this.x, y: this.y, w: this.w, h: this.h }; }
    setTitle(t) { this.title = t; this.invalidate(); this.desktop?.invalidateTaskbar(); }
    invalidate() { if (!this.minimized) this.desktop?.invalidate(this.rect); }
    every(ms, fn) { this.timers.push({ ms, fn, next: sys.uptime() + ms }); }
    layout(cw, ch) {}
    paintClient(g, cw, ch) {}
    paint(g, active) {
        const { x, y, w, h } = this;
        const { titleH, border } = windowMetrics(this.desktop?.modern !== false);
        const c = this.client;
        if (this.desktop?.modern === false) {
            // Classic fallback: no modern shadow, rounding, translucency or blur.
            g.window(x, y, w, h, this.title, active);
            const cg = g.sub(c.x, c.y, c.w, c.h);
            if (cg.empty) return;
            cg.fill(0, 0, c.w, c.h, C.silver);
            this.paintClient(cg, c.w, c.h);
            for (const widget of this.widgets) { if (!widget.visible) continue; const wg = cg.sub(widget.x, widget.y, widget.w, widget.h); if (!wg.empty) widget.paint(wg); }
            if (this.resizable) {
                const gg = g.sub(x + w - 16, y + h - 16, 14, 14);
                for (let i = 0; i < 3; i++) { gg.line(13 - i * 4, 13, 13, 13 - i * 4, C.hilight); gg.line(12 - i * 4, 13, 13, 12 - i * 4, C.shadow); gg.line(11 - i * 4, 13, 13, 11 - i * 4, C.shadow); }
            }
            return;
        }
        const translucent = this.desktop?.translucency !== false;
        const alpha = translucent ? (active ? 228 : 198) : 255;
        if (translucent) g.roundBlend(x + 3, y + 5, w, h, C.black, 28, 8);
        if (translucent && this.desktop?.blur !== false) g.roundBlur(x, y, w, h, 6, 8);
        g.roundBlend(x, y, w, h, active ? C.windowActive : C.window, alpha, 8);
        g.roundFrame(x, y, w, h, active ? C.accentBlue : C.border, 8);
        const titleY = y + border;
        drawIcon(g, this.icon || 'file', x + 10, titleY + Math.max(0, (titleH - 16) >> 1), 16);
        const titleG = g.sub(x + 32, titleY + 8, Math.max(1, w - 32 - 138 - 8), FONT_H);
        titleG.text(0, 0, this.title, active ? C.text : C.disabled, -1, active ? gfx.BOLD : 0);
        const hot = (name) => this.hoverPart === name;
        const minX = x + w - 138, maxX = x + w - 92, closeX = x + w - 46, cy = titleY;
        if (hot('minimize')) g.roundBlend(minX + 7, cy + 4, 32, 24, C.hover, 255, 4);
        g.fill(minX + 19, cy + 16, 8, 1, C.text);
        if (hot('maximize')) g.roundBlend(maxX + 7, cy + 4, 32, 24, C.hover, 255, 4);
        const mx = maxX + 19, my = cy + 11;
        if (this.maximized) { g.frame(mx - 1, my + 1, 9, 9, C.text); g.fill(mx + 1, my - 1, 9, 9, C.window); g.frame(mx + 1, my - 1, 9, 9, C.text); } else g.frame(mx, my, 9, 9, C.text);
        if (hot('close')) g.roundBlend(closeX + 7, cy + 4, 32, 24, 0xEF4444, 235, 4);
        const closeColor = hot('close') ? C.white : C.text;
        g.line(closeX + 19, cy + 12, closeX + 27, cy + 20, closeColor); g.line(closeX + 27, cy + 12, closeX + 19, cy + 20, closeColor);
        const cg = g.sub(c.x, c.y, c.w, c.h); if (cg.empty) return;
        this.paintClient(cg, c.w, c.h);
        for (const widget of this.widgets) { if (!widget.visible) continue; const wg = cg.sub(widget.x, widget.y, widget.w, widget.h); if (!wg.empty) widget.paint(wg); }
        if (this.resizable) { const gg = g.sub(x + w - 14, y + h - 14, 12, 12); for (let i = 0; i < 3; i++) gg.line(11 - i * 4, 11, 11, 11 - i * 4, C.disabled); }
    }
    widgetAt(x, y) {
        for (let i = this.widgets.length - 1; i >= 0; i--) if (this.widgets[i].contains(x, y)) return this.widgets[i];
        return null;
    }
    setHover(x, y, part = 'none') {
        const widget = this.widgetAt(x, y);
        let changed = part !== this.hoverPart || widget !== this.hoverWidget;
        if (this.hoverWidget !== widget) {
            if (this.hoverWidget && 'hover' in this.hoverWidget) this.hoverWidget.hover = false;
            if (widget && 'hover' in widget) widget.hover = true;
            changed = true;
        }
        this.hoverPart = part;
        this.hoverWidget = widget;
        if (changed) this.invalidate();
    }
    clearHover() {
        if (this.hoverWidget && 'hover' in this.hoverWidget) this.hoverWidget.hover = false;
        this.hoverWidget = null;
        this.hoverPart = 'none';
        this.invalidate();
    }
    mouseDown(x, y, ev) {
        const w = this.widgetAt(x, y);
        if (w) {
            if (w.focusable && this.focus !== w) { this.focus = w; this.invalidate(); }
            this.capture = w;
            w.mouseDown(x - w.x, y - w.y, ev);
        }
        this.onMouseDown?.(x, y, ev);
    }
    mouseMove(x, y, ev) { if (this.capture) this.capture.mouseMove(x - this.capture.x, y - this.capture.y, ev); }
    mouseUp(x, y, ev) {
        const c = this.capture;
        this.capture = null;
        if (c) c.mouseUp(x - c.x, y - c.y, ev);
    }
    key(ev) {
        if (ev.code === KEY.TAB && !(this.focus instanceof TextArea && !this.focus.readonly)) {
            const f = this.widgets.filter(w => w.focusable && w.visible);
            if (f.length) {
                const i = f.indexOf(this.focus);
                this.focus = f[(i + ((ev.mods & gfx.MOD_SHIFT) ? f.length - 1 : 1)) % f.length];
                this.invalidate();
            }
            return true;
        }
        if (this.focus?.key(ev)) return true;
        return this.onKey?.(ev) ?? false;
    }
    resized() {
        const c = this.client;
        this.layout(c.w, c.h);
    }
    // items for a right-click in the client area, or null
    contextMenu(x, y) { return null; }
    close() { this.desktop?.close(this); }
}

// ------------------------------------------------------------------ program windows
// A window whose contents come from another process (a C program using
// libgfx).  Its pixels live in shared memory; input is forwarded to it.
let frameMargins = null;
function margins() {
    if (!frameMargins) {
        const c = gfx.client(0, 0, 400, 300);
        frameMargins = { x: c.x, y: c.y, w: 400 - c.w, h: 300 - c.h }; // native geometry tracks GPU fallback
    }
    return frameMargins;
}

export class ProgramWindow extends Window {
    constructor(client) {
        const m = margins();
        super({ title: client.title || 'program', x: 60, y: 40, w: client.w + m.w, h: client.h + m.h,
                icon: 'computer', resizable: false });
        this.slot = client.slot;
        this.pid = client.pid;
        this.frame = client.frame;
        this.cw = client.w;
        this.ch = client.h;
        this.closeAsked = 0;
        this.focused = false;
    }
    paintClient(g) {
        g.use();
        gfx.wmBlit(this.slot, g.ox, g.oy);
    }
    pointer(x, y, buttons) { gfx.wmMouse(this.slot, x, y, buttons); }
    mouseDown(x, y, ev) { this.pointer(x, y, ev.buttons); }
    mouseMove(x, y, ev) { this.pointer(x, y, ev.buttons); }
    mouseUp(x, y, ev) { this.pointer(x, y, ev.buttons); }
    key(ev) {
        gfx.wmSend(this.slot, { type: 'key', code: ev.code, down: ev.down ? 1 : 0, mods: ev.mods,
                                ch: ev.ch ? ev.ch.charCodeAt(0) : 0 });
        return true;
    }
    // ask the program to close; the desktop ends it if it does not
    close() {
        if (!this.closeAsked) this.closeAsked = sys.uptime();
        gfx.wmSend(this.slot, { type: 'close' });
    }
    contextMenu() {
        return [{ label: `Process ${this.pid}`, disabled: true }, null,
                { label: 'End program', run: () => { try { sys.kill(this.pid, sys.SIGTERM); } catch {} } }];
    }
}

// a small modal-looking message box
export function messageBox(desktop, title, text, buttons = ['OK'], onChoice) {
    const lines = String(text).split('\n');
    const bw = Math.max(80, ...buttons.map(b => textWidth(b) + 24));
    const w = Math.max(240, Math.max(...lines.map(textWidth)) + 80, buttons.length * (bw + 10) + 20);
    const h = lines.length * FONT_H + 100;
    const win = new Window({ title, w, h, x: (desktop.width - w) >> 1, y: (desktop.height - h) >> 1, icon: 'info', resizable: false });
    win.paintClient = (g) => {
        drawIcon(g, 'info', 14, 12);
        lines.forEach((l, i) => g.text(58, 18 + i * FONT_H, l));
    };
    const bx0 = (w - 8 - buttons.length * (bw + 10) + 10) >> 1;
    buttons.forEach((b, i) => {
        const btn = win.add(new Button(bx0 + i * (bw + 10), h - 64, bw, 24, b, () => { win.close(); onChoice?.(b); }));
        if (i === 0) win.focus = btn;
    });
    desktop.open(win);
    return win;
}

// Universal File / Folder Picker dialog for Kiwi apps.
// opts: { title, dir, mode: 'file' | 'dir' | 'save', defaultName, onSelect }
export function openFileDialog(desktop, opts = {}) {
    const mode = opts.mode || 'file';
    let cwd = opts.dir || desktop.user?.home || '/';
    const w = 480, h = 340;
    const title = opts.title || (mode === 'dir' ? 'Select Folder' : mode === 'save' ? 'Save File' : 'Open File');
    const win = new Window({ title, w, h, x: (desktop.width - w) >> 1, y: (desktop.height - h) >> 1, icon: 'folder', minW: 360, minH: 260 });

    const upBtn = win.add(new Button(8, 8, 44, 24, 'Up', () => {
        const p = cwd.replace(/\/+$/, '').split('/').slice(0, -1).join('/') || '/';
        go(p);
    }));
    const dirField = win.add(new TextField(58, 8, w - 74, cwd, { onEnter: (t) => go(t.trim() || '/') }));
    const list = win.add(new ListView(8, 38, w - 24, h - 134, {
        columns: [{ title: 'Name', w: 280 }, { title: 'Type', w: 70 }, { title: 'Size', w: 80, align: 'r' }],
        onSelect: (r) => {
            if (r && (mode === 'dir' || r.type === 'file')) nameField.value = r.name;
        },
        onActivate: (r) => {
            if (!r) return;
            if (r.type === 'dir') {
                if (mode === 'dir') { win.close(); opts.onSelect?.(r.full); }
                else go(r.full);
            } else if (mode !== 'dir') {
                win.close();
                opts.onSelect?.(r.full);
            }
        },
    }));
    const nameField = win.add(new TextField(8, 0, w - 190, opts.defaultName || '', { onEnter: () => confirm() }));
    const okBtn = win.add(new Button(0, 0, 82, 24, mode === 'dir' ? 'Select' : mode === 'save' ? 'Save' : 'Open', () => confirm()));
    const cancelBtn = win.add(new Button(0, 0, 82, 24, 'Cancel', () => win.close()));

    function go(dir) {
        let entries;
        try { entries = sys.readdir(dir); } catch { return; }
        cwd = dir;
        dirField.value = dir;
        entries.sort((a, b) => (a.type === b.type ? (a.name < b.name ? -1 : 1) : a.type === 'dir' ? -1 : 1));
        list.setRows(entries
            .filter(e => mode !== 'dir' || e.type === 'dir')
            .map(e => ({
                icon: e.type === 'dir' ? 'folder' : 'file',
                name: e.name,
                type: e.type,
                full: (dir === '/' ? '' : dir) + '/' + e.name,
                cells: [e.name, e.type, e.type === 'dir' ? '' : `${e.size} B`],
            })), false);
        if (list.rows.length) list.select(0);
    }

    function confirm() {
        const typed = nameField.value.trim();
        if (mode === 'dir') {
            const target = typed ? ((cwd === '/' ? '' : cwd) + '/' + typed) : cwd;
            win.close();
            opts.onSelect?.(target);
            return;
        }
        if (!typed) {
            const r = list.selectedRow;
            if (r?.type === 'dir') return go(r.full);
            if (r) { win.close(); opts.onSelect?.(r.full); }
            return;
        }
        const full = typed.startsWith('/') ? typed : ((cwd === '/' ? '' : cwd) + '/' + typed);
        win.close();
        opts.onSelect?.(full);
    }

    win.layout = (cw, ch) => {
        upBtn.move(8, 8, 44, 24);
        dirField.move(58, 8, cw - 66, 24);
        list.move(8, 38, cw - 16, ch - 80);
        nameField.move(8, ch - 32, cw - 186, 24);
        okBtn.move(cw - 172, ch - 32, 80, 24);
        cancelBtn.move(cw - 88, ch - 32, 80, 24);
    };
    win.onOpen = () => go(cwd);
    desktop.open(win);
    return win;
}

// ------------------------------------------------------------------ desktop
const TASKBAR_H = 48; // centered, translucent Windows 11-style taskbar
const TASKBAR_CLASSIC_H = 28;

export class Desktop {
    constructor(width = 800, height = 600) {
        if (!gfx.open(width, height)) throw new Error('cannot open /dev/fb0 (is this QEMU with -vga std?)');
        const s = gfx.size();
        this.width = s.width;
        this.height = s.height;
        this.windows = [];
        this.apps = [];
        this.icons = [];
        this.mx = this.width >> 1;
        this.my = this.height >> 1;
        this.buttons = 0;
        this.dirty = null;
        this.menu = null;
        this.drag = null;
        this.lastClick = { t: 0, x: -99, y: -99 };
        this.quit = false;
        this.clockText = '';
        this.popup = null;                  // open context menu
        this.programs = new Map();          // client slot -> ProgramWindow
        this.children = new Set();          // processes we started
        this.config = readConfig();
        this.configStamp = configStamp();
        this.translucency = this.config.transparency !== '0' && this.config.transparency !== 'false';
        this.blur = this.config.blur !== '0' && this.config.blur !== 'false';
        this.modern = gfx.gpuDriverActive();            // gpud down => classic Kiwi/Windows 95 UI
        this.user = loadUser();
        const on64 = sys.uname().machine === 'x86_64';
        const cfgWall = (on64 && this.config.wallpaper === 'pattern:windows11') ? '' : this.config.wallpaper;
        const defWall = on64 ? 'image:/usr/share/wallpapers/bloom-x64.png' : DEFAULT_WALLPAPER;
        this.setWallpaper(cfgWall || defWall, false);
        gfx.wmServe();
        gfx.cursor(this.mx, this.my);
    }

    get taskbarHeight() { return this.modern ? TASKBAR_H : TASKBAR_CLASSIC_H; }
    get workArea() { return { x: 0, y: 0, w: this.width, h: this.height - this.taskbarHeight }; }

    // ---- background
    setWallpaper(spec, save = true) {
        if (!gfx.wallpaper(spec)) gfx.wallpaper(spec = DEFAULT_WALLPAPER);
        this.config.wallpaper = spec;
        if (save) {
            writeConfig(this.config);
            this.configStamp = configStamp();
        }
        this.invalidate();
    }
    setTranslucency(on) {
        this.translucency = !!on;
        this.config.transparency = this.translucency ? '1' : '0';
        writeConfig(this.config);
        this.configStamp = configStamp();
        this.invalidate();
    }
    setBlur(on) {
        this.blur = !!on;
        this.config.blur = this.blur ? '1' : '0';
        writeConfig(this.config);
        this.configStamp = configStamp();
        this.invalidate();
    }
    nextWallpaper() {
        const list = wallpaperChoices();
        const i = list.findIndex(w => w.spec === this.config.wallpaper);
        this.setWallpaper(list[(i + 1) % list.length].spec);
    }

    // ---- other programs
    spawnProgram(path, args = []) {
        const nul = sys.open('/dev/null', sys.O_RDWR);
        try {
            const pid = sys.spawn(path, [path.split('/').pop(), ...args], { stdin: nul, stdout: nul, stderr: nul });
            this.children.add(pid);
            return pid;
        } catch (e) {
            messageBox(this, 'Run', `Could not start ${path}:\n${e.message}`);
            return 0;
        } finally {
            sys.close(nul);
        }
    }
    reap() {
        for (let st; this.children.size && (st = sys.wait(-1, true));) this.children.delete(st.pid);
    }

    // program windows come and go through the shared registry
    pollClients() {
        const seen = new Set();
        for (const c of gfx.wmPoll()) {
            seen.add(c.slot);
            let win = this.programs.get(c.slot);
            if (c.gone) {
                if (win) Window.prototype.close.call(win);
                this.programs.delete(c.slot);
                gfx.wmRelease(c.slot);
                continue;
            }
            if (!win) {
                win = new ProgramWindow(c);
                const n = this.programs.size;
                const wa = this.workArea;
                win.x = Math.max(wa.x, Math.min(wa.x + wa.w - win.w, wa.x + 90 + n * 24));
                win.y = Math.max(wa.y, Math.min(wa.y + wa.h - win.h, wa.y + 18 + n * 24));
                this.programs.set(c.slot, win);
                this.open(win);
                continue;
            }
            if (c.frame !== win.frame || c.title !== win.title) {
                win.frame = c.frame;
                if (c.title !== win.title) win.setTitle(c.title);
                if (!win.minimized) this.invalidate(win.rect);
            }
            if (win.closeAsked && sys.uptime() - win.closeAsked > 2000) {
                try { sys.kill(win.pid, sys.SIGTERM); } catch {}
                win.closeAsked = sys.uptime();
            }
            const focused = win === this.top;
            if (focused !== win.focused) { win.focused = focused; gfx.wmFlags(c.slot, focused ? gfx.WMC_FOCUSED : 0); }
        }
        for (const [slot, win] of this.programs)       // a client vanished without saying so
            if (!seen.has(slot)) { Window.prototype.close.call(win); this.programs.delete(slot); }
    }

    // ---- apps and icons
    register(app) {
        this.apps.push(app);
        if (app.desktopIcon !== false) {
            const i = this.icons.length;
            const perCol = Math.max(1, Math.floor((this.height - this.taskbarHeight - 10) / 74));
            this.icons.push({ app, x: 8 + Math.floor(i / perCol) * 90, y: 10 + (i % perCol) * 74, selected: false });
        }
    }
    launch(id, args) {
        const app = this.apps.find(a => a.id === id);
        if (!app) return null;
        if (app.program) { this.spawnProgram(app.program, app.args || []); return null; }
        if (app.single) {
            const w = this.windows.find(x => x.app === app);
            if (w) { w.minimized = false; this.raise(w); return w; }
        }
        let win;
        try {
            win = app.create(this, args);
        } catch (e) {
            const title = this.isProtectedMode() ? 'Unhandled Exception' : app.title;
            messageBox(this, title, `${app.title}: ${e?.message || e}`);
            return null;
        }
        win.app = app;
        win.icon ??= app.icon;
        this.open(win);
        return win;
    }

    // ---- window management
    open(win) {
        win.desktop = this;
        const n = this.windows.length;
        const wa = this.workArea;
        if (win.resizable) {
            win.w = Math.min(win.w, wa.w);
            win.h = Math.min(win.h, wa.h);
        }
        if (win.x + win.w > wa.x + wa.w) win.x = Math.max(wa.x, wa.x + wa.w - win.w - 8 - n * 4);
        if (win.y + win.h > wa.y + wa.h) win.y = Math.max(wa.y, wa.y + wa.h - win.h - n * 4);
        if (win.x < wa.x) win.x = wa.x;
        if (win.y < wa.y) win.y = wa.y;
        this.windows.push(win);
        win._anim = { start: sys.uptime(), dur: 140, dy: 12 };
        win.resized();
        if (!win.focus) win.focus = win.widgets.find(w => w.focusable) || null;
        this.invalidate(win.rect);
        this.invalidateTaskbar();
        win.onOpen?.();
    }
    close(win) {
        const i = this.windows.indexOf(win);
        if (i < 0) return;
        win.onClose?.();
        this.windows.splice(i, 1);
        this.invalidate(win.rect);
        this.invalidateTaskbar();
        const top = this.top;
        if (top) this.invalidate(top.rect);
    }
    get top() {
        for (let i = this.windows.length - 1; i >= 0; i--) if (!this.windows[i].minimized) return this.windows[i];
        return null;
    }
    raise(win) {
        const old = this.top;
        const i = this.windows.indexOf(win);
        if (i >= 0) this.windows.splice(i, 1);
        this.windows.push(win);
        win.minimized = false;
        this.invalidate(win.rect);
        if (old && old !== win) this.invalidate(old.rect);
        this.invalidateTaskbar();
    }
    minimize(win) {
        win.minimized = true;
        this.invalidate(win.rect);
        this.invalidateTaskbar();
        const t = this.top;
        if (t) this.invalidate(t.rect);
    }

    toggleMaximize(win) {
        this.invalidate(win.rect);
        if (win.maximized) {
            Object.assign(win, win.maximized);
            win.maximized = null;
        } else if (win.resizable) {
            win.maximized = win.rect;
            const wa = this.workArea;
            Object.assign(win, { x: wa.x, y: wa.y, w: wa.w, h: wa.h });
        }
        win.resized();
        this.raise(win);
        this.invalidate(win.rect);
    }

    // ---- damage and painting
    invalidate(r = { x: 0, y: 0, w: this.width, h: this.height }) {
        this.dirty = union(this.dirty, r);
    }
    invalidateTaskbar() { const h = this.taskbarHeight; this.invalidate({ x: 0, y: this.height - h, w: this.width, h }); }

    sceneContext(bounds) { return new G(0, 0, bounds); }
    rendererReady() { return true; }
    gpuEffectsActive() { return gfx.gpuDriverActive(); }

    paintBackdrop() {
        gfx.wallpaperDraw(0, 0, this.width, this.height);
    }

    paint() {
        if (!this.dirty) return;
        this.dirty = null;
        this.modern = this.gpuEffectsActive();   // live DWM fallback when gpud is stopped/crashes
        // Translucency needs a correctly composed backdrop. Recompose the
        // complete scene; invalidation remains cheap for callers.
        const d = { x: 0, y: 0, w: this.width, h: this.height };
        const g = this.sceneContext(d);
        g.use();
        if (this.paintBackdrop() === false) return;
        this.paintIcons(g);
        const top = this.top;
        const now = sys.uptime();
        let animating = false;
        for (const w of this.windows) {
            if (w.minimized) continue;
            let dy = 0;
            if (w._anim) {
                const t = Math.min(1, (now - w._anim.start) / w._anim.dur);
                const ease = 1 - Math.pow(1 - t, 3);
                dy = Math.round(w._anim.dy * (1 - ease));
                if (t < 1) animating = true;
                else delete w._anim;
            }
            if (dy) w.paint(g.sub(0, dy, this.width, this.height), w === top);
            else w.paint(g, w === top);
        }
        this.animating = animating;
        this.paintTaskbar(g);
        if (this.menu) this.paintMenu(g);
        if (this.popup) this.paintPopup(g);
        if (this.drag?.mode === 'outline') this.paintOutline(g);
        activeG = null;
        gfx.clip();
        if (this.rendererReady()) gfx.flush(0, 0, this.width, this.height);
    }

    // icon labels wrap into at most two centred lines of 10 characters
    iconLabel(title) {
        const out = [];
        let line = '';
        for (const word of title.split(' ')) {
            if (line && (line + ' ' + word).length > 10) { out.push(line); line = word; }
            else line = line ? line + ' ' + word : word;
        }
        out.push(line);
        return out.slice(0, 2);
    }
    paintIcons(g) {
        for (const ic of this.icons) {
            drawIcon(g, ic.app.icon, ic.x + 26, ic.y);
            this.iconLabel(ic.app.title).forEach((l, i) => {
                const tw = textWidth(l);
                const lx = ic.x + 42 - (tw >> 1), ly = ic.y + 35 + i * FONT_H;
                if (ic.selected && this.modern) g.roundBlend(lx - 3, ly, tw + 6, FONT_H, C.accentBlue, 220, 3);
                else if (ic.selected) g.fill(lx - 2, ly, tw + 4, FONT_H, C.navy);
                else g.text(lx + 1, ly + 1, l, C.black, -1, 0);       // readable on any background
                g.text(lx, ly, l, C.white);
            });
        }
    }

    startRect() {
        if (!this.modern) return { x: 2, y: this.height - this.taskbarHeight + 4, w: 66, h: 22 };
        const n = this.windows.length, total = 44 + n * 48;
        const x = Math.max(8, Math.min(Math.floor((this.width - total) / 2), this.width - 148 - total));
        return { x, y: this.height - this.taskbarHeight + 6, w: 44, h: 36 };
    }

    taskButtons() {
        const start = this.startRect();
        if (!this.modern) {
            const x0 = 72, avail = this.width - x0 - 80, w = Math.min(150, Math.floor(avail / Math.max(1, this.windows.length)) - 4);
            return this.windows.map((win, i) => ({ win, x: x0 + i * (w + 4), y: start.y, w, h: start.h }));
        }
        return this.windows.map((win, i) => ({ win, x: start.x + 44 + i * 48, y: start.y, w: 48, h: start.h }));
    }

    paintTaskbar(g) {
        const y = this.height - this.taskbarHeight;
        if (!this.modern) {
            g.fill(0, y, this.width, this.taskbarHeight, C.silver); g.fill(0, y + 1, this.width, 1, C.hilight);
            const start = this.startRect(), p = this.menu ? 1 : 0;
            g.button(start.x, start.y, start.w, start.h, '', !!this.menu); drawIcon(g, 'kiwi', start.x + 4 + p, start.y + 3 + p, 16); g.text(start.x + 24 + p, start.y + 3 + p, 'Start', C.text, -1, gfx.BOLD);
            const top = this.top;
            for (const b of this.taskButtons()) { const active = b.win === top; if (active) g.dither(b.x + 2, b.y + 2, b.w - 4, b.h - 4, C.silver, C.hilight); g.bevel(b.x, b.y, b.w, b.h, active ? gfx.BUTTON_DOWN : gfx.BUTTON_UP); if (!active) g.fill(b.x + 2, b.y + 2, b.w - 4, b.h - 4, C.silver); const sub = g.sub(b.x + 3, b.y + 2, b.w - 8, b.h - 4); drawIcon(sub, b.win.icon || 'file', active ? 1 : 0, active ? 1 : 0, 16); sub.text(21 + (active ? 1 : 0), 1 + (active ? 1 : 0), b.win.title, C.text, -1, active ? gfx.BOLD : 0); }
            const d = new Date(), hh = String(d.getUTCHours()).padStart(2, '0'), mm = String(d.getUTCMinutes()).padStart(2, '0'), tw = 70;
            this.clockText = hh + ':' + mm; g.bevel(this.width - tw - 4, y + 4, tw, 22, gfx.SUNKEN); g.text(this.width - tw + 2, y + 7, this.clockText); return;
        }
        const tx = 8, tw = this.width - 16, ty = y + 4, th = this.taskbarHeight - 8;
        if (this.translucency && this.blur !== false) g.roundBlur(tx, ty, tw, th, 8, 10);
        g.roundBlend(tx, ty, tw, th, C.taskbar, this.translucency ? 224 : 255, 10);
        g.roundFrame(tx, ty, tw, th, C.border, 10);
        const start = this.startRect();
        if (this.menu) g.roundBlend(start.x + 4, start.y + 2, 36, 32, C.hover, 255, 6);
        drawIcon(g, 'windows', start.x + 14, start.y + 10, 16);
        const top = this.top;
        for (const b of this.taskButtons()) {
            const active = b.win === top;
            if (active) g.roundBlend(b.x + 4, b.y + 2, 40, 32, C.accentBlue, 38, 6);
            drawIcon(g.sub(b.x + 16, b.y + 10, 16, 16), b.win.icon || 'file', 0, 0, 16);
            if (active) g.fill(b.x + 20, b.y + b.h - 3, 8, 2, C.accent);
            if (b.win.minimized) g.fill(b.x + 20, b.y + b.h - 3, 8, 1, C.disabled);
        }
        const d = new Date();
        const hh = String(d.getUTCHours()).padStart(2, '0'), mm = String(d.getUTCMinutes()).padStart(2, '0');
        const date = String(d.getUTCMonth() + 1).padStart(2, '0') + '/' + String(d.getUTCDate()).padStart(2, '0') + '/' + d.getUTCFullYear();
        this.clockText = hh + ':' + mm;
        const cx = this.width - 108;
        g.text(cx, y + 7, this.clockText, C.text);
        g.text(cx, y + 25, date, C.disabled);
        drawUserTile(g.sub(this.width - 42, y + 8, 32, 32), this.user, 0, 0, 32);
    }

    // ---- start menu
    menuItems() {
        return [
            ...this.apps.filter(a => a.menu !== false).map(a => ({ label: a.title, icon: a.icon, run: () => this.launch(a.id) })),
            null,
            { label: userLabel(this.user), icon: 'user', run: () => this.launch('user') },
            { label: 'Shut Down...', icon: 'power', run: () => this.shutdownDialog() },
        ];
    }
    menuRect() {
        const items = this.menuItems();
        if (!this.modern) { const h = items.reduce((n, it) => n + (it ? 26 : 8), 0) + 6; return { x: 2, y: this.height - this.taskbarHeight - h + 2, w: 200, h, items }; }
        const h = 32 + items.reduce((n, it) => n + (it ? 32 : 8), 0) + 16, w = Math.min(320, this.width - 16);
        return { x: Math.max(8, Math.floor((this.width - w) / 2)), y: Math.max(8, this.height - this.taskbarHeight - h - 8), w, h, items };
    }
    paintMenu(g) {
        const m = this.menuRect();
        if (!this.modern) {
            g.fill(m.x, m.y, m.w, m.h, C.silver); g.bevel(m.x, m.y, m.w, m.h, gfx.WINDOW_EDGE); g.fill(m.x + 3, m.y + 3, 22, m.h - 6, C.shadow);
            'Kiwi'.split('').forEach((ch, i, a) => g.text(m.x + 10, m.y + m.h - 8 - (a.length - i) * 16, ch, C.white, -1, gfx.BOLD));
            let cy = m.y + 3;
            m.items.forEach((it, i) => { if (!it) { g.fill(m.x + 28, cy + 3, m.w - 32, 1, C.shadow); g.fill(m.x + 28, cy + 4, m.w - 32, 1, C.hilight); cy += 8; return; } const hot = this.menu.hover === i; if (hot) g.fill(m.x + 26, cy, m.w - 29, 26, C.navy); drawIcon(g, it.icon, m.x + 30, cy + 5, 16); g.text(m.x + 52, cy + 5, it.label, hot ? C.white : C.text); it.y = cy; cy += 26; }); return;
        }
        g.roundBlend(m.x + 3, m.y + 5, m.w, m.h, C.black, 32, 10);
        if (this.translucency && this.blur !== false) g.roundBlur(m.x, m.y, m.w, m.h, 6, 10);
        g.roundBlend(m.x, m.y, m.w, m.h, C.menu, this.translucency ? 238 : 255, 10);
        g.roundFrame(m.x, m.y, m.w, m.h, C.border, 10);
        g.text(m.x + 14, m.y + 8, 'Pinned', C.text, -1, gfx.BOLD);
        g.text(m.x + m.w - 50, m.y + 8, 'All apps', C.disabled);
        let y = m.y + 32;
        m.items.forEach((it, i) => {
            if (!it) { g.fill(m.x + 12, y + 3, m.w - 24, 1, C.border); y += 8; return; }
            const hot = this.menu.hover === i;
            if (hot) g.roundBlend(m.x + 8, y + 1, m.w - 16, 30, C.hover, 255, 4);
            drawIcon(g, it.icon, m.x + 12, y + 7, 16);
            g.text(m.x + 36, y + 7, it.label, C.text, -1, it.bold ? gfx.BOLD : 0);
            if (it.checked) g.glyph(m.x + m.w - 24, y + 8, gfx.GLYPH_CHECK, C.accent);
            it.y = y;
            y += 32;
        });
    }
    menuHit(x, y) {
        const m = this.menuRect();
        if (!inside(m, x, y)) return -2;
        let yy = m.y + (this.modern ? 32 : 3);
        for (let i = 0; i < m.items.length; i++) {
            const hgt = m.items[i] ? (this.modern ? 32 : 26) : 8;
            if (y >= yy && y < yy + hgt && (this.modern || x >= m.x + 26)) return m.items[i] ? i : -1;
            yy += hgt;
        }
        return -1;
    }
    toggleMenu(open = !this.menu) {
        if (this.menu) this.invalidate(this.menuRect());
        this.menu = open ? { hover: -1 } : null;
        if (this.menu) this.invalidate(this.menuRect());
        this.invalidateTaskbar();
    }

    // ---- context menus
    // items: { label, run, disabled, checked } or null for a separator
    openPopup(x, y, items) {
        this.closePopup();
        if (!items?.length) return;
        const w = Math.max(...items.map(it => it ? textWidth(it.label) : 0)) + 44;
        const h = items.reduce((n, it) => n + (it ? 24 : 8), 0) + 8;
        const wa = this.workArea;
        const px = Math.max(wa.x + 2, Math.min(x, wa.x + wa.w - w - 4));
        const py = Math.max(wa.y + 2, Math.min(y, wa.y + wa.h - h - 4));
        this.popup = { x: px, y: py, w, h, items, hover: -1 };
        this.invalidate(this.popup);
    }
    closePopup() {
        if (this.popup) this.invalidate(this.popup);
        this.popup = null;
    }
    popupHit(x, y) {
        const p = this.popup;
        if (!inside(p, x, y)) return -2;
        let yy = p.y + 4;
        for (let i = 0; i < p.items.length; i++) {
            const h = p.items[i] ? 24 : 8;
            if (y >= yy && y < yy + h) return p.items[i] && !p.items[i].disabled ? i : -1;
            yy += h;
        }
        return -1;
    }
    paintPopup(g) {
        const p = this.popup;
        if (!this.modern) { g.fill(p.x, p.y, p.w, p.h, C.silver); g.bevel(p.x, p.y, p.w, p.h, gfx.WINDOW_EDGE); let cy = p.y + 4; p.items.forEach((it, i) => { if (!it) { g.fill(p.x + 4, cy + 3, p.w - 8, 1, C.shadow); g.fill(p.x + 4, cy + 4, p.w - 8, 1, C.hilight); cy += 8; return; } const hot = p.hover === i; if (hot) g.fill(p.x + 3, cy, p.w - 6, 24, C.navy); const fg = it.disabled ? C.shadow : hot ? C.white : C.text; if (it.checked) g.glyph(p.x + 8, cy + 4, gfx.GLYPH_CHECK, fg); g.text(p.x + 26, cy + 4, it.label, fg, -1, it.bold ? gfx.BOLD : 0); cy += 24; }); return; }
        g.roundBlend(p.x + 2, p.y + 3, p.w, p.h, C.black, 28, 6);
        if (this.translucency && this.blur !== false) g.roundBlur(p.x, p.y, p.w, p.h, 5, 6);
        g.roundBlend(p.x, p.y, p.w, p.h, C.menu, this.translucency ? 240 : 255, 6);
        g.roundFrame(p.x, p.y, p.w, p.h, C.border, 6);
        let y = p.y + 4;
        p.items.forEach((it, i) => {
            if (!it) { g.fill(p.x + 8, y + 3, p.w - 16, 1, C.border); y += 8; return; }
            const hot = p.hover === i;
            if (hot) g.roundBlend(p.x + 4, y, p.w - 8, 24, C.hover, 255, 4);
            const fg = it.disabled ? C.disabled : C.text;
            if (it.checked) g.glyph(p.x + 10, y + 4, gfx.GLYPH_CHECK, C.accent);
            g.text(p.x + 28, y + 4, it.label, fg, -1, it.bold ? gfx.BOLD : 0);
            y += 24;
        });
    }
    windowMenu(win) {
        return [
            { label: win.minimized ? 'Restore' : 'Minimize', run: () => win.minimized ? this.raise(win) : this.minimize(win) },
            { label: win.maximized ? 'Restore size' : 'Maximize', disabled: !win.resizable && !win.maximized, run: () => this.toggleMaximize(win) },
            null,
            { label: 'Close', bold: true, run: () => win.close() },
        ];
    }
    desktopMenu() {
        const current = this.config.wallpaper;
        return [
            { label: 'Next background', run: () => this.nextWallpaper() },
            ...wallpaperChoices().slice(0, 6).map(w => ({ label: w.name, checked: w.spec === current, run: () => this.setWallpaper(w.spec) })),
            { label: 'Backgrounds...', run: () => this.launch('backgrounds') },
            null,
            { label: 'Command Prompt', run: () => this.launch('run') },
            { label: 'Drivers...', run: () => this.launch('drivers') },
            { label: 'Refresh', run: () => this.invalidate() },
            null,
            { label: 'About Kiwi', run: () => this.launch('about') },
        ];
    }
    contextMenuAt(x, y) {
        const ty = this.height - this.taskbarHeight;
        if (y >= ty) {
            const b = this.taskButtons().find(b => inside(b, x, y));
            return b ? this.windowMenu(b.win) : [
                { label: 'Drivers...', run: () => this.launch('drivers') },
                { label: 'Task Manager', run: () => this.launch('taskmgr') },
            ];
        }
        const win = this.windowAt(x, y);
        if (!win) return this.desktopMenu();
        if (win !== this.top) this.raise(win);
        const part = gfx.hit(win.x, win.y, win.w, win.h, x, y);
        if (part === 'client') {
            const c = win.client;
            if (win instanceof ProgramWindow) { win.pointer(x - c.x, y - c.y, 2); return win.contextMenu(); }
            return win.contextMenu(x - c.x, y - c.y);
        }
        return this.windowMenu(win);
    }

    shutdownDialog() {
        messageBox(this, 'Shut Down Kiwi', 'What do you want the computer to do?', ['Exit to shell', 'Power off', 'Cancel'], (c) => {
            if (c === 'Exit to shell') this.quit = true;
            if (c === 'Power off') { gfx.close(); sys.poweroff(); }
        });
    }

    paintOutline(g) {
        const r = this.drag.rect;
        for (let i = 0; i < 2; i++) {
            g.fill(r.x + i, r.y, 1, r.h, C.accent);
            g.fill(r.x + r.w - 1 - i, r.y, 1, r.h, C.accent);
            g.fill(r.x, r.y + i, r.w, 1, C.accent);
            g.fill(r.x, r.y + r.h - 1 - i, r.w, 1, C.accent);
        }
    }

    // ---- input
    windowAt(x, y) {
        for (let i = this.windows.length - 1; i >= 0; i--) {
            const w = this.windows[i];
            if (!w.minimized && inside(w.rect, x, y)) return w;
        }
        return null;
    }

    mouse(ev) {
        this.mx = Math.max(0, Math.min(this.width - 1, this.mx + ev.dx));
        this.my = Math.max(0, Math.min(this.height - 1, this.my + ev.dy));
        gfx.cursor(this.mx, this.my);
        const was = this.buttons;
        this.buttons = ev.buttons;
        const x = this.mx, y = this.my;
        const e = { buttons: ev.buttons, double: false, mods: 0 };
        if ((ev.buttons & 2) && !(was & 2)) {
            if (this.menu) this.toggleMenu(false);
            this.openPopup(x, y, this.contextMenuAt(x, y));
            return;
        }
        if (this.popup && (ev.buttons & 1) && !(was & 1)) {
            const i = this.popupHit(x, y);
            const it = i >= 0 ? this.popup.items[i] : null;
            if (i !== -1) this.closePopup();
            it?.run?.();
            return;
        }
        if ((ev.buttons & 1) && !(was & 1)) {
            const now = sys.uptime();
            e.double = now - this.lastClick.t < 450 && Math.abs(x - this.lastClick.x) < 5 && Math.abs(y - this.lastClick.y) < 5;
            this.lastClick = { t: e.double ? 0 : now, x, y };
            this.press(x, y, e);
        } else if (!(ev.buttons & 1) && (was & 1)) {
            this.release(x, y, e);
        } else {
            this.motion(x, y, e);
        }
    }

    press(x, y, e) {
        if (this.menu) {
            const i = this.menuHit(x, y);
            if (i !== -2) {
                const it = this.menuRect().items[i];
                this.toggleMenu(false);
                it?.run();
                return;
            }
            this.toggleMenu(false);
        }
        const ty = this.height - this.taskbarHeight;
        if (y >= ty) {
            if (inside(this.startRect(), x, y)) { this.toggleMenu(); return; }
            const b = this.taskButtons().find(b => inside(b, x, y));
            if (b) {
                if (b.win === this.top) this.minimize(b.win);
                else this.raise(b.win);
            }
            return;
        }
        const win = this.windowAt(x, y);
        for (const ic of this.icons) {
            const was = ic.selected;
            ic.selected = !win && x >= ic.x && x < ic.x + 84 && y >= ic.y && y < ic.y + 68;
            if (was !== ic.selected) this.invalidate({ x: ic.x, y: ic.y, w: 84, h: 70 });
            if (ic.selected && e.double) this.launch(ic.app.id);
        }
        if (!win) return;
        if (win !== this.top) this.raise(win);
        const part = gfx.hit(win.x, win.y, win.w, win.h, x, y);
        if (part === 'close') { win.close(); return; }
        if (part === 'minimize') { this.minimize(win); return; }
        if (part === 'maximize') { this.toggleMaximize(win); return; }
        if (part === 'title') {
            if (e.double) { this.toggleMaximize(win); return; }
            if (win.maximized) return;
            this.drag = { win, mode: 'move', dx: x - win.x, dy: y - win.y };
            return;
        }
        if (part === 'resize' && win.resizable) {
            this.drag = { win, mode: 'outline', resize: true, ox: x, oy: y, rect: win.rect };
            this.invalidate(win.rect);
            return;
        }
        if (part === 'client') {
            const c = win.client;
            win.mouseDown(x - c.x, y - c.y, e);
        }
    }

    motion(x, y, e) {
        if (this.popup) {
            const i = this.popupHit(x, y);
            const hover = i >= 0 ? i : -1;
            if (hover !== this.popup.hover) { this.popup.hover = hover; this.invalidate(this.popup); }
            return;
        }
        if (this.menu) {
            const i = this.menuHit(x, y);
            const hover = i >= 0 ? i : -1;
            if (hover !== this.menu.hover) { this.menu.hover = hover; this.invalidate(this.menuRect()); }
        }
        // Update modern hover states independently of mouse capture.
        const hoverWin = this.windowAt(x, y);
        const previousHover = this.hoverWin;
        if (previousHover && previousHover !== hoverWin) previousHover.clearHover();
        if (hoverWin) {
            const c = hoverWin.client;
            const localX = x - c.x, localY = y - c.y;
            const part = gfx.hit(hoverWin.x, hoverWin.y, hoverWin.w, hoverWin.h, x, y);
            hoverWin.setHover(localX, localY, part);
        }
        this.hoverWin = hoverWin;

        const d = this.drag;
        if (d?.mode === 'move') {
            const old = d.win.rect;
            const wa = this.workArea;
            d.win.x = Math.max(wa.x - d.win.w + 48, Math.min(wa.x + wa.w - 48, x - d.dx));
            d.win.y = Math.max(wa.y, Math.min(wa.y + wa.h - 24, y - d.dy));
            this.invalidate(old);
            this.invalidate(d.win.rect);
            return;
        }
        if (d?.mode === 'outline') {
            this.invalidate(d.rect);
            const w = d.win;
            const wa = this.workArea;
            const maxW = wa.x + wa.w - w.x, maxH = wa.y + wa.h - w.y;
            d.rect = {
                x: w.x, y: w.y,
                w: Math.min(maxW, Math.max(w.minW, w.w + x - d.ox)),
                h: Math.min(maxH, Math.max(w.minH, w.h + y - d.oy)),
            };
            this.invalidate(d.rect);
            return;
        }
        const active = this.top;
        if (active instanceof ProgramWindow && !active.minimized) {
            const c = active.client;
            if (inside(c, x, y) || this.buttons) active.pointer(x - c.x, y - c.y, this.buttons);
        } else if (active?.capture) {
            const c = active.client;
            active.mouseMove(x - c.x, y - c.y, e);
        }
    }

    release(x, y, e) {
        const d = this.drag;
        this.drag = null;
        if (d?.mode === 'outline') {
            this.invalidate(d.rect);
            this.invalidate(d.win.rect);
            Object.assign(d.win, { w: d.rect.w, h: d.rect.h });
            d.win.resized();
            this.invalidate(d.win.rect);
            return;
        }
        if (d) return;
        const win = this.top;
        if (win instanceof ProgramWindow) {
            const c = win.client;
            win.pointer(x - c.x, y - c.y, 0);
        } else if (win?.capture) {
            const c = win.client;
            win.mouseUp(x - c.x, y - c.y, e);
        }
    }

    key(ev) {
        if (this.popup) {
            if (!ev.down) return;
            const p = this.popup, step = ev.code === KEY.DOWN ? 1 : ev.code === KEY.UP ? -1 : 0;
            if (ev.code === KEY.ESC) this.closePopup();
            else if (step) {
                let i = p.hover;
                for (let n = 0; n < p.items.length; n++) {
                    i = (i + step + p.items.length) % p.items.length;
                    if (p.items[i] && !p.items[i].disabled) break;
                }
                p.hover = i;
                this.invalidate(p);
            } else if (ev.code === KEY.ENTER && p.items[p.hover]) {
                const it = p.items[p.hover];
                this.closePopup();
                it.run?.();
            }
            return;
        }
        if (!ev.down) {
            if (this.top instanceof ProgramWindow) this.top.key(ev);
            return;
        }
        const alt = ev.mods & gfx.MOD_ALT, ctrl = ev.mods & gfx.MOD_CTRL;
        if ((ctrl && ev.code === KEY.ESC) || ev.code === 0x15B /* Windows key */) { this.toggleMenu(); return; }
        if (this.menu && ev.code === KEY.ESC) { this.toggleMenu(false); return; }
        if (alt && ev.code === KEY.TAB && this.windows.length) { this.raise(this.windows[0]); return; }
        if (alt && ev.code === KEY.F4) { this.top ? this.top.close() : this.shutdownDialog(); return; }
        if (this.menu) {
            const items = this.menuRect().items;
            const step = ev.code === KEY.DOWN ? 1 : ev.code === KEY.UP ? -1 : 0;
            if (step) {
                let i = this.menu.hover;
                do { i = (i + step + items.length) % items.length; } while (!items[i]);
                this.menu.hover = i;
                this.invalidate(this.menuRect());
            } else if (ev.code === KEY.ENTER && items[this.menu.hover]) {
                const it = items[this.menu.hover];
                this.toggleMenu(false);
                it.run();
            }
            return;
        }
        this.top?.key(ev);
    }

    isProtectedMode() {
        try { return sys.uname().machine === 'x86_64' && gfx.gpuControl(12) === 1; }
        catch { return false; }
    }
    handleException(where, e) {
        const msg = `${where}: ${e?.message || e}`;
        sys.write(2, `Protected Mode: Unhandled Exception: ${msg}\n`);
        if (this.lastErrMsg === msg && this.windows.some(w => w.title === 'Unhandled Exception')) return;
        this.lastErrMsg = msg;
        try { messageBox(this, 'Unhandled Exception', msg); } catch {}
    }

    // ---- main loop
    run() {
        this.invalidate();
        let lastClock = '';
        while (!this.quit) {
            const mod = gfx.gpuDriverActive();
            if (mod !== this.modern) { this.modern = mod; this.invalidate(); }
            if (!this.rendererReady()) {
                sys.sleep(50);
                continue;
            }
            const prot = this.isProtectedMode();
            const now = sys.uptime();
            let next = now + 1000 - (now % 1000);
            for (const w of this.windows) for (const t of w.timers) next = Math.min(next, t.next);
            next = Math.min(next, now + (this.animating ? 16 : this.programs.size ? 20 : 100));   // animations, program windows, new clients
            const ev = gfx.poll(Math.max(1, next - now));
            const dispatch = (e) => {
                try {
                    if (e.type === 'mouse') this.mouse(e);
                    else this.key(e);
                } catch (err) {
                    if (!prot) throw err;
                    this.handleException(e.type === 'mouse' ? 'Mouse event' : 'Key event', err);
                }
            };
            if (ev) {
                dispatch(ev);
                // drain queued events before repainting
                for (let more; (more = gfx.poll(0));) dispatch(more);
            }
            const t = sys.uptime();
            for (const w of [...this.windows]) {
                for (const tm of w.timers) {
                    if (t >= tm.next) {
                        tm.next = t + tm.ms;
                        try { tm.fn(); } catch (e) {
                            if (prot) this.handleException(w.title || 'Timer', e);
                            else sys.write(2, `gui: timer: ${e.message}\n`);
                        }
                    }
                }
            }
            this.pollClients();
            this.reap();
            const clock = new Date().toISOString().slice(11, 19);
            if (clock !== lastClock) {
                lastClock = clock;
                const stamp = configStamp();            // the `wallpaper` command changed it
                if (stamp !== this.configStamp) {
                    this.configStamp = stamp;
                    this.config = readConfig();
                    this.translucency = this.config.transparency !== '0' && this.config.transparency !== 'false';
                    this.blur = this.config.blur !== '0' && this.config.blur !== 'false';
                    this.setWallpaper(this.config.wallpaper || DEFAULT_WALLPAPER, false);
                }
                this.invalidateTaskbar();
            }
            try {
                this.paint();
            } catch (e) {
                if (!prot) throw e;
                this.handleException('Desktop paint', e);
            }
            if (this.animating) this.invalidate();
        }
        for (const win of this.programs.values()) { try { sys.kill(win.pid, sys.SIGTERM); } catch {} }
        gfx.close();
    }
}

// ------------------------------------------------------------------ settings
export const CONFIG_FILE = '/etc/desktop.conf';
export const DEFAULT_WALLPAPER = 'pattern:windows11';

export function readConfig() {
    const o = {};
    try {
        for (const line of sys.readFile(CONFIG_FILE).split('\n')) {
            const m = /^\s*([A-Za-z_]+)\s*=\s*(.*?)\s*$/.exec(line);
            if (m && !line.trim().startsWith('#')) o[m[1]] = m[2];
        }
    } catch {}
    return o;
}

export function writeConfig(o) {
    const lines = ['# Kiwi desktop settings (see the `wallpaper` command)'];
    for (const [k, v] of Object.entries(o)) lines.push(`${k}=${v}`);
    sys.writeFile(CONFIG_FILE, lines.join('\n') + '\n');
}

function configStamp() {
    const st = sys.stat(CONFIG_FILE);
    return st ? `${st.mtime}:${st.size}` : '';
}

// the backgrounds offered in menus; BMP files in /usr/share/wallpapers too
export function wallpaperChoices() {
    const list = [
        ...gfx.wallpaperPatterns().map(p => ({ name: p[0].toUpperCase() + p.slice(1), spec: `pattern:${p}` })),
        { name: 'Teal', spec: 'color:#008080' },
        { name: 'Midnight', spec: 'color:#101828' },
        { name: 'Slate', spec: 'gradient:#3A4A5C,#151C26' },
        { name: 'Meadow', spec: 'gradient:#7FB35A,#2E5A2A' },
        { name: 'Dusk', spec: 'gradient:#6A4C93,#1B1033' },
    ];
    try {
        for (const e of sys.readdir('/usr/share/wallpapers'))
            if (/\.bmp$/i.test(e.name)) list.push({ name: e.name.replace(/\.bmp$/i, ''), spec: `image:/usr/share/wallpapers/${e.name}` });
    } catch {}
    return list;
}

export default {
    C, KEY, FONT_W, FONT_H, G, Widget, Label, Button, CheckBox, TextField, ListView, TextArea,
    Tabs, Progress, Graph, Canvas, Window, ProgramWindow, Desktop, messageBox, openFileDialog, drawIcon, textWidth,
    intersect, union, readConfig, writeConfig, wallpaperChoices, DEFAULT_WALLPAPER,
};
