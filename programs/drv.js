#!/bin/kjs
// drv - manage user-space drivers (/etc/drivers/*.conf).
//
//   drv                     list drivers and whether they run
//   drv start|stop|restart NAME
//   drv status NAME
import * as sys from 'sys';
import drv from 'drv';

const [cmd = 'list', name] = sys.argv.slice(1);
const out = (s) => sys.write(1, s + '\n');
try {
    switch (cmd) {
    case 'list': case 'ls':
        out('NAME         TYPE      STATE     PID  DESCRIPTION');
        for (const d of drv.list()) {
            const st = drv.status(d.name);
            out(`${d.name.padEnd(12)} ${(d.type || '-').padEnd(9)} ${(st.running ? 'running' : 'stopped').padEnd(9)} ${String(st.pid || '-').padStart(4)}  ${d.description || ''}`);
        }
        break;
    case 'start': out(`${name}: started, pid ${drv.start(name)}`); break;
    case 'stop': out(drv.stop(name) ? `${name}: stopped` : `${name}: was not running`); break;
    case 'restart': drv.stop(name); out(`${name}: restarted, pid ${drv.start(name)}`); break;
    case 'status': {
        const st = drv.status(name);
        out(`${st.name}: ${st.running ? `running (pid ${st.pid})` : 'stopped'}`);
        out(`  ${st.description || ''}`);
        out(`  exec ${st.exec}, type ${st.type || '-'}, autostart ${st.autostart ? 'yes' : 'no'}`);
        break;
    }
    default:
        out('usage: drv [list | start NAME | stop NAME | restart NAME | status NAME]');
        sys.exit(2);
    }
} catch (e) {
    sys.write(2, `drv: ${e.message}\n`);
    sys.exit(1);
}
