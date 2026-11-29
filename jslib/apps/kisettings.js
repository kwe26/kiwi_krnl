// Settings: unified Windows 11-style Settings app for Kiwi.
// Combines System, Personalization (Themes & Backgrounds), Accounts,
// Drivers & Critical watchdogs, Wine & Compat (ext4), Kernel Inspector, and About.
import * as sys from 'sys';
import * as gfx from 'gfx';
import * as kernel from 'kernel';
import drv from 'drv';
import hw from 'hw';
import kz from 'kz';
import fmt from 'fmt';
import { compatActive, listDrives } from 'ext4';
import { loadConfig as loadWineCfg, saveConfig as saveWineCfg, createPrefix, listPrograms, apiSummary } from 'wine';
import { accounts, loadUser, saveUser, saveSession, setPassword, createAccount } from 'user';
import {
    Window, Label, Button, CheckBox, TextField, ListView, TextArea, Tabs, Canvas,
    Widget, C, drawIcon, messageBox, wallpaperChoices, writeConfig,
} from 'gui';

export const palettes = {
    Ocean: [0x173153, 0x116868],
    Dusk: [0x342443, 0x804465],
    Slate: [0x202834, 0x536577],
};

const SECTIONS = [
    { id: 'system',          title: 'System',          icon: 'computer' },
    { id: 'personalization', title: 'Personalization', icon: 'settings' },
    { id: 'accounts',        title: 'Accounts',        icon: 'user' },
    { id: 'drivers',         title: 'Drivers',         icon: 'chip' },
    { id: 'wine',            title: 'Wine & Compat',   icon: 'drive' },
    { id: 'inspector',       title: 'Inspector',       icon: 'chart' },
    { id: 'about',           title: 'About',           icon: 'kiwi' },
];

function quote(s) {
    return /^[\w@%+=:,./-]+$/.test(s) ? s : "'" + s.replace(/'/g, "'\\''") + "'";
}

// Sidebar navigation widget
class Sidebar extends Widget {
    constructor(x, y, w, h, items, onSelect) {
        super(x, y, w, h);
        Object.assign(this, { items, onSelect, selected: 0, hover: -1, focusable: true, itemH: 36 });
    }
    paint(g) {
        g.roundBlend(0, 0, this.w, this.h, 0x0f141c, 210, 10);
        g.roundFrame(0, 0, this.w, this.h, C.border, 10);
        this.items.forEach((it, i) => {
            const y = 8 + i * this.itemH;
            const sel = i === this.selected;
            const hot = i === this.hover;
            if (sel) {
                g.roundBlend(6, y, this.w - 12, this.itemH - 4, C.accentBlue, 60, 8);
                g.roundBlend(6, y + 7, 3, this.itemH - 18, C.accent, 255, 2);
            } else if (hot) {
                g.roundBlend(6, y, this.w - 12, this.itemH - 4, C.hover, 180, 8);
            }
            drawIcon(g, it.icon, 16, y + 8, 16);
            g.text(40, y + 8, it.title, sel ? 0xffffff : C.text, -1, sel ? gfx.BOLD : 0);
        });
    }
    mouseMove(x, y) {
        const i = Math.floor((y - 8) / this.itemH);
        const h = (i >= 0 && i < this.items.length) ? i : -1;
        if (h !== this.hover) { this.hover = h; this.invalidate(); }
    }
    mouseDown(x, y) {
        const i = Math.floor((y - 8) / this.itemH);
        if (i >= 0 && i < this.items.length && i !== this.selected) {
            this.selected = i;
            this.invalidate();
            this.onSelect?.(this.items[i], i);
        }
    }
    key(ev) {
        if (ev.code === gfx.KEY_UP) {
            this.selected = (this.selected + this.items.length - 1) % this.items.length;
            this.invalidate(); this.onSelect?.(this.items[this.selected], this.selected); return true;
        }
        if (ev.code === gfx.KEY_DOWN) {
            this.selected = (this.selected + 1) % this.items.length;
            this.invalidate(); this.onSelect?.(this.items[this.selected], this.selected); return true;
        }
        return false;
    }
}

const INSP_TABS = ['System', 'CPU', 'Tables', 'IRQs', 'PCI', 'Memory', 'Log'];
const KV = [{ title: 'Property', w: 165 }, { title: 'Value', w: 320 }];

function inspRows(tab) {
    const s = kernel.system(), u = sys.uname(), z = kz.stats();
    if (tab === 'System') {
        return [
            ['Kernel', `${u.sysname} ${u.release} (${u.version})`],
            ['Command line', s.cmdline || '(none)'],
            ['Uptime', fmt.duration(s.ticks * 1000 / s.hz)],
            ['Processes / Syscalls', `${s.procs} procs, ${s.syscalls} syscalls`],
            ['Physical RAM', `${fmt.bytes(s.totalFrames * 4096)}, ${fmt.bytes(s.freeFrames * 4096)} free`],
            ['zram', `${fmt.bytes(z.zOrig)} in ${fmt.bytes(z.z_bytes)} (${fmt.ratio(z.zOrig, z.z_bytes)})`],
            ['ramfs', `${z.fs_files} files, ${fmt.bytes(z.fs_bytes)} in ${fmt.bytes(z.fs_zbytes)}`],
        ];
    }
    if (tab === 'CPU') {
        const c = hw.cpuInfo();
        const ef = kernel.eflags();
        return [
            ['Processor', c.brand],
            ['Vendor', c.vendor],
            ['Signature', `family ${c.family}, model ${c.model}, stepping ${c.stepping}`],
            ['CR0', `${hw.hex(s.cr0)}  ${hw.flagNames(s.cr0, hw.CR0)}`],
            ['CR2 / CR3', `${hw.hex(s.cr2)} / ${hw.hex(s.cr3)}`],
            ['EFLAGS', `${hw.hex(ef)}  IOPL=${(ef >> 12) & 3}`],
        ];
    }
    if (tab === 'Tables') {
        const rows = hw.decodeGdt().map(d => [`GDT ${hw.hex(d.selector, 2)}`, `${d.type.padEnd(5)} base ${hw.hex(d.base)} limit ${hw.hex(d.limit)} DPL ${d.dpl}`]);
        for (const g of hw.decodeIdt().slice(0, 32))
            rows.push([`IDT ${g.vector}`, `${hw.hex(g.handler)} DPL ${g.dpl} ${hw.vectorName(g.vector === 0x80 ? 48 : g.vector)}`]);
        return rows;
    }
    if (tab === 'IRQs') {
        const counts = kernel.irqs(), max = Math.max(1, ...counts);
        return counts.map((n, v) => (n ? [v === 48 ? 'int 0x80' : `vector ${v}`, `${String(n).padStart(7)}  ${fmt.bar(n / max, 10, '|', ' ')}  ${hw.vectorName(v)}`] : null)).filter(Boolean);
    }
    if (tab === 'PCI') {
        return hw.pciScan().map(d => [`${d.bus}:${d.dev}.${d.fn} ${d.id}`, `${d.vendorName} ${d.name}${d.irq && d.irq !== 0xFF ? ', IRQ ' + d.irq : ''}`]);
    }
    if (tab === 'Memory') {
        const rows = kernel.memoryMap().map(r => [`E820 ${hw.hex(r.addr)}`, `${fmt.bytes(r.len)}  ${hw.MEMTYPES[r.type] || r.type}`]);
        const zr = kernel.zram();
        rows.push(['zram slots', `${zr.slotsUsed}/${zr.slotsTotal} (${zr.sharedObjects} shared)`]);
        rows.push(['zram types', `same ${zr.byType.same}  lz ${zr.byType.lz}  lzh ${zr.byType.lzh}  raw ${zr.byType.raw}`]);
        return rows;
    }
    return [];
}

export default {
    id: 'kisettings', title: 'Settings', icon: 'settings', single: true,
    create(desktop, args = {}) {
        const win = new Window({ title: 'Settings', icon: 'settings', x: 56, y: 44, w: 688, h: 486, minW: 580, minH: 420 });
        const navW = 152;
        const pageWidgets = {};
        const addW = (sec, w) => { (pageWidgets[sec] ??= []).push(w); return win.add(w); };

        let activeIdx = Math.max(0, SECTIONS.findIndex(s => s.id === args.section));
        const sidebar = win.add(new Sidebar(10, 10, navW, 400, SECTIONS, (s, i) => selectSection(i)));
        sidebar.selected = activeIdx;
        const header = win.add(new Label(navW + 24, 14, '', { bold: true }));

        // ---- 1. System & Startup ----
        const sysInfo = addW('system', new ListView(0, 0, 400, 210, { columns: [{ title: 'Item', w: 150 }, { title: 'Status', w: 320 }] }));
        const startupLbl = addW('system', new Label(0, 0, 'Startup Apps (Deskie):', { bold: true }));
        const startupIds = new Set((desktop.config.startup_apps !== undefined ? desktop.config.startup_apps : 'home').split(',').map(s => s.trim()).filter(Boolean));
        const saveStartup = () => {
            desktop.config.startup_apps = [...startupIds].join(',');
            writeConfig(desktop.config);
        };
        const mkStartupChk = (id, label) => addW('system', new CheckBox(0, 0, label, startupIds.has(id), on => {
            if (on) startupIds.add(id); else startupIds.delete(id);
            saveStartup();
        }));
        const stHomeChk  = mkStartupChk('home', 'Deskie Home');
        const stFilesChk = mkStartupChk('files', 'File Manager');
        const stRunChk   = mkStartupChk('run', 'Terminal');
        const sysTasksBtn = addW('system', new Button(0, 0, 124, 28, 'Task Manager', () => desktop.launch('taskmgr')));
        const sysTermBtn = addW('system', new Button(0, 0, 124, 28, 'Open Terminal', () => desktop.launch('run')));
        const sysFilesBtn = addW('system', new Button(0, 0, 114, 28, 'File Manager', () => desktop.launch('files')));

        // ---- 2. Personalization (Theme, Resolution, Font, Wallpaper) ----
        const themeBtns = Object.keys(palettes).map(name =>
            addW('personalization', new Button(0, 0, 86, 26, name, () => { desktop.theme(name); refreshSection(); }))
        );
        const wallThemeBtn = addW('personalization', new Button(0, 0, 96, 26, 'Wallpaper', () => { desktop.theme('Wallpaper'); refreshSection(); }));
        const resOptions = ['640x480', '800x600', '1024x768', '1280x720'];
        const resBtns = resOptions.map(res =>
            addW('personalization', new Button(0, 0, 74, 24, res, () => {
                desktop.config.resolution = res;
                writeConfig(desktop.config);
                messageBox(desktop, 'Display Resolution', `Resolution set to ${res}.\nRestart Deskie (Exit to shell / re-login) to apply.`);
            }))
        );
        const fontBoldChk = addW('personalization', new CheckBox(0, 0, 'Bold UI font (VGA 8x16)', desktop.config.font === 'bold', on => {
            desktop.config.font = on ? 'bold' : 'normal';
            writeConfig(desktop.config);
            desktop.invalidate();
        }));
        const transChk = addW('personalization', new CheckBox(0, 0, 'Translucent windows & dock', desktop.translucency, on => desktop.setTranslucency(on)));
        const blurChk = addW('personalization', new CheckBox(0, 0, 'Frosted glass blur', desktop.blur, on => desktop.setBlur(on)));
        const choices = wallpaperChoices();
        const wallList = addW('personalization', new ListView(0, 0, 200, 160, {
            columns: [{ title: 'Wallpaper', w: 170 }],
            rows: choices.map(c => ({ spec: c.spec, cells: [c.name] })),
            onSelect: (r) => { wallSpec.value = r.spec; win.invalidate(); },
            onActivate: (r) => desktop.setWallpaper(r.spec),
        }));
        const wallSpec = addW('personalization', new TextField(0, 0, 220, desktop.config.wallpaper || ''));
        const wallApply = addW('personalization', new Button(0, 0, 86, 26, 'Apply', () => {
            if (wallSpec.value.trim()) desktop.setWallpaper(wallSpec.value.trim());
            win.invalidate();
        }));
        const wallPrev = addW('personalization', new Canvas(0, 0, 180, 120, (g, w, h) => {
            g.use();
            gfx.wallpaperPreview(wallSpec.value.trim(), g.ox, g.oy, w, h);
            g.roundFrame(0, 0, w, h, C.border, 6);
        }));

        // ---- 3. Accounts ----
        let curUser = loadUser(), acct = curUser.account || 'root', acctList = accounts(), acctStatus = '';
        const acctBtn = addW('accounts', new Button(0, 0, 220, 28, '', () => {
            acct = acctList[(acctList.indexOf(acct) + 1) % acctList.length];
            curUser = loadUser(acct);
            acctDisplay.value = curUser.displayName || curUser.name || '';
            refreshSection();
        }));
        const acctDisplay = addW('accounts', new TextField(0, 0, 220, curUser.displayName || curUser.name || ''));
        const acctSaveName = addW('accounts', new Button(0, 0, 96, 26, 'Save name', () => {
            curUser = saveUser({ ...curUser, account: acct, displayName: acctDisplay.value.trim() || acct });
            desktop.user = curUser;
            desktop.invalidate();
            acctStatus = `Display name updated for ${acct}.`;
            refreshSection();
        }));
        const curPass = addW('accounts', new TextField(0, 0, 150, '', { secret: true }));
        const newPass = addW('accounts', new TextField(0, 0, 150, '', { secret: true }));
        const setPassBtn = addW('accounts', new Button(0, 0, 110, 26, 'Set password', () => {
            try {
                setPassword(acct, curPass.value, newPass.value);
                acctStatus = newPass.value ? `Password updated for ${acct}.` : `Password cleared for ${acct}.`;
                curPass.value = newPass.value = '';
            } catch (e) { acctStatus = `Password error: ${e.message}`; }
            refreshSection();
        }));
        const addName = addW('accounts', new TextField(0, 0, 150, ''));
        const addPass = addW('accounts', new TextField(0, 0, 150, '', { secret: true }));
        const addBtn = addW('accounts', new Button(0, 0, 110, 26, 'Add account', () => {
            try {
                createAccount(addName.value.trim(), addPass.value);
                acctStatus = `Account ${addName.value.trim()} created.`;
                addName.value = addPass.value = '';
                acctList = accounts();
            } catch (e) { acctStatus = `Create failed: ${e.message}`; }
            refreshSection();
        }));
        const sessShell = addW('accounts', new Button(0, 0, 130, 26, 'Boot to Shell', () => { saveSession('shell'); acctStatus = 'Next boot starts /bin/kbash.'; refreshSection(); }));
        const sessUser = addW('accounts', new Button(0, 0, 130, 26, 'Boot to Logon UI', () => { saveSession('user'); acctStatus = 'Next boot starts Logon UI.'; refreshSection(); }));
        const acctMsg = addW('accounts', new Label(0, 0, '', { color: C.disabled, maxW: 480 }));

        // ---- 4. Drivers & Critical ----
        const drvList = addW('drivers', new ListView(0, 0, 480, 240, {
            columns: [{ title: 'Driver', w: 84 }, { title: 'Type', w: 76 }, { title: 'State', w: 70 }, { title: 'PID', w: 46, align: 'r' }, { title: 'Description', w: 220 }],
        }));
        const drvInfo = addW('drivers', new Label(0, 0, '', { color: C.disabled, maxW: 480 }));
        const drvAct = (what, fn) => () => {
            const r = drvList.selectedRow;
            if (!r) return;
            try { fn(r.name); } catch (e) { messageBox(desktop, 'Drivers', `${what} ${r.name}: ${e.message}`); }
            refreshSection();
        };
        const drvStart = addW('drivers', new Button(0, 0, 88, 26, 'Start', drvAct('start', n => desktop.children.add(drv.start(n)))));
        const drvStop  = addW('drivers', new Button(0, 0, 88, 26, 'Stop',  drvAct('stop',  n => drv.stop(n))));
        const drvCrash = addW('drivers', new Button(0, 0, 88, 26, 'Crash', drvAct('crash', n => { drv.crash(n); messageBox(desktop, 'Drivers', `${n} crash triggered.`); })));

        // ---- 5. Wine & Compat ----
        let wcfg = loadWineCfg(), wineStatus = '';
        const winePrefix = addW('wine', new TextField(0, 0, 300, wcfg.prefix));
        const wineLog = addW('wine', new CheckBox(0, 0, 'Log Wine loader activity', wcfg.log));
        const wineSave = addW('wine', new Button(0, 0, 80, 24, 'Save', () => {
            const p = winePrefix.value.trim().replace(/\/+$/, '');
            if (!p.startsWith('/')) { wineStatus = 'Prefix must be an absolute path.'; refreshSection(); return; }
            wcfg.prefix = p || '/'; wcfg.log = wineLog.checked;
            try { saveWineCfg(wcfg); wineStatus = 'Saved /etc/wine.conf.'; } catch (e) { wineStatus = e.message; }
            refreshSection();
        }));
        const wineMk = addW('wine', new Button(0, 0, 110, 26, 'Create prefix', () => {
            try { createPrefix(winePrefix.value.trim().replace(/\/+$/, '')); wineStatus = 'Prefix ready.'; } catch (e) { wineStatus = e.message; }
            refreshSection();
        }));
        const wineList = addW('wine', new ListView(0, 0, 480, 130, {
            columns: [{ title: 'Program', w: 180 }, { title: 'Size', w: 70, align: 'r' }, { title: 'Folder', w: 220 }],
            onActivate: (row) => { desktop.spawnProgram('/bin/wine', [row.path]); },
        }));
        const wineRunWin = addW('wine', new Button(0, 0, 116, 26, 'Run in window', () => {
            const r = wineList.selectedRow;
            if (r) { const pid = desktop.spawnProgram('/bin/wine', [r.path]); wineStatus = pid ? `Started ${r.path} (pid ${pid})` : 'Start failed'; }
            else wineStatus = 'Select a program first.';
            refreshSection();
        }));
        const wineRunTerm = addW('wine', new Button(0, 0, 126, 26, 'Run in terminal', () => {
            const r = wineList.selectedRow;
            if (r) { desktop.launch('run', { command: '/bin/wine ' + quote(r.path) }); wineStatus = `Running ${r.path}`; }
            else wineStatus = 'Select a program first.';
            refreshSection();
        }));
        const wineApi = addW('wine', new TextArea(0, 0, 480, 80, { readonly: true, color: C.text, bg: 0x0e131a, text: '' }));
        const wineMsg = addW('wine', new Label(0, 0, '', { color: C.disabled, maxW: 480 }));

        // ---- 6. Inspector ----
        const inspTabs = addW('inspector', new Tabs(0, 0, 480, 340, INSP_TABS, () => refreshSection()));
        const inspList = addW('inspector', new ListView(0, 0, 460, 280, { columns: KV }));
        const inspLog  = addW('inspector', new TextArea(0, 0, 460, 280, { readonly: true }));
        const inspBtn  = addW('inspector', new Button(0, 0, 88, 24, 'Refresh', () => refreshSection()));

        // ---- 7. About ----
        const aboutText = addW('about', new TextArea(0, 0, 480, 280, { readonly: true, bg: 0x0e131a }));

        function updateVisibility() {
            const cur = SECTIONS[activeIdx].id;
            for (const [sec, list] of Object.entries(pageWidgets)) {
                for (const w of list) w.visible = sec === cur;
            }
            if (cur === 'inspector') {
                const t = INSP_TABS[inspTabs.index];
                inspList.visible = t !== 'Log';
                inspLog.visible = t === 'Log';
            }
            header.set(SECTIONS[activeIdx].title);
        }

        function refreshSection() {
            const cur = SECTIONS[activeIdx].id;
            if (cur === 'system') {
                const u = sys.uname(), z = kz.stats(), c = kernel.cpu(), g = gfx.gpuInfo();
                sysInfo.setRows([
                    ['OS', `${u.sysname} ${u.release} (${u.machine})`],
                    ['CPU', c.brand],
                    ['Display', `${g?.backendName || 'Software'} (driver PID ${desktop.driver || 0})`],
                    ['Memory', `${fmt.bytes(z.ram)} total, ${fmt.bytes(z.free)} free`],
                    ['zram', `${fmt.bytes(z.zOrig)} -> ${fmt.bytes(z.z_bytes)} (${fmt.ratio(z.zOrig, z.z_bytes)})`],
                    ['ramfs', `${z.fs_files} files (${fmt.bytes(z.fs_bytes)} in ${fmt.bytes(z.fs_zbytes)})`],
                    ['Watchdog (SOD)', (() => {
                        const sodName = u.machine.startsWith('x86_64') ? 'sod64' : 'sod';
                        return drv.status(sodName).running ? 'Active (background)' : 'Stopped';
                    })()],
                    ['Compat & ext4', compatActive() ? `Active (${listDrives().length} drive(s))` : 'Stopped'],
                ], false);
            } else if (cur === 'drivers') {
                drvList.setRows(drv.list().map(d => {
                    const st = drv.status(d.name);
                    const name = d.name === 'zramd' && sys.uname().machine.startsWith('x86_64') ? 'zramd (i686)' : d.name;
                    return { name: d.name, icon: 'chip', cells: [name, d.type || '-', st.running ? 'running' : 'stopped', st.pid || '-', d.description || ''] };
                }));
                const r = drvList.selectedRow;
                drvInfo.set(r ? `${r.name}: ${drv.find(r.name).exec}` : 'Select a driver to start, stop or test.');
            } else if (cur === 'accounts') {
                acctBtn.label = `Account: ${acct}`;
                acctMsg.set(acctStatus || 'Passwords are hashed by the kernel; root has no password.');
            } else if (cur === 'wine') {
                let progs = [];
                try { progs = listPrograms(winePrefix.value.trim().replace(/\/+$/, '')); } catch {}
                wineList.setRows(progs.map(p => ({ cells: [p.name, fmt.bytes(p.size), p.dir], path: p.path, icon: 'file' })));
                const compatOn = compatActive();
                let drivesCount = 0;
                if (compatOn) { try { drivesCount = listDrives().length; } catch {} }
                wineApi.setText(`${apiSummary()}\n\ncompat driver: ${compatOn ? 'running' : 'stopped'} | ext4 drives detected: ${drivesCount}`);
                wineMsg.set(wineStatus || 'Double-click a PE32 program to run it.');
            } else if (cur === 'inspector') {
                const t = INSP_TABS[inspTabs.index];
                if (t === 'Log') {
                    inspLog.setText(kernel.dmesg().trimEnd());
                    inspLog.cy = inspLog.lines.length - 1;
                    inspLog.ensure();
                } else {
                    inspList.columns = KV;
                    inspList.setRows(inspRows(t), false);
                }
            } else if (cur === 'about') {
                const u = sys.uname(), z = kz.stats(), c = kernel.cpu(), m = sys.memoryUsage();
                aboutText.setText([
                    `${u.sysname} ${u.release} (${u.machine})`,
                    `Kernel version: ${u.version}`,
                    ``,
                    `Processor: ${c.brand}`,
                    `Physical RAM: ${fmt.bytes(z.ram)} (${fmt.bytes(z.free)} free)`,
                    `zram pool: ${fmt.bytes(z.zOrig)} compressed into ${fmt.bytes(z.z_bytes)} (${fmt.ratio(z.zOrig, z.z_bytes)})`,
                    `ramfs: ${z.fs_files} files, ${fmt.bytes(z.fs_bytes)} stored in ${fmt.bytes(z.fs_zbytes)}`,
                    `Desktop runtime: QuickJS (${fmt.bytes(m.malloc)} heap)`,
                    `Watchdog: /bin/sod (kernel-resident RSOD listener)`,
                ].join('\n'));
            }
            win.invalidate();
        }

        function selectSection(i) {
            activeIdx = i;
            sidebar.selected = i;
            updateVisibility();
            refreshSection();
            win.resized();
        }

        win.layout = (cw, ch) => {
            sidebar.move(10, 10, navW, ch - 20);
            const px = navW + 22, pw = cw - px - 12;
            header.move(px, 14);

            // System
            sysInfo.move(px, 44, pw, ch - 160);
            startupLbl.move(px, ch - 108);
            stHomeChk.move(px, ch - 84);
            stFilesChk.move(px + 130, ch - 84);
            stRunChk.move(px + 260, ch - 84);
            sysTasksBtn.move(px, ch - 42, 124, 28);
            sysTermBtn.move(px + 132, ch - 42, 124, 28);
            sysFilesBtn.move(px + 264, ch - 42, 114, 28);

            // Personalization
            themeBtns.forEach((b, i) => b.move(px + i * 92, 42, 86, 26));
            wallThemeBtn.move(px + themeBtns.length * 92, 42, 96, 26);
            resBtns.forEach((b, i) => b.move(px + i * 80, 74, 74, 24));
            fontBoldChk.move(px, 104);
            transChk.move(px + 210, 104);
            blurChk.move(px, 126);
            const listW = Math.min(200, Math.floor(pw * 0.44));
            wallList.move(px, 150, listW, ch - 196);
            wallPrev.move(px + listW + 14, 150, pw - listW - 14, Math.min(140, Math.round((pw - listW - 14) * 3 / 4)));
            wallSpec.move(px, ch - 36, pw - 96, 26);
            wallApply.move(px + pw - 86, ch - 36, 86, 26);

            // Accounts
            acctBtn.move(px, 44, 220, 28);
            acctDisplay.move(px, 82, pw - 106, 24);
            acctSaveName.move(px + pw - 96, 81, 96, 26);
            curPass.move(px, 130, 150, 24);
            newPass.move(px + 158, 130, 150, 24);
            setPassBtn.move(px + 316, 129, 110, 26);
            addName.move(px, 180, 150, 24);
            addPass.move(px + 158, 180, 150, 24);
            addBtn.move(px + 316, 179, 110, 26);
            sessShell.move(px, 226, 136, 28);
            sessUser.move(px + 146, 226, 140, 28);
            acctMsg.move(px, ch - 42);

            // Drivers
            drvList.move(px, 44, pw, ch - 118);
            drvInfo.move(px, ch - 66);
            drvStart.move(px, ch - 38);
            drvStop.move(px + 96, ch - 38);
            drvCrash.move(px + 192, ch - 38);

            // Wine & Compat
            winePrefix.move(px, 44, pw - 90, 24);
            wineSave.move(px + pw - 80, 43, 80, 26);
            wineLog.move(px, 76);
            wineMk.move(px + pw - 110, 74, 110, 24);
            wineList.move(px, 106, pw, 120);
            wineRunWin.move(px, 234);
            wineRunTerm.move(px + 126, 234);
            wineApi.move(px, 268, pw, ch - 306);
            wineMsg.move(px, ch - 30);

            // Inspector
            inspTabs.move(px, 42, pw, ch - 84);
            const tp = inspTabs.panel;
            inspList.move(tp.x + 6, tp.y + 6, tp.w - 12, tp.h - 12);
            inspLog.move(tp.x + 6, tp.y + 6, tp.w - 12, tp.h - 12);
            inspBtn.move(px + pw - 88, ch - 36);

            // About
            aboutText.move(px, 44, pw, ch - 56);
        };

        win.every(1000, () => {
            const cur = SECTIONS[activeIdx].id;
            if (cur === 'system' || cur === 'drivers' || (cur === 'inspector' && INSP_TABS[inspTabs.index] === 'IRQs'))
                refreshSection();
        });
        win.onOpen = () => selectSection(activeIdx);
        win.selectSection = (id) => {
            const idx = SECTIONS.findIndex(s => s.id === id);
            if (idx >= 0) selectSection(idx);
        };
        return win;
    },
};
