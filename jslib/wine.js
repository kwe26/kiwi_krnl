// Wine port: configuration, prefixes and the list of runnable PE programs.
import * as sys from 'sys';
import * as fs from 'fs';
import path from 'path';
import { compatActive, listDrives } from 'ext4';

export const DEFAULT_PREFIX = '/home/wine';

const CONFIG_HEADER = `# Kiwi Wine port (see docs/wine.md)
#   prefix=PATH   root of the Windows drive tree (drive_c/...)
#   log=0|1       print PE loader tracing to stderr
`;

export function loadConfig() {
    const cfg = { prefix: DEFAULT_PREFIX, log: false };
    let text;
    try { text = fs.readFile('/etc/wine.conf'); } catch { return cfg; }
    for (const line of text.split('\n')) {
        if (!line || line.startsWith('#')) continue;
        const i = line.indexOf('=');
        if (i < 0) continue;
        const key = line.slice(0, i).trim(), val = line.slice(i + 1).trim();
        if (key === 'prefix' && val) cfg.prefix = val;
        else if (key === 'log') cfg.log = val !== '0' && val !== 'false';
    }
    return cfg;
}

export function saveConfig(cfg) {
    fs.writeFile('/etc/wine.conf', CONFIG_HEADER +
        'prefix=' + cfg.prefix + '\nlog=' + (cfg.log ? 1 : 0) + '\n');
}

const PREFIX_DIRS = [
    '', 'drive_c', 'drive_c/windows', 'drive_c/windows/system32',
    'drive_c/windows/system32/drivers', 'drive_c/windows/system32/drivers/etc',
    'drive_c/Program Files', 'drive_c/Program Files/Common Files',
    'drive_c/Documents and Settings', 'drive_c/Documents and Settings/Administrator',
    'drive_c/Documents and Settings/Administrator/Desktop',
    'drive_c/Documents and Settings/Administrator/My Documents',
    'drive_c/users', 'drive_c/users/root', 'dosdevices',
];

export function syncCompatDrives(prefix) {
    const lines = [`C:=${path.join(prefix, 'drive_c')}`, 'D:=/mnt', 'Z:=/'];
    if (compatActive()) {
        try {
            const drives = listDrives();
            drives.forEach((d, idx) => {
                const letter = String.fromCharCode(68 + idx); // D:, E:, F:...
                lines.push(`${letter}:=${d.path || '/dev/' + d.name}  # ext4 (${d.kind})`);
            });
        } catch {}
    }
    try { fs.writeFile(path.join(prefix, 'dosdevices/drives.conf'), lines.join('\n') + '\n'); } catch {}
}

export function createPrefix(prefix) {
    if (!prefix || !prefix.startsWith('/')) throw new Error('prefix must be an absolute path');
    for (const d of PREFIX_DIRS) fs.mkdir(path.join(prefix, d), { recursive: true });
    const writeIfMissing = (rel, content) => {
        const p = path.join(prefix, rel);
        if (!fs.exists(p)) fs.writeFile(p, content);
    };
    writeIfMissing('drive_c/windows/win.ini', '[Windows]\nload=\nrun=\nNullPort=None\n');
    writeIfMissing('drive_c/windows/system.ini', '[boot]\nshell=explorer.exe\n');
    writeIfMissing('drive_c/windows/system32/drivers/etc/hosts', '127.0.0.1 localhost\n');
    syncCompatDrives(prefix);
}

export function ensurePrefix() {
    const cfg = loadConfig();
    if (!fs.exists(path.join(cfg.prefix, 'drive_c/Program Files'))) createPrefix(cfg.prefix);
    else syncCompatDrives(cfg.prefix);
    return cfg.prefix;
}

// Every *.exe under drive_c, plus PE files dropped at the prefix root.
export function listPrograms(prefix) {
    const out = [], seen = new Set();
    const add = (dir, name) => {
        const p = path.join(dir, name);
        if (seen.has(p)) return;
        seen.add(p);
        let size = 0;
        try { size = fs.stat(p)?.size || 0; } catch {}
        out.push({ name, path: p, dir, size });
    };
    const scan = (dir, depth) => {
        let entries;
        try { entries = fs.readdir(dir); } catch { return; }
        for (const e of entries) {
            if (e.isDir) { if (depth < 4) scan(path.join(dir, e.name), depth + 1); }
            else if (/\.exe$/i.test(e.name)) add(dir, e.name);
        }
    };
    scan(path.join(prefix, 'drive_c'), 0);
    scan(prefix, 0);
    return out.sort((a, b) => (a.name < b.name ? -1 : a.name > b.name ? 1 : 0));
}

// Ask the runner itself which DLL shims it exports.  Falls back to a short
// note when the runner cannot be started (e.g. a stale image).
export function apiSummary() {
    let nul = -1, rd = -1, wr = -1, text = '';
    try {
        nul = sys.open('/dev/null', sys.O_RDWR);
        const p = sys.pipe();
        rd = p[0]; wr = p[1];
        sys.spawn('/bin/wine', ['wine', '--dlls'], {
            stdin: nul, stdout: wr, stderr: wr, pgid: -1,
        });
        sys.close(wr); wr = -1;
        sys.close(nul); nul = -1;
        sys.ioctl(rd, sys.FIONBIO, 1);
        for (let i = 0; i < 400; i++) {
            let s = null;
            try { s = sys.read(rd, 4096); } catch { s = null; }
            if (s === '') break;              // EOF: the runner has exited
            if (s) { text += s; continue; }
            sys.sleep(2);
        }
    } catch (e) {
        text = '';
    } finally {
        try { if (wr >= 0) sys.close(wr); } catch {}
        try { if (rd >= 0) sys.close(rd); } catch {}
        try { if (nul >= 0) sys.close(nul); } catch {}
    }
    text = text.trim();
    return text || 'kernel32.dll: 29 functions\nuser32.dll:   2 functions\ngdi32.dll:    not yet';
}
