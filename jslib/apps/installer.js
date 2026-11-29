// Guided live-media installer. It deliberately exposes only whole detected
// disks/images: Kiwi does not yet implement partition-table editing.
import * as sys from 'sys';
import fmt from 'fmt';
import { compatActive, listDrives, mkfs } from 'ext4';
import { Window, ListView, Button, TextArea, Label, Progress, messageBox } from 'gui';

const SKIP = new Set(['/dev', '/tmp', '/run', '/mnt']);

function collectTree(srcDir, entries, log) {
    let children;
    try { children = sys.readdir(srcDir); }
    catch (e) { log(`skip ${srcDir}: ${e.message}`); return; }
    for (const e of children) {
        const full = srcDir === '/' ? `/${e.name}` : `${srcDir}/${e.name}`;
        if (SKIP.has(full)) continue;
        if (e.type === 'dir') {
            entries.push({ type: 'dir', full });
            collectTree(full, entries, log);
        } else if (e.type === 'file') entries.push({ type: 'file', full });
    }
}

function copyTree(vol, log, progress) {
    const entries = [];
    collectTree('/', entries, log);
    const total = Math.max(1, entries.length);
    let done = 0, files = 0;
    for (const entry of entries) {
        try {
            if (entry.type === 'dir') vol.mkdir(entry.full);
            else { vol.writeFile(entry.full, sys.readFile(entry.full, true)); files++; }
        } catch (e) {
            log(`skip ${entry.full}: ${e.message}`);
        }
        progress(++done, total, entry.full);
    }
    return files;
}

function installToWholeDisk(dev, mode, log, progress) {
    const action = mode === 'erase' ? 'Erasing filesystem metadata and formatting' : 'Initializing';
    progress(0.02, action + ' target...');
    log(`${action} ${dev.name} as ext4 (KiwiOS)...`);
    const vol = mkfs(dev, 'KiwiOS');
    progress(0.08, 'Preparing live system files...');
    log('Copying live system files...');
    const files = copyTree(vol, log, (done, total, current) =>
        progress(0.08 + 0.84 * done / total, `Copying ${done}/${total}: ${current}`));

    progress(0.94, 'Writing Kiwi configuration...');
    for (const dir of ['/boot', '/boot/grub', '/tmp', '/dev', '/run', '/mnt']) vol.mkdir(dir);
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
    progress(1, 'Installation complete.');
    log(`Installed ${files} files to ${dev.name}.`);
    return files;
}

export default {
    id: 'installer', title: 'Install Kiwi OS', icon: 'drive', single: true,
    create(desktop) {
        const win = new Window({ title: 'Install Kiwi OS', icon: 'drive', x: 110, y: 44, w: 580, h: 430, minW: 500, minH: 360 });
        const stepLabel = win.add(new Label(14, 10, '', { maxW: 540 }));
        const detailLabel = win.add(new Label(14, 32, '', { maxW: 540 }));
        const modeInit = win.add(new Button(14, 78, 180, 30, 'Initialize Disk', () => chooseMode('initialize')));
        const modeErase = win.add(new Button(204, 78, 180, 30, 'Erase Disk', () => chooseMode('erase')));
        const diskList = win.add(new ListView(14, 78, 552, 150, {
            columns: [
                { title: 'Whole Disk / Image', w: 225 },
                { title: 'Type', w: 90 },
                { title: 'Size', w: 115, align: 'r' },
                { title: 'Model', w: 115 },
            ],
        }));
        const reviewLabel = win.add(new Label(14, 82, '', { maxW: 540 }));
        const progressBar = win.add(new Progress(14, 78, 552, 16));
        const progressLabel = win.add(new Label(14, 100, '', { maxW: 540 }));
        const logArea = win.add(new TextArea(14, 122, 552, 206, { readonly: true, bg: 0x0e131a, text: '' }));
        const rescanBtn = win.add(new Button(14, 382, 84, 28, 'Rescan', () => scan()));
        const backBtn = win.add(new Button(328, 382, 74, 28, 'Back', () => back()));
        const nextBtn = win.add(new Button(414, 382, 152, 28, 'Next', () => next()));

        let step = 1;
        let mode = '';
        let drives = [];
        let target = null;

        const setVisible = (widget, show) => { widget.visible = show; };
        let lastPaintAt = 0;
        function updateProgress(value, status, force = false) {
            progressBar.set(Math.max(0, Math.min(1, value)));
            progressLabel.set(status);
            const now = sys.uptime();
            if (force || now - lastPaintAt >= 20) {
                lastPaintAt = now;
                try { desktop.invalidate(); desktop.paint(); }
                catch (e) { sys.write(2, `installer: redraw: ${e.message}\n`); }
            }
        }
        function titleForMode() { return mode === 'erase' ? 'Erase Disk' : 'Initialize Disk'; }

        function scan() {
            if (!compatActive()) {
                drives = [];
                diskList.setRows([], false);
                detailLabel.set('The compat driver is not running. Start it in Settings > Drivers, then rescan.');
                return;
            }
            drives = listDrives();
            diskList.setRows(drives.map(d => ({
                icon: 'drive',
                drive: d,
                cells: [
                    d.model ? `${d.name} (${d.model})` : d.name,
                    d.kind === 'ata' ? 'physical disk' : 'disk image',
                    fmt.bytes(d.size || 0),
                    d.model || '—',
                ],
            })), false);
            if (diskList.rows.length) diskList.select(0);
            detailLabel.set(drives.length
                ? 'Select the entire target disk or disk image. Existing partitions are not edited.'
                : 'No installable disks or .img/.ext files were detected.');
        }

        function chooseMode(choice) {
            mode = choice;
            step = 2;
            scan();
            render();
        }

        function selectedTarget() {
            const row = diskList.selectedRow;
            return row ? row.drive : null;
        }

        function next() {
            if (step === 1) return;
            if (step === 2) {
                target = selectedTarget();
                if (!target) {
                    messageBox(desktop, 'Select a disk', 'Choose a detected whole disk or image before continuing.');
                    return;
                }
                step = 3;
                render();
                return;
            }
            if (step === 3) confirmInstall();
        }

        function back() {
            if (step === 2) step = 1;
            else if (step === 3) step = 2;
            else return;
            render();
        }

        function confirmInstall() {
            const action = mode === 'erase' ? 'Erase & Install' : 'Initialize & Install';
            const warning = mode === 'erase'
                ? 'All existing filesystem data on this entire target will become inaccessible.'
                : 'The entire target will be formatted as a fresh KiwiOS ext4 filesystem.';
            messageBox(desktop, 'Confirm target', `${warning}\n\nTarget: ${target.name}\nSize: ${fmt.bytes(target.size || 0)}\n\nContinue?`, ['Continue', 'Cancel'], answer => {
                if (answer !== 'Continue') return;
                messageBox(desktop, 'Final confirmation', `${action} will write to ${target.name}. This cannot be undone.\n\nProceed?`, [action, 'Cancel'], finalAnswer => {
                    if (finalAnswer === action) runInstall();
                });
            });
        }

        function runInstall() {
            step = 4;
            render();
            logArea.setText('');
            updateProgress(0, 'Starting installation...', true);
            logArea.append(`${titleForMode()}: ${target.name} (${fmt.bytes(target.size || 0)})\n`);
            try {
                const files = installToWholeDisk(target, mode,
                    line => logArea.append(line + '\n'),
                    (value, status) => updateProgress(value, status));
                updateProgress(1, 'Installation complete.', true);
                logArea.append(`\nInstallation complete: ${files} files copied. Shut down, remove the live media, and boot the selected disk.\n`);
                stepLabel.set('Step 4 of 4 — Installation complete');
                detailLabel.set('Kiwi OS has been written to the selected whole target.');
            } catch (e) {
                const detail = e && e.message ? e.message : String(e);
                sys.write(2, `installer: install failed: ${detail}\n`);
                updateProgress(progressBar.value, 'Installation failed — see log.', true);
                logArea.append(`\nInstallation failed: ${detail}\n`);
                stepLabel.set('Step 4 of 4 — Installation failed');
                detailLabel.set('Review the log, correct the problem, then go back and try again.');
            }
        }

        function render() {
            const choosingMode = step === 1;
            const choosingDisk = step === 2;
            const reviewing = step === 3;
            const installing = step === 4;
            setVisible(modeInit, choosingMode);
            setVisible(modeErase, choosingMode);
            setVisible(diskList, choosingDisk);
            setVisible(reviewLabel, reviewing);
            setVisible(logArea, installing);
            setVisible(progressBar, installing);
            setVisible(progressLabel, installing);
            setVisible(rescanBtn, choosingDisk);
            setVisible(backBtn, choosingDisk || reviewing);
            setVisible(nextBtn, choosingDisk || reviewing);

            if (choosingMode) {
                stepLabel.set('Step 1 of 4 — Choose disk operation');
                detailLabel.set('Initialize creates a fresh KiwiOS filesystem. Erase explicitly replaces the selected disk filesystem. Neither option is a secure erase.');
            } else if (choosingDisk) {
                stepLabel.set(`Step 2 of 4 — Select entire disk for ${titleForMode()}`);
                nextBtn.label = 'Review install';
                nextBtn.invalidate();
            } else if (reviewing) {
                stepLabel.set('Step 3 of 4 — Review installation');
                detailLabel.set('Confirm the selected whole target before any disk write occurs.');
                reviewLabel.set([
                    `Operation: ${titleForMode()}`,
                    `Target: ${target.name}`,
                    `Type: ${target.kind === 'ata' ? 'physical disk' : 'disk image'}`,
                    `Size: ${fmt.bytes(target.size || 0)}`,
                    '',
                    'Kiwi will format the entire selected target as ext4 and copy the live system.',
                ].join('\n'));
                nextBtn.label = mode === 'erase' ? 'Erase & Install' : 'Initialize & Install';
                nextBtn.invalidate();
            } else if (installing) {
                stepLabel.set('Step 4 of 4 — Installing Kiwi OS');
                detailLabel.set('Do not close the installer or power off while the target is being written.');
            }
            win.invalidate();
        }

        win.layout = (cw, ch) => {
            stepLabel.move(14, 10);
            detailLabel.move(14, 32);
            modeInit.move(14, 78); modeErase.move(204, 78);
            diskList.move(14, 78, cw - 28, 190);
            reviewLabel.move(14, 82);
            progressBar.move(14, 78, cw - 28, 16);
            progressLabel.move(14, 100);
            logArea.move(14, 122, cw - 28, ch - 174);
            rescanBtn.move(14, ch - 36);
            backBtn.move(cw - 238, ch - 36);
            nextBtn.move(cw - 154, ch - 36);
        };
        win.onOpen = render;
        return win;
    },
};
