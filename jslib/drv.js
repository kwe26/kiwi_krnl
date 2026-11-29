// drv: user-space drivers.  A driver is a program described by
// /etc/drivers/NAME.conf (name, description, exec, type, autostart).  It
// runs as its own process group; its pid is kept in /run/drv/NAME.pid and
// its output goes to the kernel log.  Drivers read /run/drv/NAME.ctl for
// requests: "stop", or "crash" (a debugging aid: fail on purpose so the
// fallback path can be tested).
import * as sys from 'sys';
import * as fs from 'fs';

const CONF_DIR = '/etc/drivers', RUN_DIR = '/run/drv';

function parse(text) {
    const o = {};
    for (const line of text.split('\n')) {
        const m = /^\s*([A-Za-z_]+)\s*=\s*(.*?)\s*$/.exec(line);
        if (m && !line.trim().startsWith('#')) o[m[1]] = m[2];
    }
    return o;
}

export function list() {
    if (!fs.exists(CONF_DIR)) return [];
    return fs.readdir(CONF_DIR).filter(e => e.name.endsWith('.conf')).map(e => {
        const c = parse(fs.readFile(`${CONF_DIR}/${e.name}`));
        c.name ??= e.name.slice(0, -5);
        c.autostart = c.autostart === 'yes';
        return c;
    });
}

export function find(name) {
    const d = list().find(c => c.name === name);
    if (!d) throw new Error(`no such driver: ${name} (see ${CONF_DIR})`);
    return d;
}

const pidFile = (name) => `${RUN_DIR}/${name}.pid`;
const ctlFile = (name) => `${RUN_DIR}/${name}.ctl`;

function alive(pid) {
    const p = sys.ps().find(x => x.pid === pid);
    return p && p.state !== 'Z' ? p : null;
}

export function status(name) {
    const d = find(name);
    let pid = 0;
    try { pid = Number(fs.readFile(pidFile(name)).trim()); } catch {}
    const p = pid ? alive(pid) : null;
    return { ...d, running: !!p, pid: p ? pid : 0, process: p };
}

function log(msg) {
    try { sys.writeFile('/dev/kmsg', `drv: ${msg}\n`); } catch {}
}

export function start(name) {
    const st = status(name);
    if (st.running) return st.pid;
    if (!fs.exists(RUN_DIR)) fs.mkdir(RUN_DIR, { recursive: true });
    try { sys.unlink(ctlFile(name)); } catch {}
    const out = sys.open('/dev/kmsg', sys.O_WRONLY);
    const nul = sys.open('/dev/null', sys.O_RDONLY);
    let pid;
    try {
        pid = sys.spawn(st.exec, [st.exec], { stdin: nul, stdout: out, stderr: out, pgid: -1 });
    } finally {
        sys.close(out);
        sys.close(nul);
    }
    fs.writeFile(pidFile(name), `${pid}\n`);
    log(`started ${name} (pid ${pid})`);
    return pid;
}

// ask, wait, then insist
function request(name, what, timeoutMs) {
    const st = status(name);
    if (!st.running) return false;
    fs.writeFile(ctlFile(name), `${what}\n`);
    const end = sys.uptime() + timeoutMs;
    while (sys.uptime() < end) {
        if (!alive(st.pid)) return true;
        sys.sleep(50);
    }
    return false;
}

export function stop(name) {
    const d = find(name);
    if (d.protected === 'yes' || d.stop === 'refuse') {
        throw new Error(name + ' is protected and cannot be stopped');
    }
    if (name === 'gpu') throw new Error('GPU is required by Deskie; stop refused');
    const st = status(name);
    if (!st.running) return false;
    if (!request(name, 'stop', 1500)) {
        try { sys.kill(st.pid, sys.SIGKILL); } catch {}
    }
    try { sys.unlink(pidFile(name)); } catch {}
    log(`stopped ${name}`);
    return true;
}

// debugging: make the driver fail as if it had a bug
export function crash(name) {
    const st = status(name);
    if (!st.running) throw new Error(`${name} is not running`);
    log(`crash requested for ${name} (pid ${st.pid})`);
    if (!request(name, 'crash', 2000)) {
        try { sys.kill(st.pid, 11); } catch {}       // no handler: fault it from outside
    }
    return st.pid;
}

export default { list, find, status, start, stop, crash };
