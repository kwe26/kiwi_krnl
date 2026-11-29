// File Manager: modern explorer for Kiwi ramfs and compat-mounted ext4 drives.
import * as sys from 'sys';
import path from 'path';
import fmt from 'fmt';
import { compatActive, listDrives, openVolume } from 'ext4';
import { ensurePrefix } from 'wine';
import { Window, ListView, Button, TextField, Label, messageBox } from 'gui';

const TEXT = /\.(txt|js|sh|md|c|h|conf|json|log)$|^(motd|kbashrc|\.kbash_history)$/;
const IMAGE = /\.bmp$/i;
const EXE = /\.exe$/i;

export default {
    id: 'files', title: 'File Manager', icon: 'folder',
    create(desktop, args = {}) {
        const appTitle = this.title;
        let cwd = args.dir || '/';
        let activeVol = null; // null = ramfs, or { dev, vol, dir } for ext4 drive
        let allEntries = [];

        const win = new Window({ title: appTitle, x: 110, y: 46, w: 660, h: 430, icon: 'folder', minW: 500, minH: 300 });
        const upBtn = win.add(new Button(8, 8, 44, 24, 'Up', () => goUp()));
        const homeBtn = win.add(new Button(56, 8, 56, 24, 'Home', () => go(desktop.user?.home || '/')));
        const refBtn = win.add(new Button(116, 8, 64, 24, 'Refresh', () => refresh()));
        const loc = win.add(new TextField(186, 8, 280, cwd, { onEnter: (t) => navigateLocation(t) }));
        const filter = win.add(new TextField(472, 8, 160, '', { onChange: () => applyFilter() }));

        const places = win.add(new ListView(8, 38, 136, 320, {
            columns: [{ title: 'Places', w: 130 }],
            onActivate: (row) => openPlace(row),
            onSelect: (row) => openPlace(row),
        }));

        const list = win.add(new ListView(150, 38, 490, 320, {
            columns: [{ title: 'Name', w: 210 }, { title: 'Size', w: 80, align: 'r' }, { title: 'In RAM', w: 80, align: 'r' }, { title: 'Ratio', w: 60, align: 'r' }],
            onActivate: (row) => openRow(row),
            onSelect: (row) => status.set(row.full || row.name || ''),
        }));

        const status = win.add(new Label(8, 0, '', { maxW: 400 }));
        const mkdirBtn = win.add(new Button(0, 0, 82, 24, 'New dir', () => makeDir()));
        const delBtn = win.add(new Button(0, 0, 72, 24, 'Delete', () => deleteSel()));
        const openBtn = win.add(new Button(0, 0, 72, 24, 'Open', () => list.selectedRow && openRow(list.selectedRow)));

        function buildPlaces() {
            const rows = [
                { icon: 'user',   cells: ['Home'],        kind: 'ramfs', dir: desktop.user?.home || '/' },
                { icon: 'folder', cells: ['Root (/)'],    kind: 'ramfs', dir: '/' },
                { icon: 'run',    cells: ['Programs'],    kind: 'ramfs', dir: '/bin' },
                { icon: 'chip',   cells: ['Drivers'],     kind: 'ramfs', dir: '/etc/drivers' },
                { icon: 'notepad',cells: ['Logs (/tmp)'], kind: 'ramfs', dir: '/tmp' },
                { icon: 'drive',  cells: ['Drives (ext4)'], kind: 'drives' },
            ];
            places.setRows(rows, true);
        }

        function openPlace(row) {
            if (!row) return;
            if (row.kind === 'ramfs') go(row.dir);
            else if (row.kind === 'drives') showDrives();
        }

        function showDrives() {
            activeVol = { mode: 'list' };
            loc.value = 'compat://drives';
            win.setTitle(`${appTitle} - Drives (compat ext4)`);
            if (!compatActive()) {
                allEntries = [];
                list.setRows([], false);
                status.set('compat driver is stopped — start compat in Settings > Drivers to read ext4 drives.');
                return;
            }
            let drives = [];
            try { drives = listDrives(); } catch (e) { status.set(e.message); return; }
            allEntries = drives.map(d => ({
                icon: 'drive',
                name: d.name,
                cells: [`${d.name} (${d.model || d.kind})`, fmt.bytes(d.size), d.kind, 'ext4'],
                drive: d,
                full: `compat://${d.name}/`,
            }));
            applyFilter();
            status.set(`${drives.length} drive(s) detected via compat`);
        }

        function goExt4(dev, vol, dir) {
            try {
                const entries = vol.readdir(dir);
                activeVol = { mode: 'vol', dev, vol, dir };
                loc.value = `compat://${dev.name}${dir}`;
                win.setTitle(`${appTitle} - ${dev.name}:${dir}`);
                entries.sort((a, b) => (a.type === b.type ? (a.name < b.name ? -1 : 1) : a.type === 'dir' ? -1 : 1));
                allEntries = entries.map(e => ({
                    icon: e.type === 'dir' ? 'folder' : TEXT.test(e.name) ? 'notepad' : 'file',
                    name: e.name,
                    cells: [e.name, e.type === 'dir' ? '' : fmt.bytes(e.size), 'ext4', ''],
                    entry: e,
                    full: path.join(dir, e.name),
                }));
                applyFilter();
                status.set(`${entries.length} items on ext4 volume '${vol.label}'`);
            } catch (e) {
                messageBox(desktop, appTitle, e.message);
            }
        }

        function go(dir) {
            activeVol = null;
            dir = path.resolve(cwd, dir);
            let entries;
            try { entries = sys.readdir(dir); } catch (e) { messageBox(desktop, appTitle, e.message); return; }
            cwd = dir;
            loc.value = dir;
            entries.sort((a, b) => (a.type === b.type ? (a.name < b.name ? -1 : 1) : a.type === 'dir' ? -1 : 1));
            let total = 0, held = 0;
            allEntries = entries.map(e => {
                if (e.type === 'file') { total += e.size; held += e.csize; }
                return {
                    icon: e.type === 'dir' ? 'folder' : dir === '/bin' ? 'run' : TEXT.test(e.name) ? 'notepad' : 'file',
                    name: e.name,
                    cells: [e.name, e.type === 'dir' ? '' : fmt.bytes(e.size), e.type === 'dir' ? '' : fmt.bytes(e.csize),
                        e.type === 'dir' || !e.size ? '' : fmt.ratio(e.size, e.csize)],
                    entry: e,
                    full: path.join(dir, e.name),
                };
            });
            applyFilter();
            status.set(`${entries.length} items, ${fmt.bytes(total)} stored in ${fmt.bytes(held)} of RAM`);
            win.setTitle(`${appTitle} - ${dir}`);
        }

        function applyFilter() {
            const q = filter.value.trim().toLowerCase();
            const rows = q ? allEntries.filter(r => r.name.toLowerCase().includes(q)) : allEntries;
            list.setRows(rows, false);
            if (list.rows.length) list.select(0);
        }

        function navigateLocation(t) {
            if (t.startsWith('compat://')) showDrives();
            else go(t);
        }

        function goUp() {
            if (activeVol?.mode === 'vol') {
                if (activeVol.dir === '/') showDrives();
                else goExt4(activeVol.dev, activeVol.vol, path.dirname(activeVol.dir));
            } else if (activeVol?.mode === 'list') {
                go('/');
            } else {
                go(path.dirname(cwd));
            }
        }

        function refresh() {
            if (activeVol?.mode === 'list') showDrives();
            else if (activeVol?.mode === 'vol') goExt4(activeVol.dev, activeVol.vol, activeVol.dir);
            else go(cwd);
        }

        function openRow(row) {
            if (row.drive) {
                try {
                    const vol = openVolume(row.drive);
                    goExt4(row.drive, vol, '/');
                } catch (e) { messageBox(desktop, appTitle, e.message); }
                return;
            }
            if (activeVol?.mode === 'vol') {
                const e = row.entry;
                if (e.type === 'dir') return goExt4(activeVol.dev, activeVol.vol, row.full);
                try {
                    const text = activeVol.vol.readFile(row.full, 65536);
                    const tmp = `/tmp/ext4-${e.name}`;
                    sys.writeFile(tmp, text);
                    desktop.launch('notepad', { file: tmp });
                } catch (err) { messageBox(desktop, appTitle, err.message); }
                return;
            }
            const e = row.entry;
            if (e.type === 'dir') return go(row.full);
            if (e.type !== 'file') return messageBox(desktop, appTitle, `${row.full} is a device.`);
            if (cwd === '/bin') return desktop.launch('run', { command: e.name });
            if (EXE.test(e.name)) {
                try { ensurePrefix(); } catch {}
                const pid = desktop.spawnProgram('/bin/wine', [row.full]);
                status.set(pid ? `Running ${e.name} in Wine (pid ${pid})` : `Failed to start ${e.name}`);
                return;
            }
            if (IMAGE.test(e.name)) return desktop.launch('photos', { file: row.full });
            try { desktop.launch('notepad', { file: row.full }); }
            catch (err) { messageBox(desktop, appTitle, 'Could not open ' + row.full + ': ' + err.message); }
        }

        function makeDir() {
            const name = filter.value.trim() || 'new-folder';
            if (activeVol?.mode === 'vol') {
                try { activeVol.vol.mkdir(path.join(activeVol.dir, name)); filter.value = ''; refresh(); }
                catch (e) { messageBox(desktop, appTitle, e.message); }
                return;
            }
            if (activeVol) return;
            try { sys.mkdir(path.join(cwd, name)); filter.value = ''; refresh(); }
            catch (e) { messageBox(desktop, appTitle, e.message); }
        }

        function deleteSel() {
            const row = list.selectedRow;
            if (!row) return;
            if (activeVol?.mode === 'vol') {
                try {
                    if (row.entry.type === 'dir') activeVol.vol.rmdir(row.full);
                    else activeVol.vol.unlink(row.full);
                    refresh();
                } catch (e) { messageBox(desktop, appTitle, e.message); }
                return;
            }
            if (activeVol) return;
            try {
                if (row.entry.type === 'dir') sys.rmdir(row.full);
                else sys.unlink(row.full);
                refresh();
            } catch (e) { messageBox(desktop, appTitle, e.message); }
        }

        win.layout = (cw, ch) => {
            const locW = Math.max(120, cw - 186 - 148);
            loc.move(186, 8, locW, 24);
            filter.move(186 + locW + 6, 8, cw - (186 + locW + 14), 24);
            places.move(8, 38, 136, ch - 76);
            list.move(150, 38, cw - 158, ch - 76);
            status.move(8, ch - 26);
            status.maxW = Math.max(120, cw - 256);
            mkdirBtn.move(cw - 242, ch - 30);
            delBtn.move(cw - 156, ch - 30);
            openBtn.move(cw - 80, ch - 30);
        };
        win.onOpen = () => { buildPlaces(); go(cwd); };
        return win;
    },
};
