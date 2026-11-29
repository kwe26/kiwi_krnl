#!/bin/kjs
// desktop - modern Windows 11-style Kiwi desktop: translucent taskbar, Start menu, icons and windows.
// Everything here is JavaScript on top of the native 'gfx' module.  C programs
// that open graphics (gfx_open) while it runs become windows here.
//   desktop [-r WIDTHxHEIGHT]      Start > Shut Down to return to the shell
import * as sys from 'sys';
import { Desktop } from 'gui';
import inspector from 'apps/inspector';
import taskmgr from 'apps/taskmgr';
import files from 'apps/files';
import notepad from 'apps/notepad';
import calc from 'apps/calc';
import run from 'apps/run';
import about from 'apps/about';
import drivers from 'apps/drivers';
import backgrounds from 'apps/backgrounds';
import user from 'apps/user';
import wine from 'apps/wine';

// Optional logon front end; passwords are verified by the kernel.
if (sys.argv.includes('--logon')) {
    const nul = sys.open('/dev/null', sys.O_RDWR);
    try {
        const pid = sys.spawn('/bin/logon', ['logon', '--desktop'], { stdin: nul, stdout: nul, stderr: nul });
        sys.wait(pid);
    } finally { sys.close(nul); }
    sys.exit(0);
}

const ri = sys.argv.indexOf('-r');
const [w, h] = ri > 0 ? sys.argv[ri + 1].split('x').map(Number) : [800, 600];
let d;
try {
    d = new Desktop(w, h);
} catch (e) {
    sys.write(2, `desktop: ${e.message}\n`);
    sys.exit(1);
}
for (const app of [inspector, taskmgr, files, notepad, calc, run, drivers, wine, backgrounds, user, about]) d.register(app);
// desktop --app NAME opens one app straight away (used by winecfg-style helpers)
const ai = sys.argv.indexOf('--app');
const startApp = ai > 0 ? sys.argv[ai + 1] : '';
// C graphics programs run as windows on the desktop
d.register({ id: 'gfxdemo', title: 'GUI Demo (C)', icon: 'computer', program: '/bin/gfxdemo', desktopIcon: false });
// A clean modern desktop; applications live in the centered Start menu.
if (startApp) d.launch(startApp);
try {
    d.run();
} catch (e) {
    try { (await import('gfx')).close(); } catch {}
    sys.write(2, `desktop crashed: ${e.message}\n${e.stack || ''}\n`);
    sys.exit(1);
}
