#!/bin/kjs
// wallpaper - show or set the desktop background (/etc/desktop.conf).
//
//   wallpaper                 the current setting
//   wallpaper list            built-in choices and BMPs in /usr/share/wallpapers
//   wallpaper SPEC            set it: pattern:NAME  color:#RRGGBB
//                             gradient:#RRGGBB,#RRGGBB  image:/path.bmp
// A running desktop picks the change up within a second.
import * as sys from 'sys';
import { readConfig, writeConfig, wallpaperChoices, DEFAULT_WALLPAPER } from 'gui';

const arg = sys.argv[1];
const cfg = readConfig();
if (!arg) {
    sys.write(1, `${cfg.wallpaper || DEFAULT_WALLPAPER}\n`);
} else if (arg === 'list') {
    for (const c of wallpaperChoices()) sys.write(1, `${c.name.padEnd(12)} ${c.spec}\n`);
} else {
    const choice = wallpaperChoices().find(c => c.name.toLowerCase() === arg.toLowerCase());
    const spec = choice ? choice.spec : arg;
    if (!/^(pattern|color|gradient|image):/.test(spec)) {
        sys.write(2, `wallpaper: '${arg}' is not a name from 'wallpaper list' or a spec\n`);
        sys.exit(2);
    }
    if (spec.startsWith('image:') && !sys.stat(spec.slice(6))) {
        sys.write(2, `wallpaper: ${spec.slice(6)}: no such file\n`);
        sys.exit(1);
    }
    cfg.wallpaper = spec;
    writeConfig(cfg);
    sys.write(1, `wallpaper: ${spec}\n`);
}
