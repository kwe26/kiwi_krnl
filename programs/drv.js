#!/bin/kjs
// drv - manage user-space drivers (/etc/drivers/*.conf).
//
//   drv                     list drivers and whether they run
//   drv start|stop|restart NAME
//   drv status NAME
import * as sys from 'sys';
import drv from 'drv';

const [cmd = 'list', name, arg2] = sys.argv.slice(1);
const out = (s) => sys.write(1, s + '\n');
try {
    const runAction = (act, target) => {
        if (act === 'start') out(`${target}: started, pid ${drv.start(target)}`);
        else if (act === 'stop') out(drv.stop(target) ? `${target}: stopped` : `${target}: was not running`);
        else if (act === 'restart') { drv.stop(target); out(`${target}: restarted, pid ${drv.start(target)}`); }
        else if (act === 'crash') { drv.crash(target); out(`${target}: crashed`); }
        else if (act === 'status') {
            const st = drv.status(target);
            out(`${st.name}: ${st.running ? `running (pid ${st.pid})` : 'stopped'}`);
            out(`  ${st.description || ''}`);
            out(`  exec ${st.exec}, type ${st.type || '-'}, autostart ${st.autostart ? 'yes' : 'no'}`);
        } else {
            out('usage: drv [list | start NAME | stop NAME | restart NAME | crash NAME | status NAME | control NAME ACTION]');
            sys.exit(2);
        }
    };
    switch (cmd) {
    case 'list': case 'ls':
        out('NAME         TYPE      STATE     PID  DESCRIPTION');
        for (const d of drv.list()) {
            const st = drv.status(d.name);
            out(`${d.name.padEnd(12)} ${(d.type || '-').padEnd(9)} ${(st.running ? 'running' : 'stopped').padEnd(9)} ${String(st.pid || '-').padStart(4)}  ${d.description || ''}`);
        }
        break;
    case 'control': runAction(arg2 || 'status', name); break;
    default: runAction(cmd, name); break;
    }
} catch (e) {
    sys.write(2, `drv: ${e.message}\n`);
    sys.exit(1);
}
