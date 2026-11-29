// Network Explorer: inspect Kiwi <-> Host (10.0.2.2) link and copy files from tmphost/.
import * as sys from 'sys';
import drv from 'drv';
import { NetStack, parseIp, loadConfig, httpRequest } from 'net';
import { Window, ListView, Button, TextField, Label, TextArea, C } from 'gui';
import fmt from 'fmt';

const HOST_PORTS = [
    [80, 'HTTP'],
    [3000, 'Dev Server'],
    [5000, 'Python/Flask'],
    [8000, 'Host tmphost/'],
    [8080, 'HTTP Alt'],
    [9000, 'Host Share'],
];

export default {
    id: 'netexplorer', title: 'Network Explorer', icon: 'windows', single: true,
    create(desktop) {
        const win = new Window({ title: 'Network Explorer (Host <-> Kiwi)', icon: 'windows', x: 86, y: 44, w: 630, h: 438, minW: 500, minH: 320 });
        const hostField = win.add(new TextField(8, 8, 170, '10.0.2.2'));
        const portField = win.add(new TextField(184, 8, 56, '8000'));
        const pingBtn = win.add(new Button(0, 8, 82, 24, 'Ping Host', () => doPing()));
        const filesBtn = win.add(new Button(0, 8, 94, 24, 'Host Files', () => doHostFiles()));
        const scanBtn = win.add(new Button(0, 8, 86, 24, 'Scan Ports', () => doScan()));
        const copyBtn = win.add(new Button(0, 8, 100, 24, 'Copy to Kiwi', () => doCopySelected()));

        const list = win.add(new ListView(8, 38, 610, 156, {
            columns: [{ title: 'Item / Endpoint', w: 220 }, { title: 'Type / Role', w: 140 }, { title: 'Size / Status', w: 220 }],
            onActivate: (r) => {
                if (r.file) doCopyFile(r.file);
                else if (r.port) { portField.value = String(r.port); doHostFiles(); }
            },
        }));
        const log = win.add(new TextArea(8, 202, 610, 190, { readonly: true, bg: 0x0e131a, text: '' }));
        const dhcpBtn = win.add(new Button(8, 0, 102, 24, 'Renew DHCP', () => doDhcp()));
        const status = win.add(new Label(118, 0, '', { color: C.disabled, maxW: 490 }));

        function refreshInfo() {
            const cfg = loadConfig();
            const netUp = (() => { try { return drv.status('network').running; } catch { return false; } })();
            list.setRows([
                { icon: 'computer', cells: [cfg.ip, 'Kiwi Guest (net0)', netUp ? `Online (${cfg.mac})` : 'netd stopped'] },
                { icon: 'windows',  cells: [hostField.value.trim() || cfg.gw, 'Host / QEMU Gateway', 'Serves tmphost/ on port 8000'] },
                { icon: 'info',     cells: [cfg.dns, 'SLIRP DNS', 'Resolves host & internet names'] },
            ], false);
            status.set('Click "Host Files" to browse tmphost/ and copy files into Kiwi.');
            doHostFiles(true);
        }

        function doPing() {
            const target = hostField.value.trim() || '10.0.2.2';
            log.append(`Pinging ${target}...\n`);
            const net = new NetStack();
            try {
                const ip = parseIp(target);
                const r = net.ping(ip, 1, 1500);
                log.append(r ? `Reply from ${target}: bytes=${r.bytes} ttl=${r.ttl} time=${r.rtt}ms\n` : `Request timed out.\n`);
            } catch (e) { log.append(`Ping error: ${e.message}\n`); }
            finally { net.close(); }
            win.invalidate();
        }

        function doHostFiles(quiet = false) {
            const target = hostField.value.trim() || '10.0.2.2';
            const port = Number(portField.value.trim()) || 8000;
            const url = `http://${target}:${port}/?json=1`;
            try {
                const res = httpRequest(url, { timeoutMs: 1500 });
                const data = JSON.parse(res.body);
                const files = data.files || [];
                list.setRows(files.map(f => ({
                    icon: /\.exe$/i.test(f.name) ? 'run' : /\.bmp$/i.test(f.name) ? 'computer' : 'file',
                    file: f.name,
                    cells: [f.name, 'tmphost file', fmt.bytes(f.size)],
                })), false);
                if (list.rows.length) list.select(0);
                status.set(`Connected to host tmphost/ (${files.length} file(s)). Select & click "Copy to Kiwi".`);
                if (!quiet) log.append(`Listed ${files.length} file(s) from ${target}:${port}/tmphost/\n`);
            } catch (e) {
                if (!quiet) log.append(`Host Files error: ${e.message}\n`);
            }
            win.invalidate();
        }

        function doCopySelected() {
            const r = list.selectedRow;
            if (!r?.file) {
                log.append('Select a file from Host Files first.\n');
                win.invalidate();
                return;
            }
            doCopyFile(r.file);
        }

        function doCopyFile(name) {
            const target = hostField.value.trim() || '10.0.2.2';
            const port = Number(portField.value.trim()) || 8000;
            const url = `http://${target}:${port}/${encodeURIComponent(name)}`;
            log.append(`Copying ${name} from host...\n`);
            try {
                const res = httpRequest(url, { timeoutMs: 4000 });
                const destDir = /\.exe$/i.test(name) ? '/home/wine' : (desktop.user?.home || '/home');
                const dest = `${destDir}/${name}`;
                const bytes = Uint8Array.from(res.body, c => c.charCodeAt(0) & 0xFF);
                sys.writeFile(dest, bytes.buffer);
                log.append(`Saved ${dest} (${bytes.length} bytes)\n`);
                status.set(`Copied ${name} -> ${dest}`);
            } catch (e) {
                log.append(`Copy error: ${e.message}\n`);
            }
            win.invalidate();
        }

        function doScan() {
            const target = hostField.value.trim() || '10.0.2.2';
            log.append(`Scanning host ${target} ports...\n`);
            const rows = [];
            const net = new NetStack();
            try {
                for (const [port, name] of HOST_PORTS) {
                    let open = false;
                    try {
                        const s = net.tcpConnect(target, port, 350);
                        open = true;
                        s.close();
                    } catch {}
                    rows.push({ icon: open ? 'run' : 'file', port, cells: [`${target}:${port}`, name, open ? 'OPEN (reachable)' : 'closed'] });
                    log.append(`  ${target}:${port} (${name}) -> ${open ? 'OPEN' : 'closed'}\n`);
                }
            } finally { net.close(); }
            list.setRows(rows, false);
            win.invalidate();
        }

        function doDhcp() {
            const net = new NetStack();
            try {
                const cfg = net.dhcp();
                log.append(`DHCP leased ${cfg.ip} gw=${cfg.gw} dns=${cfg.dns}\n`);
                refreshInfo();
            } catch (e) { log.append(`DHCP error: ${e.message}\n`); }
            finally { net.close(); }
            win.invalidate();
        }

        win.layout = (cw, ch) => {
            const fw = Math.max(90, cw - 442);
            hostField.move(8, 8, fw, 24);
            portField.move(14 + fw, 8, 54, 24);
            pingBtn.move(74 + fw, 8, 82, 24);
            filesBtn.move(160 + fw, 8, 86, 24);
            scanBtn.move(250 + fw, 8, 84, 24);
            copyBtn.move(338 + fw, 8, 96, 24);
            list.move(8, 38, cw - 16, 154);
            log.move(8, 200, cw - 16, ch - 238);
            dhcpBtn.move(8, ch - 30);
            status.move(118, ch - 26);
        };
        win.onOpen = refreshInfo;
        return win;
    },
};
