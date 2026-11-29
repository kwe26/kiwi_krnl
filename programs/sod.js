#!/bin/kjs
// sod - Screen Of Death watchdog driver.
//
// Runs as a background daemon (never opens a window).  On each poll tick:
//   1. Monitors critical session processes (logon, deskie) via sys.ps():
//        • >1 deskie running            -> kernel panic (KP_DOUBLE_DESKIE)
//        • >1 logon running             -> kernel panic (KP_LOGON_DUPLICATE)
//        • logon died while deskie live -> kernel panic (KP_CRITICAL_PROCESS_DIED)
//        • deskie/logon killed by signal -> kernel panic (KP_CRITICAL_PROCESS_DIED)
//   2. Polls /tmp/kjs-sod.log written by the kjs runtime (sod_report in
//      kjs/main.c) or init.js:
//        • critical component (logon, deskie, init, kbash) -> kernel panic
//        • recoverable component -> mini-panic (logged to /dev/kmsg, process cleaned up)
//   3. Watches /run/drv/sod.ctl for driver control requests ("crash" self-test).
//
// Configuration: /etc/drivers/sod.conf (type=watchdog, autostart=yes)
import * as sys from 'sys';
import * as kernel from 'kernel';

const SOD_LOG   = '/tmp/kjs-sod.log';
const CTL_FILE  = '/run/drv/sod.ctl';
const KMSG      = '/dev/kmsg';
const POLL_MS   = 200;

// Components whose failure is unrecoverable and triggers a full kernel panic
const CRITICAL = new Set(['logon', 'deskie', 'init', 'kbash']);

let sawLogon = false;
let sawDeskie = false;

function log(msg) {
    try { sys.writeFile(KMSG, `sod: ${msg}\n`); } catch {}
}

function readLog() {
    try {
        const text = sys.readFile(SOD_LOG);
        if (text && text.trim() && text.trim() !== 'cleared')
            return text.trim();
    } catch {}
    return null;
}

function clearLog() {
    try { sys.writeFile(SOD_LOG, 'cleared\n'); } catch {}
}

function parseReport(text) {
    const lines = text.replace(/\033\[[0-9;]*m/g, '').split('\n');
    let component = 'unknown';
    let code = 0;
    for (const line of lines) {
        const mc = /^component=(.+)$/.exec(line);
        if (mc) { component = mc[1].trim(); continue; }
        const mk = /^code=(.+)$/.exec(line);
        if (mk) { code = Number(mk[1].trim()) || 0; continue; }
        const pathMatch = /\/bin\/(\w+)/.exec(line);
        if (pathMatch && component === 'unknown') component = pathMatch[1];
    }
    const detail = lines.filter(l => !/^(component|code)=/.test(l)).join('\n').trim();
    return { component, code, detail };
}

function miniPanic(component, detail) {
    log(`--- MINI-PANIC -------------------------------`);
    log(`KJS exception in '${component}' (recoverable)`);
    for (const line of detail.split('\n').slice(0, 12))
        log(`  ${line.slice(0, 120)}`);
    log(`----------------------------------------------`);
    try {
        for (const p of sys.ps()) {
            if (p.name === component && p.state === 'Z') {
                try { sys.kill(p.pid, sys.SIGKILL); } catch {}
            }
        }
    } catch {}
}

function fullPanic(code, component, detail) {
    const stopCode = code || kernel.KP_KJS_EXCEPTION;
    log(`FATAL: ${component} failure (stop 0x${stopCode.toString(16)})`);
    const firstLine = (detail || 'Critical failure').split('\n')[0].slice(0, 180);
    const msg = `${component}: ${firstLine}`;
    try {
        kernel.panic(stopCode, msg);
    } catch (e) {
        log(`panic syscall failed: ${e.message}`);
        sys.exit(99);
    }
}

// Watch live processes for duplicate sessions or killed critical processes.
function checkProcesses() {
    let procs;
    try { procs = sys.ps(); } catch { return; }

    let logonLive = 0, deskieLive = 0;
    let logonZombie = false, deskieZombie = false;
    for (const p of procs) {
        if (p.name === 'logon') {
            if (p.state === 'Z') logonZombie = true;
            else logonLive++;
        } else if (p.name === 'deskie') {
            if (p.state === 'Z') deskieZombie = true;
            else deskieLive++;
        }
    }

    if (deskieLive > 1) {
        fullPanic(kernel.KP_DOUBLE_DESKIE, 'deskie', 'Duplicate Deskie desktop session detected');
    }
    if (logonLive > 1) {
        fullPanic(kernel.KP_LOGON_DUPLICATE, 'logon', 'Duplicate logon session detected');
    }

    // If logon was running and disappeared/zombied while deskie is still alive,
    // logon was killed underneath an active session.
    if (sawLogon && (logonZombie || logonLive === 0) && (deskieLive > 0 || sawDeskie)) {
        // Allow clean simultaneous exit (both gone, nothing pending) unless deskie is still alive
        if (deskieLive > 0) {
            fullPanic(kernel.KP_CRITICAL_PROCESS_DIED, 'logon',
                'Critical process logon terminated while Deskie session was active');
        }
    }

    sawLogon = logonLive > 0;
    sawDeskie = deskieLive > 0;
}

function checkCtl() {
    try {
        const cmd = sys.readFile(CTL_FILE);
        if (!cmd) return;
        const action = cmd.trim();
        sys.unlink(CTL_FILE);
        if (action === 'crash') {
            log('crash self-test requested');
            kernel.panic(kernel.KP_MANUALLY_INITIATED_CRASH, 'SOD driver self-test');
        }
    } catch {}
}

log('watchdog started (pid ' + sys.getpid() + ')');

for (;;) {
    checkProcesses();

    const report = readLog();
    if (report) {
        const { component, code, detail } = parseReport(report);
        clearLog();
        if (CRITICAL.has(component)) {
            fullPanic(code || kernel.KP_KJS_EXCEPTION, component, detail);
        } else {
            miniPanic(component, detail);
        }
    }

    checkCtl();
    sys.sleep(POLL_MS);
}
