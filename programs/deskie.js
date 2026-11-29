#!/bin/kjs
import * as sys from 'sys';
import * as gfx from 'gfx';
import * as kernel from 'kernel';
import drv from 'drv';
import { loadConfig as loadNetConfig } from 'net';
import { Desktop, G, drawIcon, Window, Label, Button, readConfig, writeConfig } from 'gui';
import files from 'apps/files';
import notes from 'apps/notepad';
import calc from 'apps/calc';
import photos from 'apps/photos';
import browser from 'apps/browser';
import netexplorer from 'apps/netexplorer';
import installer from 'apps/installer';
import run from 'apps/run';
import settings, { palettes } from 'apps/kisettings';
import tasks from 'apps/taskmgr';

const PANEL = 38;
const glass = 0x10161f, slate = 0x222c3a, sky = 0x38bdf8, skyDeep = 0x0ea5e9, inkText = 0xf1f5f9, borderCol = 0x2e3b4e;
const clamp = (value, low, high) => Math.max(low, Math.min(value, high));

// All Ki apps use the same accessible controls and hit boxes as their
// standalone versions, with a Deskie-specific 2026 frosted-glass context.
class DeskieGraphics extends G {
    button(x, y, w, h, label, pressed, focused) {
        this.roundBlend(x, y, w, h, pressed ? skyDeep : (focused ? 0x293648 : slate), 245, 5);
        this.roundFrame(x, y, w, h, focused ? sky : 0x3a4a60, 5);
        this.textCenter(x, y + ((h - 16) >> 1), w, label, pressed ? 0xffffff : inkText);
    }
    field(x, y, w, h) {
        this.roundBlend(x, y, w, h, 0x0e131a, 245, 4);
        this.roundFrame(x, y, w, h, 0x334155, 4);
    }
    checkbox(x, y, label, checked) {
        this.roundBlend(x, y, 16, 16, checked ? skyDeep : 0x18212c, 255, 4);
        this.roundFrame(x, y, 16, 16, checked ? sky : 0x475569, 4);
        if (checked) this.glyph(x, y, gfx.GLYPH_CHECK, 0xffffff);
        this.text(x + 22, y, label, inkText);
    }
}

class Deskie extends Desktop {
    sceneContext(bounds) { return new DeskieGraphics(0, 0, bounds); }
    get taskbarHeight() { return 56; }
    get workArea() { return { x: 0, y: PANEL, w: this.width, h: this.height - PANEL - this.taskbarHeight }; }

    constructor(w, h) {
        super(w, h);
        this.layoutPath = this.user.home + '/.deskie-icons.json';
        try { this.positions = JSON.parse(sys.readFile(this.layoutPath)) || {}; }
        catch { this.positions = {}; }
    }

    register(app) {
        this.apps.push(app);
        const wa = this.workArea;
        const rows = Math.max(1, Math.floor((wa.h - 16) / 78));
        const i = this.icons.length;
        const saved = this.positions[app.id];
        this.icons.push({
            app, selected: false,
            x: clamp(Number.isFinite(saved?.x) ? saved.x : 14 + Math.floor(i / rows) * 96, 0, this.width - 86),
            y: clamp(Number.isFinite(saved?.y) ? saved.y : wa.y + 12 + (i % rows) * 78, wa.y + 6, wa.y + wa.h - 72),
        });
    }

    paintIcons(g) {
        for (const ic of this.icons) {
            if (ic.selected) {
                g.roundBlend(ic.x, ic.y, 84, 68, skyDeep, 72, 6);
                g.roundFrame(ic.x, ic.y, 84, 68, sky, 6);
            }
            drawIcon(g, ic.app.icon, ic.x + 26, ic.y + 4, 32);
            g.textCenter(ic.x + 1, ic.y + 43, 84, ic.app.title, 0x000000);
            g.textCenter(ic.x, ic.y + 42, 84, ic.app.title, 0xf8fafc);
        }
    }

    paintTaskbar(g) {
        // Frosted top navigation bar
        if (this.translucency && this.blur !== false) g.blur(0, 0, this.width, PANEL, 6);
        g.blend(0, 0, this.width, PANEL, 0x0f151e, this.translucency ? 215 : 255);
        g.fill(0, PANEL - 1, this.width, 1, 0x243040);

        g.roundBlend(8, 5, 108, 28, this.menu ? skyDeep : 0x1d2836, 240, 10);
        g.roundFrame(8, 5, 108, 28, this.menu ? sky : 0x334155, 10);
        drawIcon(g, 'kiwi', 16, 11, 16);
        g.text(38, 11, 'Deskie', 0xffffff, -1, gfx.BOLD);

        g.roundBlend(124, 6, 118, 26, 0x161f2b, 200, 8);
        g.text(134, 11, 'Windows (' + this.windows.length + ')', inkText);
        g.text(this.width - 82, 11, new Date().toISOString().slice(11, 19), 0xcbd5e1);

        // Floating glass dock at the bottom
        const y = this.height - this.taskbarHeight;
        const dockX = 10, dockY = y + 6, dockW = this.width - 20, dockH = this.taskbarHeight - 12;
        g.roundBlend(dockX + 2, dockY + 3, dockW, dockH, 0x000000, 28, 10);
        if (this.translucency && this.blur !== false) g.roundBlur(dockX, dockY, dockW, dockH, 6, 10);
        g.roundBlend(dockX, dockY, dockW, dockH, glass, this.translucency ? 222 : 255, 10);
        g.roundFrame(dockX, dockY, dockW, dockH, borderCol, 10);

        const total = this.windows.length * 46;
        const left = Math.floor((this.width - total) / 2);

        const top = this.top;
        this.windows.forEach((win, i) => {
            const bx = left + i * 46;
            const active = win === top;
            if (active) {
                g.roundBlend(bx, y + 10, 38, 34, skyDeep, 65, 6);
                g.roundFrame(bx, y + 10, 38, 34, sky, 6);
            } else {
                g.roundBlend(bx, y + 11, 38, 32, 0x1d2735, 175, 6);
            }
            drawIcon(g, win.icon || 'file', bx + 11, y + 19, 16);
            if (active) g.roundBlend(bx + 12, y + 41, 14, 3, sky, 255, 2);
            else if (win.minimized) g.fill(bx + 15, y + 41, 8, 2, 0x64748b);
        });

        const clock = new Date().toISOString().slice(11, 16);
        const net = this.netStatus();
        const nx = this.width - 154, ny = y + 14, nw = 80, nh = 28;
        g.roundBlend(nx, ny, nw, nh, 0x1d2735, 210, 6);
        g.roundFrame(nx, ny, nw, nh, net.online ? 0x22c55e : 0x475569, 6);
        g.circle(nx + 12, ny + 14, 4, net.online ? 0x22c55e : 0xef4444);
        g.text(nx + 22, ny + 6, net.online ? 'Online' : 'Offline', net.online ? 0xe2e8f0 : 0x94a3b8);
        g.text(this.width - 62, y + 20, clock, 0xe2e8f0);
    }

    netStatus() {
        let link = false, hw = false, driver = 'none';
        try {
            if (drv.status('network').running) {
                for (const line of sys.readFile('/run/net/info').split('\n')) {
                    const m = /^(\w+)=(.+)$/.exec(line.trim());
                    if (!m) continue;
                    if (m[1] === 'link') link = m[2] === '1';
                    if (m[1] === 'hardware') hw = m[2] === '1';
                    if (m[1] === 'driver') driver = m[2];
                }
            }
        } catch {}
        const cfg = loadNetConfig();
        return { online: link && hw, driver, ip: cfg.ip, mac: cfg.mac };
    }

    menuItems() {
        return [...this.apps.map(app => ({ label: app.title, icon: app.icon,
            run: () => this.launch(app.id) })),
            { label: 'Session', icon: 'power', run: () => this.shutdownDialog() }];
    }
    menuRect() {
        const items = this.menuItems(), rows = Math.ceil(items.length / 2);
        return { x: 8, y: PANEL + 6, w: 332, h: rows * 38 + 14, items };
    }
    paintMenu(g) {
        const m = this.menuRect();
        g.roundBlend(m.x + 2, m.y + 4, m.w, m.h, 0x000000, 32, 8);
        if (this.translucency && this.blur !== false) g.roundBlur(m.x, m.y, m.w, m.h, 6, 8);
        g.roundBlend(m.x, m.y, m.w, m.h, 0x131a24, this.translucency ? 240 : 255, 8);
        g.roundFrame(m.x, m.y, m.w, m.h, borderCol, 8);
        m.items.forEach((item, i) => {
            const x = m.x + 8 + (i % 2) * 158, y = m.y + 8 + (i >> 1) * 38;
            if (this.menu.hover === i) {
                g.roundBlend(x, y, 156, 34, skyDeep, 85, 5);
                g.roundFrame(x, y, 156, 34, sky, 5);
            }
            drawIcon(g, item.icon, x + 10, y + 8, 18);
            g.text(x + 36, y + 9, item.label, inkText);
        });
    }
    menuHit(x, y) {
        const m = this.menuRect();
        if (x < m.x || y < m.y || x >= m.x + m.w || y >= m.y + m.h) return -2;
        const col = Math.floor((x - m.x - 8) / 158), row = Math.floor((y - m.y - 8) / 38);
        const index = row * 2 + col;
        return row >= 0 && col >= 0 && col < 2 && index < m.items.length ? index : -1;
    }

    open(win) {
        super.open(win);
    }
    toggleMaximize(win) {
        super.toggleMaximize(win);
    }
    press(x, y, event) {
        if (y < PANEL) {
            if (x < 120) this.toggleMenu();
            else {
                this.toggleMenu(false);
                if (x < 250 && this.windows.length) {
                    this.openPopup(124, PANEL + 4, this.windows.map(win => ({
                        label: win.title, checked: win === this.top, run: () => this.raise(win),
                    })));
                }
            }
            return;
        }
        const taskTop = this.height - this.taskbarHeight;
        if (y >= taskTop) {
            if (x >= this.width - 154 && x < this.width - 74) {
                const st = this.netStatus();
                this.openPopup(this.width - 236, taskTop - 136, [
                    { label: `Status: ${st.online ? 'Online' : 'Offline'} (${st.driver})`, disabled: true },
                    { label: `IPv4: ${st.ip}`, disabled: true },
                    { label: `MAC: ${st.mac}`, disabled: true },
                    null,
                    { label: 'Renew IP (DHCP)', run: () => this.launch('run', { command: 'ifconfig dhcp' }) },
                    { label: 'Open Network Shell', run: () => this.launch('run', { command: 'ifconfig' }) },
                ]);
                return;
            }
            const widthPerApp = 46;
            const total = this.windows.length * widthPerApp;
            const left = Math.floor((this.width - total) / 2);
            const index = Math.floor((x - left) / widthPerApp);
            const button = index >= 0 ? this.windows[index] : null;
            if (button) {
                if (button === this.top) this.minimize(button);
                else this.raise(button);
            }
            return;
        }
        if (!this.menu && !this.windowAt(x, y)) {
            const icon = this.icons.slice().reverse().find(ic =>
                x >= ic.x && x < ic.x + 84 && y >= ic.y && y < ic.y + 68);
            for (const ic of this.icons) ic.selected = ic === icon;
            this.invalidate();
            if (icon && event.double) this.launch(icon.app.id);
            else if (icon) this.drag = { mode: 'icon', icon, dx: x - icon.x, dy: y - icon.y };
            return;
        }
        super.press(x, y, event);
    }
    motion(x, y, event) {
        const d = this.drag;
        if (d?.mode === 'icon') {
            const wa = this.workArea;
            d.icon.x = clamp(x - d.dx, 0, this.width - 84);
            d.icon.y = clamp(y - d.dy, wa.y + 6, wa.y + wa.h - 72);
            this.invalidate();
            return;
        }
        super.motion(x, y, event);
    }
    release(x, y, event) {
        if (this.drag?.mode === 'icon') {
            const ic = this.drag.icon;
            this.positions[ic.app.id] = { x: ic.x, y: ic.y };
            try { sys.writeFile(this.layoutPath, JSON.stringify(this.positions)); }
            catch (e) { sys.write(2, 'Deskie: cannot save icon positions: ' + e.message + '\\n'); }
        }
        super.release(x, y, event);
    }
    launch(id, args = {}) {
        const alias = {
            backgrounds: 'personalization',
            drivers: 'drivers',
            wine: 'wine',
            inspector: 'inspector',
            user: 'accounts',
            about: 'about',
        };
        if (id in alias) {
            const win = super.launch('kisettings', { ...args, section: alias[id] });
            win?.selectSection?.(alias[id]);
            return win;
        }
        const win = super.launch(id, args);
        if (id === 'kisettings' && args?.section) win?.selectSection?.(args.section);
        return win;
    }

    desktopMenu() {
        return [
            { label: 'Applications', run: () => this.toggleMenu(true) },
            { label: 'Settings', run: () => this.launch('kisettings', { section: 'system' }) },
            { label: 'Personalize', run: () => this.launch('kisettings', { section: 'personalization' }) },
            { label: 'Drivers & Watchdog', run: () => this.launch('kisettings', { section: 'drivers' }) },
        ];
    }

    setWallpaper(spec, save = true) {
        if (save) this.config.deskie_theme = 'Wallpaper';
        super.setWallpaper(spec, save);
    }

    gpuEffectsActive() { return true; }

    rendererReady() {
        const pid = gfx.gpuDriverPid();
        if (pid !== this.driver) {
            this.driver = pid;
            this.invalidate();
        }
        return pid > 0;
    }

    paintBackdrop() {
        const theme = this.config.deskie_theme || 'Wallpaper';
        if (theme === 'Wallpaper') {
            super.paintBackdrop();
            return true;
        }
        const colors = palettes[theme] || palettes.Ocean;
        return gfx.gpuBackdrop(...colors);
    }

    theme(name) {
        this.config.deskie_theme = name;
        writeConfig(this.config);
        this.invalidate();
    }
}

// Keep the original app IDs so opening a document from KiFiles reaches KiNotes.
const kiFiles = { ...files, title: 'KiFiles' };
const kiNotes = { ...notes, title: 'KiNotes' };
const kiCalc = { ...calc, title: 'KiCalc' };

const kiSettings = { ...settings, title: 'Settings' };

const suite = [
    [photos, 'KiPhotos'], [browser, 'KiWeb'], [netexplorer, 'KiNet'], [run, 'KiTerminal'], [tasks, 'KiTasks'],
].map(([app, title]) => ({ ...app, title }));
suite.push({ id: 'gfxdemo', title: 'KiDemo', icon: 'computer', program: '/bin/gfxdemo' });

const home = {
    id: 'home', title: 'Deskie Home', icon: 'kiwi', single: true,
    create(desk) {
        const win = new Window({ title: 'Deskie Home', icon: 'kiwi', x: 154, y: 94,
            w: 470, h: 234, resizable: false });
        win.add(new Label(24, 20, 'Your workspace'));
        win.add(new Label(24, 52, 'Open an app or configure Kiwi in Settings.'));
        [kiFiles, kiNotes, kiCalc, kiSettings].forEach((app, index) => {
            win.add(new Button(24 + (index % 2) * 212, 88 + (index >> 1) * 44,
                198, 34, app.title, () => desk.launch(app.id)));
        });
        return win;
    },
};

let desk;
try {
    const bootCfg = readConfig();
    const resMatch = /^(\d+)x(\d+)$/.exec(bootCfg.resolution || '');
    const resW = resMatch ? Math.max(640, Math.min(1920, Number(resMatch[1]))) : 800;
    const resH = resMatch ? Math.max(480, Math.min(1200, Number(resMatch[2]))) : 600;
    desk = new Deskie(resW, resH);
    const isInstalled = !!sys.stat('/etc/installed') || (kernel.system().cmdline || '').includes('root=ext4');
    const allApps = [home, kiSettings, kiFiles, kiNotes, kiCalc, ...suite];
    if (!isInstalled) allApps.push(installer);
    for (const app of allApps) desk.register(app);
    const startupRaw = bootCfg.startup_apps !== undefined ? bootCfg.startup_apps : 'home';
    for (const id of startupRaw.split(',').map(s => s.trim()).filter(Boolean)) {
        desk.launch(id);
    }
    for (;;) {
        try {
            desk.run();
            break;
        } catch (err) {
            if (!desk.isProtectedMode()) throw err;
            desk.handleException('Deskie', err);
        }
    }
} catch (e) {
    gfx.close();
    try { sys.writeFile('/dev/kmsg', 'Deskie: ' + e.message + '\n'); } catch {}
    sys.write(2, 'Deskie: ' + e.message + '\n');
    sys.exit(1);
}
