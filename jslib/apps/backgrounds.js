// Backgrounds: pick the desktop background (patterns, colours, gradients,
// BMP images in /usr/share/wallpapers), or type any spec, e.g.
// image:/home/me.bmp or gradient:#203040,#000000.
import { Window, ListView, Button, Label, TextField, Canvas, wallpaperChoices } from 'gui';
import * as gfx from 'gfx';

export default {
    id: 'backgrounds', title: 'Backgrounds', icon: 'computer', single: true,
    create(desktop) {
        const win = new Window({ title: this.title, x: 180, y: 70, w: 460, h: 340, icon: 'computer', minW: 360, minH: 260 });
        const choices = wallpaperChoices();
        const list = win.add(new ListView(8, 8, 200, 200, {
            columns: [{ title: 'Background', w: 170 }],
            rows: choices.map(c => ({ spec: c.spec, cells: [c.name] })),
            onSelect: (r) => { spec.value = r.spec; win.invalidate(); },
            onActivate: (r) => desktop.setWallpaper(r.spec),
        }));
        const spec = win.add(new TextField(8, 0, 200, desktop.config.wallpaper || ''));
        const hint = win.add(new Label(8, 0, 'Double-click to apply, or edit the spec:'));
        const apply = win.add(new Button(0, 0, 80, 24, 'Apply', () => {
            if (spec.value.trim()) desktop.setWallpaper(spec.value.trim());
            win.invalidate();
        }));
        const current = win.add(new Label(0, 0, '', { maxW: 220 }));
        // the selected background, rendered small
        const preview = win.add(new Canvas(0, 0, 200, 150, (g, w, h) => {
            g.use();
            gfx.wallpaperPreview(spec.value.trim(), g.ox, g.oy, w, h);
            g.bevel(0, 0, w, h, gfx.SUNKEN);
        }));
        win.layout = (cw, ch) => {
            list.move(8, 8, 200, ch - 80);
            hint.move(8, ch - 66);
            spec.move(8, ch - 46, cw - 104, 22);
            apply.move(cw - 88, ch - 46);
            preview.move(220, 8, cw - 228, Math.round((cw - 228) * 3 / 4));
            current.move(220, Math.round((cw - 228) * 3 / 4) + 16);
        };
        win.every(1000, () => {
            const w = desktop.config.wallpaper || '';
            current.set(`In use:\n${w.length > 26 ? '...' + w.slice(-23) : w}`);
        });
        return win;
    },
};
