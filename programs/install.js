#!/bin/kjs
// install - install Kiwi OS onto an ext4 drive or disk image (via compat).
//
//   install                   list detected drives
//   install <drive|path.img>  format as ext4, copy system & write GRUB boot config
import * as sys from 'sys';
import path from 'path';
import { compatActive, listDrives, FileBlockDev, mkfs } from 'ext4';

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
                const buf = sys.readFile(full, true);
                vol.writeFile(full, buf);
                count++;
            } catch (err) {
                log(`skip ${full}: ${err.message}`);
            }
        }
    }
    return count;
}

export function installKiwi(dev, log = () => {}) {
    log(`Formatting ${dev.name} as ext4 (KiwiOS)...`);
    const vol = mkfs(dev, 'KiwiOS');
    log(`Copying live system files...`);
    const files = copyTree(vol, '/', log);
    log(`Writing boot configuration (/boot/grub/grub.cfg, /etc/fstab)...`);
    vol.mkdir('/boot');
    vol.mkdir('/boot/grub');
    vol.mkdir('/tmp');
    vol.mkdir('/dev');
    vol.mkdir('/run');
    vol.mkdir('/mnt');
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
    log(`Installed ${files} files to ${dev.name} (ext4).`);
    return files;
}

if (import.meta.main) {
    if (!compatActive()) {
        sys.write(2, 'install: compat driver is not running (run: drv start compat)\n');
        sys.exit(1);
    }
    const target = sys.argv[1];
    const drives = listDrives();
    if (!target) {
        sys.write(1, 'Detected drives (via compat):\n');
        for (const d of drives) sys.write(1, `  ${d.name}  (${d.kind}, ${d.size} bytes)\n`);
        sys.write(1, 'Usage: install <drive_name | /mnt/disk.ext4>\n');
        sys.exit(0);
    }
    let dev = drives.find(d => d.name === target || d.path === target);
    if (!dev && target.startsWith('/')) {
        dev = new FileBlockDev(target, path.basename(target));
    }
    if (!dev) {
        sys.write(2, `install: drive '${target}' not found\n`);
        sys.exit(1);
    }
    installKiwi(dev, (m) => sys.write(1, m + '\n'));
}
