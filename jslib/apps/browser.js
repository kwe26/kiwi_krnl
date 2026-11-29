// KiWeb: HTTP/HTTPS web viewer using Kiwi's TCP/IPv4 stack and CA cert bundle.
import { httpRequest, loadCaBundle, CA_BUNDLE_PATH } from 'net';
import { Window, TextField, Button, TextArea, Label, C } from 'gui';

export default {
    id: 'browser', title: 'KiWeb', icon: 'windows',
    create(desktop, args = {}) {
        const win = new Window({ title: 'KiWeb', icon: 'windows', x: 100, y: 48, w: 620, h: 430, minW: 440, minH: 300 });
        const urlBar = win.add(new TextField(8, 8, 440, args.url || 'http://example.com', { onEnter: () => go() }));
        const goBtn = win.add(new Button(0, 8, 66, 24, 'Go', () => go()));
        const caBtn = win.add(new Button(0, 8, 76, 24, 'CA Certs', () => showCas()));
        const view = win.add(new TextArea(8, 38, 600, 340, { readonly: true, bg: 0x0e131a, text: 'Enter an http:// or https:// URL and press Go.\n' }));
        const status = win.add(new Label(8, 0, 'Ready', { color: C.disabled, maxW: 580 }));

        function showCas() {
            const certs = loadCaBundle();
            view.setText(`CA Bundle: ${CA_BUNDLE_PATH} (${certs.length} trusted roots)\n\n` +
                certs.map((c, i) => `[${i + 1}] ${c.labels.slice(0, 4).join(' | ')}`).join('\n'));
            status.set(`${certs.length} CA certificates loaded`);
        }

        function go() {
            const url = urlBar.value.trim();
            if (!url) return;
            status.set(`Fetching ${url}...`);
            win.invalidate();
            try {
                const res = httpRequest(url, { followRedirects: true });
                const hdrs = Object.entries(res.headers).map(([k, v]) => `${k}: ${v}`).join('\n');
                view.setText(`HTTP ${res.status} ${res.statusText}\n${hdrs}\n\n${res.body}`);
                status.set(res.tls ? `TLS OK (${res.tls.trusted ? 'CA Trusted' : 'Untrusted'})` : `HTTP ${res.status}`);
                win.setTitle(`KiWeb - ${url}`);
            } catch (e) {
                view.setText(`Error fetching ${url}:\n${e.message}\n`);
                status.set(`Error: ${e.message}`);
            }
            win.invalidate();
        }

        win.layout = (cw, ch) => {
            const uw = Math.max(140, cw - 166);
            urlBar.move(8, 8, uw, 24);
            goBtn.move(14 + uw, 8, 60, 24);
            caBtn.move(78 + uw, 8, 78, 24);
            view.move(8, 38, cw - 16, ch - 72);
            status.move(8, ch - 26);
        };
        if (args.url) win.onOpen = go;
        return win;
    },
};
