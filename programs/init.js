#!/bin/kjs
// init - PID 1, written in JavaScript: greets, runs /etc/rc, keeps a shell alive.
import * as sys from 'sys';
import * as kernel from 'kernel';
import { color } from 'tty';
import fmt from 'fmt';
import kz from 'kz';
import drv from 'drv';
import { loadSession } from 'user';

const u = sys.uname();
const z = kz.stats();
sys.write(1, `\n${color.bgreen('Kiwi')} ${u.release} (${u.machine}) - init is JavaScript (QuickJS), pid ${sys.getpid()}\n` +
    `${fmt.bytes(z.ram)} RAM, ${z.fs_files} files: ${fmt.bytes(z.fs_bytes)} held compressed in ` +
    `${fmt.bytes(z.fs_zbytes)} (${fmt.ratio(z.fs_bytes, z.fs_zbytes)})\n\n`);

try { sys.write(1, sys.readFile('/etc/motd')); } catch {}

let gpuPid = 0;
let gpuFailureAt = 0;

function reapUntil(pid) {
    for (;;) {
        const r = sys.wait(-1);
        if (r && r.pid === gpuPid) {
            gpuPid = 0;
            gpuFailureAt = sys.uptime();
            try { gpuPid = drv.start('gpu'); }
            catch (e) { sys.write(2, 'init: GPU recovery: ' + e.message + '\n'); }
        }
        if (gpuFailureAt && sys.uptime() - gpuFailureAt >= 1000) {
            try {
                if (!drv.status('gpu').running)
                    sys.writeFile('/tmp/kjs-sod.log', 'component=gpu\nGPU driver gpud stopped or failed to start\n');
            } catch {}
            gpuFailureAt = 0;
        }
        if (!r || r.pid === pid) return r;
    }
}

if (sys.stat('/etc/rc')) reapUntil(sys.spawn('/bin/kbash', ['kbash', '/etc/rc']));

// drivers marked autostart=yes in /etc/drivers
for (const d of drv.list()) {
    if (!d.autostart) continue;
    try {
        const pid = drv.start(d.name);
        if (d.name === 'gpu') gpuPid = pid;
    } catch (e) { sys.write(2, `init: driver ${d.name}: ${e.message}\n`); }
}

// /etc/desk.conf chooses the session: an interactive shell or the logon UI.
const session = loadSession();
for (;;) {
    let pid;
    try {
        if (session === 'user') {
            if (!drv.status('gpu').running) gpuPid = drv.start('gpu');
            pid = sys.spawn('/bin/logon', ['logon', '--desktop']);
        } else {
            pid = sys.spawn('/bin/kbash', ['kbash'], { pgid: -1 });
        }
    } catch (e) {
        sys.write(2, `init: cannot start ${session === 'user' ? 'logon' : 'shell'}: ${e.message}\n`);
        sys.sleep(1000);
        continue;
    }
    const r = reapUntil(pid);
    sys.ttyRaw(false);
    if (session === 'user' && r && (r.signal || r.code !== 0)) {
        const msg = `Critical process 'logon' died (code ${r.code}, signal ${r.signal})`;
        sys.write(2, `init: ${msg}\n`);
        try {
            sys.writeFile('/tmp/kjs-sod.log', `component=logon\ncode=${kernel.KP_CRITICAL_PROCESS_DIED}\n${msg}\n`);
        } catch {}
        sys.sleep(1500);
        // Fallback if SOD watchdog did not panic in time
        try { kernel.panic(kernel.KP_CRITICAL_PROCESS_DIED, msg); } catch {}
    }
    if (session === 'user') {
        sys.write(1, `\ninit: session ended (${r ? r.code : '?'}), returning to logon\n\n`);
        continue;
    }
    sys.write(1, `\ninit: shell exited (${r ? r.code : '?'}), starting a new one\n\n`);
}
