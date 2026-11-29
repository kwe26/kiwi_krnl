// Drivers: list the user-space drivers (/etc/drivers) and start, stop or
// crash them (crash is a debugging aid, like the crashdrv command).
import * as sys from 'sys';
import drv from 'drv';
import { Window, ListView, Button, Label, messageBox } from 'gui';

export default {
    id: 'drivers', title: 'Drivers', icon: 'chip', single: true,
    create(desktop) {
        const win = new Window({ title: this.title, x: 160, y: 90, w: 560, h: 300, icon: 'chip', minW: 420, minH: 220 });
        const list = win.add(new ListView(8, 8, 300, 200, {
            columns: [{ title: 'Driver', w: 90 }, { title: 'Type', w: 70 }, { title: 'State', w: 70 },
                      { title: 'PID', w: 46, align: 'r' }, { title: 'Description', w: 400 }],
        }));
        const info = win.add(new Label(8, 0, '', { maxW: 520 }));
        const act = (what, fn) => () => {
            const r = list.selectedRow;
            if (!r) return;
            try { fn(r.name); } catch (e) { messageBox(desktop, 'Drivers', `${what} ${r.name}: ${e.message}`); }
            update();
        };
        const start = win.add(new Button(0, 0, 80, 24, 'Start', act('start', (n) => desktop.children.add(drv.start(n)))));
        const stop = win.add(new Button(0, 0, 80, 24, 'Stop', act('stop', (n) => drv.stop(n))));
        const crash = win.add(new Button(0, 0, 80, 24, 'Crash', act('crash', (n) => {
            drv.crash(n);
            messageBox(desktop, 'Drivers', `${n} was crashed on purpose.\nSee dmesg for the fault; Start brings it back.`);
        })));

        function update() {
            list.setRows(drv.list().map(d => {
                const st = drv.status(d.name);
                return { name: d.name, icon: 'chip',
                         cells: [d.name, d.type || '-', st.running ? 'running' : 'stopped', st.pid || '-', d.description || ''] };
            }));
            const r = list.selectedRow;
            info.set(r ? `${r.name}: ${drv.find(r.name).exec}` : 'Select a driver.');
        }
        win.layout = (cw, ch) => {
            list.move(8, 8, cw - 16, ch - 76);
            info.move(8, ch - 62);
            start.move(cw - 264, ch - 32);
            stop.move(cw - 176, ch - 32);
            crash.move(cw - 88, ch - 32);
        };
        win.every(1000, update);
        win.onOpen = update;
        return win;
    },
};
