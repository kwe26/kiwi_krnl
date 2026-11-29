#!/bin/kjs
// crashdrv - debugging: make a running driver fail on purpose.
//
//   crashdrv adwinmgr
//
// The driver is asked to fault (the kernel logs it like any crashing
// program); whatever depends on it must fall back.  For adwinmgr the
// desktop drops the glass layer and returns to classic drawing, with
// every window still open.  `drv start NAME` brings the driver back.
import * as sys from 'sys';
import drv from 'drv';

const name = sys.argv[1];
if (!name) {
    sys.write(2, 'usage: crashdrv NAME\n');
    sys.exit(2);
}
try {
    const pid = drv.crash(name);
    sys.write(1, `crashdrv: ${name} (pid ${pid}) has been crashed; see dmesg\n`);
} catch (e) {
    sys.write(2, `crashdrv: ${e.message}\n`);
    sys.exit(1);
}
