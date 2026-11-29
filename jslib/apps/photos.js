// Photo Viewer: view BMP images and set them as desktop wallpaper.
import * as sys from 'sys';
import * as gfx from 'gfx';
import path from 'path';
import fmt from 'fmt';
import { Window, Canvas, Button, TextField, Label, C, messageBox, openFileDialog } from 'gui';

const IMG_EXT = /\.bmp$/i;

export default {
    id: 'photos', title: 'Photo Viewer', icon: 'computer',
    create(desktop, args = {}) {
        let current = args.file || '';
        let siblings = [];
        let idx = -1;

        const win = new Window({ title: 'Photo Viewer', x: 140, y: 54, w: 560, h: 420, icon: 'computer', minW: 360, minH: 260 });
        const pathField = win.add(new TextField(8, 8, 320, current, { onEnter: (t) => load(t.trim()) }));
        const openBtn = win.add(new Button(0, 8, 66, 24, 'Browse', () => {
            openFileDialog(desktop, {
                title: 'Open BMP Image',
                dir: '/usr/share/wallpapers',
                onSelect: (f) => load(f),
            });
        }));
        const prevBtn = win.add(new Button(0, 8, 56, 24, 'Prev', () => step(-1)));
        const nextBtn = win.add(new Button(0, 8, 56, 24, 'Next', () => step(1)));
        const wallBtn = win.add(new Button(0, 0, 124, 24, 'Set Wallpaper', () => {
            if (!current) return;
            desktop.setWallpaper('image:' + current);
            status.set('Applied wallpaper: ' + current);
        }));
        const status = win.add(new Label(8, 0, 'Open a .bmp file to view.', { color: C.disabled, maxW: 400 }));

        const canvas = win.add(new Canvas(8, 40, 540, 320, (g, w, h) => {
            g.use();
            g.fill(0, 0, w, h, 0x0e131a);
            if (current) {
                gfx.wallpaperPreview('image:' + current, g.ox, g.oy, w, h);
            } else {
                g.textCenter(0, (h >> 1) - 8, w, 'No image loaded (.bmp)', C.disabled);
            }
            g.roundFrame(0, 0, w, h, C.border, 4);
        }));

        function scanDir(dir) {
            try {
                siblings = sys.readdir(dir)
                    .filter(e => e.type === 'file' && IMG_EXT.test(e.name))
                    .map(e => path.join(dir, e.name))
                    .sort();
            } catch {
                siblings = [];
            }
        }

        function load(file) {
            if (!file) {
                scanDir('/usr/share/wallpapers');
                if (siblings.length) file = siblings[0];
                else return;
            }
            const st = sys.stat(file);
            if (!st || !st.isFile) {
                messageBox(desktop, 'Photo Viewer', `Cannot open ${file}`);
                return;
            }
            current = file;
            pathField.value = file;
            scanDir(path.dirname(file));
            idx = siblings.indexOf(file);
            win.setTitle(`Photo Viewer - ${path.basename(file)}`);
            status.set(`${path.basename(file)} (${fmt.bytes(st.size)})`);
            win.invalidate();
        }

        function step(delta) {
            if (!siblings.length) return;
            idx = (idx + delta + siblings.length) % siblings.length;
            load(siblings[idx]);
        }

        win.layout = (cw, ch) => {
            const fw = Math.max(120, cw - 206);
            pathField.move(8, 8, fw, 24);
            openBtn.move(14 + fw, 8, 60, 24);
            prevBtn.move(78 + fw, 8, 56, 24);
            nextBtn.move(138 + fw, 8, 56, 24);
            canvas.move(8, 40, cw - 16, ch - 80);
            status.move(8, ch - 28);
            status.maxW = Math.max(120, cw - 150);
            wallBtn.move(cw - 134, ch - 32, 126, 24);
        };
        win.onOpen = () => load(current);
        return win;
    },
};
