#!/bin/kjs
// kpanic - crash the kernel on purpose and show the blue screen.
//
//   kpanic [-y] [MESSAGE]       manually initiated crash (STOP 0xE2)
//   kpanic -t pf|ud|de [-y]     crash through a real CPU exception in the
//                               kernel: page fault, invalid opcode, divide
//   kpanic -c CODE [MESSAGE]    any STOP code (e.g. -c 0x50)
//
// Asks for confirmation unless -y is given.  Boot with panic=N to reboot
// N seconds after the crash, panic=halt to stay on the blue screen.
import * as sys from 'sys';
import * as kernel from 'kernel';
import { parse } from 'args';

const o = parse(sys.argv.slice(1), { boolean: 'yh', string: 'tc' });
if (o.h) {
    sys.write(1, 'usage: kpanic [-y] [-t pf|ud|de] [-c CODE] [MESSAGE]\n');
    sys.exit(0);
}
const tests = { pf: kernel.KP_TEST_PAGE_FAULT, ud: kernel.KP_TEST_INVALID_OPCODE,
                de: kernel.KP_TEST_DIVIDE_ERROR };
let code = kernel.KP_MANUALLY_INITIATED_CRASH;
if (o.t) {
    if (!(o.t in tests)) {
        sys.write(2, `kpanic: unknown test '${o.t}' (pf, ud, de)\n`);
        sys.exit(2);
    }
    code = tests[o.t];
} else if (o.c) {
    code = Number(o.c);
    if (!Number.isInteger(code) || code <= 0) {
        sys.write(2, `kpanic: bad code '${o.c}'\n`);
        sys.exit(2);
    }
}
const msg = o._.join(' ');

if (!o.y) {
    sys.write(1, 'This will stop the system with a kernel panic. Continue? [y/N] ');
    const answer = sys.read(0, 64).trim().toLowerCase();
    if (answer !== 'y' && answer !== 'yes') {
        sys.write(1, 'cancelled\n');
        sys.exit(1);
    }
}
try {
    kernel.panic(code, msg);
} catch (e) {
    sys.write(2, `kpanic: ${e.message}\n`);
}
sys.exit(1);
