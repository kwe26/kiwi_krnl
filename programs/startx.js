#!/bin/kjs
// startx - launch the newer Deskie desktop environment and its Ki counterpart apps.
import * as sys from 'sys';

const pid = sys.spawn('/bin/deskie', ['deskie', ...sys.argv.slice(1)]);
if (pid < 0) {
    sys.write(2, 'startx: failed to launch /bin/deskie\n');
    sys.exit(1);
}
const r = sys.wait(pid);
sys.exit(r ? r.code : 0);
