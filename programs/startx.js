#!/bin/kjs
// startx - launch the newer Deskie desktop environment and its Ki counterpart apps.
import * as sys from 'sys';

// The x64/default graphical session is always Deskie; do not forward a caller-supplied program.\nconst pid = sys.spawn('/bin/deskie', ['deskie']);
if (pid < 0) {
    sys.write(2, 'startx: failed to launch /bin/deskie\n');
    sys.exit(1);
}
const r = sys.wait(pid);
sys.exit(r ? r.code : 0);
