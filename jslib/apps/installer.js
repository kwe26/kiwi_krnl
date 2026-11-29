// Install Kiwi OS: dedicated live-media installer to format and install onto ext4.
// Only shown when booted from live ISO / ramfs (hidden on installed systems).
import * as sys from 'sys';
import fmt from 'fmt';
import { compatActive, listDrives, FileBlockDev, mkfs } from 'ext4';
import { Window, ListView, Button, TextArea, Label, C, messageBox } from 'gui';

const SKIP = new Set(['/dev', '/tmp', '/run', '/mnt']);

function copyTree(vol, srcDir, log) {
    let entries;
    try { entries = sys.readdir(srcDir); } catch { return 0; }
    let count = 0;
    for (const e of entries) {
        const full = srcDir === '/' ? `/${e.name}` : `${srcDir}/${e.name}`;
        if (SKIP.has(full)) continue;
        if (e.type === 'dir') {
            vol.mkdir(full);
            count += copyTree(vol, full, log);
        } else if (e.type === 'file') {
            try {
                vol.writeFile(full, sys.readFile(full, true));
                count++;
            } catch (err) {
                log(`skip ${full}: ${err.message}`);
            }
        }
    }
    return count;
}

export default {
    id: 'installer', title: 'Install Kiwi OS', icon: 'drive', single: true,
    create(desktop) {
        const win = new Window({ title: 'Install Kiwi OS', icon: 'drive', x: 130, y: 54, w: 540, h: 400, minW: 440, minH: 320 });
        const intro = win.add(new Label(12, 10, 'Select a target drive to format as ext4 and install Kiwi OS:', { maxW: 510 }));
        const list = win.add(new ListView(12, 34, 516, 130, {
            columns: [{ title: 'Target Drive', w: 210 }, { title: 'Type', w: 90 }, { title: 'Size', w: 100, align: 'r' }, { title: 'FS', w: 80 }],
        }));
        const logArea = win.add(new TextArea(12, 174, 516, 140, { readonly: true, bg: 0x0e131a, text: 'Ready to install.\n' }));
        const rescanBtn = win.add(new Button(12, 324, 96, 28, 'Rescan', () => scan()));
        const installBtn = win.add(new Button(0, 324, 150, 28, 'Install Kiwi OS', () => runInstall()));

        let drives = [];
        function scan() {
            if (!compatActive()) {
                drives = [];
                list.setRows([], false);
                logArea.append('compat driver is stopped. Start compat in Settings > Drivers.\n');
                return;
            }
            drives = listDrives();
            if (!drives.some(d => d.path === '/mnt/kiwi-disk.ext4')) {
                drives.push(new FileBlockDev('/mnt/kiwi-disk.ext4', 'kiwi-disk.ext4 (new 2MB image)'));
            }
            list.setRows(drives.map(d => ({
                icon: 'drive',
                drive: d,
                cells: [d.model ? `${d.name} (${d.model})` : d.name, d.kind, fmt.bytes(d.size || 2 * 1024 * 1024), 'ext4'],
            })), false);
            if (list.rows.length) list.select(0);
        }

        function runInstall() {
            const row = list.selectedRow;
            if (!row) return;
            const dev = row.drive;
            messageBox(desktop, 'Confirm Installation', `Format ${dev.name} as ext4 and install Kiwi OS?`, ['Install', 'Cancel'], (c) => {
                if (c !== 'Install') return;
                try {
                    logArea.append(`Formatting ${dev.name} as ext4...\n`);
                    const vol = mkfs(dev, 'KiwiOS');
                    logArea.append('Copying system files...\n');
                    const n = copyTree(vol, '/', (m) => logArea.append(m + '\n'));
                    vol.mkdir('/boot'); vol.mkdir('/boot/grub');
                    vol.mkdir('/tmp'); vol.mkdir('/dev'); vol.mkdir('/run'); vol.mkdir('/mnt');
                    vol.writeFile('/boot/grub/grub.cfg', [
                        'set timeout=2',
                        'set default=0',
                        'menuentry "Kiwi OS (ext4)" {',
                        '    insmod ext2',
                        '    multiboot /boot/kiwi.elf root=ext4',
                        '    module /boot/initrd.img',
                        '    boot',
                        '}',
                        '',
                    ].join('\n'));
                    vol.writeFile('/etc/fstab', 'LABEL=KiwiOS  /  ext4  rw  0  1\n');
                    vol.writeFile('/etc/installed', 'installed=1\n');
                    logArea.append(`Done! Installed ${n} files. Ready to boot from ${dev.name}.\n`);
                } catch (e) {
                    logArea.append(`Error: ${e.message}\n`);
                }
            });
        }

        win.layout = (cw, ch) => {
            intro.move(12, 10);
            list.move(12, 34, cw - 24, 130);
            logArea.move(12, 172, cw - 24, ch - 216);
            rescanBtn.move(12, ch - 36);
            installBtn.move(cw - 162, ch - 36, 150, 28);
        };
        win.onOpen = scan;
        return win;
    },
};
