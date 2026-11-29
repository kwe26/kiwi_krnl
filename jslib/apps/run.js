// Terminal: persistent kbash session, synchronous streaming I/O, no Run button.
import * as sys from 'sys';
import { Window, TextArea, TextField, C } from 'gui';

const ANSI = /\x1b\[[0-9;?]*[A-Za-z]/g;

export default {
    id: 'run', title: 'Terminal', icon: 'run',
    create(desktop, args = {}) {
        const win = new Window({ title: this.title, x: 100, y: 90, w: 640, h: 400, icon: 'run' });
        const out = win.add(new TextArea(4, 4, 300, 200, { readonly: true, color: C.silver, bg: C.black }));
        const cmd = win.add(new TextField(4, 0, 300, args.command || '', { onEnter: () => go() }));
        let inW = -1, outR = -1, pid = 0;

        out.setText('Kiwi synchronous terminal. Persistent kbash; Enter runs; & uses kbash jobs.\n');

        function appendOutput(s) {
            s = String(s);
            if (s.includes('\x1b[2J') || s.includes('\x1b[2J\x1b[H')) out.setText('');
            s = s.replace(ANSI, '');
            if (s) out.append(s);
            win.invalidate();
        }

        function pump() {
            if (outR < 0) return;
            for (let n = 0; n < 16; n++) {
                let s;
                try { s = sys.read(outR, 4096); }
                catch { return; }                 // EAGAIN: nothing ready
                if (!s) return;                  // EOF / no data
                appendOutput(s);
            }
        }

        function startShell() {
            if (pid) return;
            const inp = sys.pipe(), outp = sys.pipe();
            try {
                pid = sys.spawn('/bin/kbash', ['kbash'], {
                    stdin: inp[0], stdout: outp[1], stderr: outp[1], pgid: -1,
                });
                sys.close(inp[0]);
                sys.close(outp[1]);
                inW = inp[1]; outR = outp[0];
                sys.ioctl(outR, sys.FIONBIO, 1);
            } catch (e) {
                appendOutput('terminal: ' + e.message + '\n');
                try { sys.close(inp[0]); sys.close(inp[1]); } catch {}
                try { sys.close(outp[0]); sys.close(outp[1]); } catch {}
                pid = 0; inW = outR = -1;
            }
        }

        function stopShell() {
            if (pid) { try { sys.kill(pid, sys.SIGTERM); } catch {} }
            if (inW >= 0) { try { sys.close(inW); } catch {} }
            if (outR >= 0) { try { sys.close(outR); } catch {} }
            pid = 0; inW = outR = -1;
        }

        function go() {
            const line = cmd.value.trim();
            if (!line || inW < 0) return;
            try { sys.write(inW, cmd.value + '\n'); }
            catch (e) { appendOutput('terminal: ' + e.message + '\n'); }
            cmd.value = '';
            win.invalidate();
        }

        win.focus = cmd;
        win.onOpen = () => { startShell(); if (args.command) go(); };
        win.onClose = stopShell;
        win.every(20, pump);
        win.contextMenu = () => [
            { label: 'Clear output', run: () => { out.setText(''); win.invalidate(); } },
            { label: 'Run gfxdemo in a window', run: () => { sys.write(inW, 'gfxdemo &\n'); } },
        ];
        win.layout = (cw, ch) => {
            out.move(4, 4, cw - 8, ch - 42);
            cmd.move(4, ch - 31, cw - 8, 26);
        };
        return win;
    },
};
