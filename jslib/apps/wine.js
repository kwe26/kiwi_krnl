// Settings > Wine: configure the Windows prefix and run PE32 programs.
import { Window, Button, TextField, CheckBox, ListView, TextArea, C } from 'gui';
import fmt from 'fmt';
import { loadConfig, saveConfig, createPrefix, listPrograms, apiSummary } from 'wine';

function quote(s) {
    return /^[\w@%+=:,./-]+$/.test(s) ? s : "'" + s.replace(/'/g, "'\\''") + "'";
}

export default {
    id: 'wine', title: 'Wine setup', icon: 'computer', single: true, desktopIcon: true,
    create(desktop) {
        const win = new Window({ title: this.title, x: 170, y: 24, w: 640, h: 520, icon: 'computer', resizable: false });
        let cfg = loadConfig();
        let status = '';

        const log = win.add(new CheckBox(120, 48, 'Log loader activity', cfg.log));
        const prefix = win.add(new TextField(120, 14, 380, cfg.prefix));
        const save = win.add(new Button(510, 12, 100, 28, 'Save', () => {
            const p = prefix.value.trim().replace(/\/+$/, '');
            if (!p.startsWith('/')) { status = 'The prefix must be an absolute path.'; refresh(); return; }
            cfg.prefix = p || '/';
            cfg.log = log.checked;
            try { saveConfig(cfg); status = 'Saved /etc/wine.conf.'; }
            catch (e) { status = 'Cannot write /etc/wine.conf: ' + e.message; }
            scan();
        }));
        const make = win.add(new Button(120, 76, 120, 28, 'Create prefix', () => {
            try {
                createPrefix(prefix.value.trim().replace(/\/+$/, ''));
                status = 'Prefix ready.';
                scan();
            } catch (e) { status = 'Create prefix failed: ' + e.message; refresh(); }
        }));
        const rescan = win.add(new Button(250, 76, 90, 28, 'Refresh', () => { status = 'Rescanned the prefix.'; scan(); }));
        const term = win.add(new Button(350, 76, 120, 28, 'Open terminal', () => {
            desktop.launch('run', { command: 'cd ' + quote(prefix.value.trim()) });
        }));

        const list = win.add(new ListView(20, 128, 584, 156, {
            columns: [
                { title: 'Program', w: 220 },
                { title: 'Size', w: 80, align: 'r' },
                { title: 'Folder', w: 280 },
            ],
            onActivate: (row) => runWindow(row.path),
        }));

        const runWin = win.add(new Button(20, 292, 130, 28, 'Run in window', () => {
            const row = list.selectedRow;
            if (row) runWindow(row.path);
            else { status = 'Select a program first.'; refresh(); }
        }));
        const runTerm = win.add(new Button(160, 292, 130, 28, 'Run in terminal', () => {
            const row = list.selectedRow;
            if (row) runTerminal(row.path);
            else { status = 'Select a program first.'; refresh(); }
        }));

        const api = win.add(new TextArea(20, 360, 584, 84, {
            readonly: true, color: C.silver, bg: C.black, text: 'Checking the Win32 shim...',
        }));
        win.onOpen = () => { api.setText(apiSummary()); scan(); };

        function runWindow(p) {
            const pid = desktop.spawnProgram('/bin/wine', [p]);
            status = pid ? 'Started ' + p + ' (pid ' + pid + ')' : 'Could not start ' + p;
            refresh();
        }
        function runTerminal(p) {
            desktop.launch('run', { command: '/bin/wine ' + quote(p) });
            status = 'Running ' + p + ' in the terminal';
            refresh();
        }
        function scan() {
            let programs = [];
            try { programs = listPrograms(prefix.value.trim().replace(/\/+$/, '')); }
            catch (e) { status = 'Scan failed: ' + e.message; }
            list.setRows(programs.map(p => ({
                cells: [p.name, fmt.bytes(p.size), p.dir], path: p.path, icon: 'file',
            })));
            if (!programs.length && !status)
                status = 'No .exe files yet - copy a PE32 program into the prefix.';
            refresh();
        }
        function refresh() { win.invalidate(); }

        win.paintClient = (g, cw, ch) => {
            g.text(20, 18, 'Prefix', C.text);
            g.text(20, 82, 'Actions', C.disabled);
            g.text(20, 110, 'Programs in the prefix', C.disabled, -1, 1);
            g.text(20, 326, status || 'Double-click a program to run it.', C.disabled);
            g.text(20, 344, 'Win32 API support', C.disabled, -1, 1);
            g.text(20, 452, 'Milestone 1: PE32/i386, base relocations, kernel32/user32 shims.', C.disabled);
            g.text(20, 468, 'GUI programs open a window; console programs run in the terminal.', C.disabled);
        };
        refresh();
        return win;
    },
};
