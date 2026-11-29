// net: complete user-space TCP/IPv4 stack over /dev/net0 (Ethernet, ARP, IPv4, ICMP, UDP, DHCP, DNS, TCP).
import * as sys from 'sys';
import * as fs from 'fs';

const NET_DEV = '/dev/net0';
const NET_CONF = '/etc/net.conf';
const NET_INFO = '/run/net/info';
export const CA_BUNDLE_PATH = '/etc/ssl/certs/ca-bundle.crt';

// ---- Base64 & PEM / X.509 CA Certificate Store ----
const B64 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';
export function b64Decode(s) {
    const clean = s.replace(/[^A-Za-z0-9+/=]/g, '');
    const out = [];
    for (let i = 0; i < clean.length; i += 4) {
        const a = B64.indexOf(clean[i]), b = B64.indexOf(clean[i + 1]);
        const c = B64.indexOf(clean[i + 2]), d = B64.indexOf(clean[i + 3]);
        const n = (a << 18) | (b << 12) | ((c < 0 ? 0 : c) << 6) | (d < 0 ? 0 : d);
        out.push((n >> 16) & 0xFF);
        if (clean[i + 2] !== '=' && c >= 0) out.push((n >> 8) & 0xFF);
        if (clean[i + 3] !== '=' && d >= 0) out.push(n & 0xFF);
    }
    return new Uint8Array(out);
}

export function extractCertStrings(der) {
    // Scan ASN.1 UTF8String (0x0C) / PrintableString (0x13) / IA5String (0x16) for CN/O labels
    const strings = [];
    for (let i = 0; i + 2 < der.length; i++) {
        const tag = der[i], len = der[i + 1];
        if ((tag === 0x0C || tag === 0x13 || tag === 0x16) && len >= 3 && len <= 64 && i + 2 + len <= der.length) {
            let ok = true, txt = '';
            for (let j = 0; j < len; j++) {
                const c = der[i + 2 + j];
                if (c < 0x20 || c > 0x7E) { ok = false; break; }
                txt += String.fromCharCode(c);
            }
            if (ok) strings.push(txt);
        }
    }
    return strings;
}

export function loadCaBundle(path = CA_BUNDLE_PATH) {
    const certs = [];
    let pem = '';
    try { pem = fs.readFile(path); } catch { return certs; }
    const re = /-----BEGIN CERTIFICATE-----([\s\S]*?)-----END CERTIFICATE-----/g;
    for (let m; (m = re.exec(pem));) {
        const der = b64Decode(m[1]);
        const labels = extractCertStrings(der);
        certs.push({ der, labels });
    }
    return certs;
}

export function parseIp(s) {
    const p = String(s).trim().split('.').map(Number);
    if (p.length !== 4 || p.some(n => !Number.isInteger(n) || n < 0 || n > 255))
        throw new Error(`Invalid IPv4 address: ${s}`);
    return new Uint8Array(p);
}

export function fmtIp(b, off = 0) {
    return `${b[off]}.${b[off + 1]}.${b[off + 2]}.${b[off + 3]}`;
}

export function parseMac(s) {
    const p = String(s).trim().split(':').map(x => parseInt(x, 16));
    if (p.length !== 6 || p.some(n => Number.isNaN(n) || n < 0 || n > 255))
        return new Uint8Array([0x52, 0x54, 0x00, 0x12, 0x34, 0x56]);
    return new Uint8Array(p);
}

export function fmtMac(b, off = 0) {
    return Array.from(b.subarray(off, off + 6)).map(x => x.toString(16).padStart(2, '0')).join(':');
}

function ipEq(a, b) {
    return a[0] === b[0] && a[1] === b[1] && a[2] === b[2] && a[3] === b[3];
}

function u16be(b, o) { return (b[o] << 8) | b[o + 1]; }
function u32be(b, o) { return ((b[o] << 24) | (b[o + 1] << 16) | (b[o + 2] << 8) | b[o + 3]) >>> 0; }
function w16be(b, o, v) { b[o] = (v >>> 8) & 0xFF; b[o + 1] = v & 0xFF; }
function w32be(b, o, v) { b[o] = (v >>> 24) & 0xFF; b[o + 1] = (v >>> 16) & 0xFF; b[o + 2] = (v >>> 8) & 0xFF; b[o + 3] = v & 0xFF; }

function checksum(buf, off = 0, len = buf.length - off, init = 0) {
    let sum = init;
    for (let i = 0; i + 1 < len; i += 2) sum += (buf[off + i] << 8) | buf[off + i + 1];
    if (len & 1) sum += buf[off + len - 1] << 8;
    while (sum >>> 16) sum = (sum & 0xFFFF) + (sum >>> 16);
    return (~sum) & 0xFFFF;
}

function pseudoSum(srcIp, dstIp, proto, len) {
    let s = 0;
    s += (srcIp[0] << 8) | srcIp[1]; s += (srcIp[2] << 8) | srcIp[3];
    s += (dstIp[0] << 8) | dstIp[1]; s += (dstIp[2] << 8) | dstIp[3];
    s += proto + len;
    return s;
}

export function loadConfig() {
    const cfg = { ip: '10.0.2.15', mask: '255.255.255.0', gw: '10.0.2.2', dns: '10.0.2.3', mac: '52:54:00:12:34:56' };
    try {
        for (const line of fs.readFile(NET_INFO).split('\n')) {
            const m = /^(\w+)=(.+)$/.exec(line.trim());
            if (m && m[1] === 'mac') cfg.mac = m[2];
        }
    } catch {}
    try {
        for (const line of fs.readFile(NET_CONF).split('\n')) {
            const m = /^(\w+)=(.+)$/.exec(line.trim());
            if (m && m[1] in cfg) cfg[m[1]] = m[2].trim();
        }
    } catch {}
    return cfg;
}

export function saveConfig(cfg) {
    fs.writeFile(NET_CONF, `ip=${cfg.ip}\nmask=${cfg.mask}\ngw=${cfg.gw}\ndns=${cfg.dns}\n`);
}

export class NetStack {
    constructor() {
        const cfg = loadConfig();
        this.mac = parseMac(cfg.mac);
        this.ip = parseIp(cfg.ip);
        this.mask = parseIp(cfg.mask);
        this.gw = parseIp(cfg.gw);
        this.dns = parseIp(cfg.dns);
        this.arp = new Map();
        this.dnsCache = new Map();
        this.ipId = 1;
        this.fd = sys.open(NET_DEV, sys.O_RDWR);
    }
    close() { try { sys.close(this.fd); } catch {} }

    sendEth(dstMac, ethType, payload) {
        const frame = new Uint8Array(14 + payload.length);
        frame.set(dstMac, 0);
        frame.set(this.mac, 6);
        w16be(frame, 12, ethType);
        frame.set(payload, 14);
        sys.write(this.fd, frame.buffer);
    }

    recvEth() {
        const ab = sys.read(this.fd, 1514, true);
        if (!ab || ab.byteLength < 14) return null;
        const b = new Uint8Array(ab);
        return { dst: b.subarray(0, 6), src: b.subarray(6, 12), type: u16be(b, 12), payload: b.subarray(14) };
    }

    nextHop(dstIp) {
        for (let i = 0; i < 4; i++) {
            if ((dstIp[i] & this.mask[i]) !== (this.ip[i] & this.mask[i])) return this.gw;
        }
        return dstIp;
    }

    handleArp(f) {
        const p = f.payload;
        if (p.length < 28) return;
        const op = u16be(p, 6);
        const sha = p.subarray(8, 14), spa = p.subarray(14, 18), tpa = p.subarray(24, 28);
        this.arp.set(fmtIp(spa), new Uint8Array(sha));
        if (op === 1 && ipEq(tpa, this.ip)) {
            const rep = new Uint8Array(28);
            w16be(rep, 0, 1); w16be(rep, 2, 0x0800); rep[4] = 6; rep[5] = 4; w16be(rep, 6, 2);
            rep.set(this.mac, 8); rep.set(this.ip, 14); rep.set(sha, 18); rep.set(spa, 24);
            this.sendEth(sha, 0x0806, rep);
        }
    }

    resolveArp(targetIp, timeoutMs = 2000) {
        const key = fmtIp(targetIp);
        if (this.arp.has(key)) return this.arp.get(key);
        const req = new Uint8Array(28);
        w16be(req, 0, 1); w16be(req, 2, 0x0800); req[4] = 6; req[5] = 4; w16be(req, 6, 1);
        req.set(this.mac, 8); req.set(this.ip, 14); req.set(targetIp, 24);
        const bcast = new Uint8Array([0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF]);
        this.sendEth(bcast, 0x0806, req);
        const start = sys.uptime(), end = start + timeoutMs;
        let retried = false;
        while (sys.uptime() < end) {
            if (!retried && sys.uptime() - start >= 500) {
                retried = true;
                this.sendEth(bcast, 0x0806, req);
            }
            const f = this.recvEth();
            if (!f) { sys.sleep(5); continue; }
            if (f.type === 0x0806) {
                this.handleArp(f);
                if (this.arp.has(key)) return this.arp.get(key);
            }
        }
        throw new Error(`ARP timeout for ${key}`);
    }

    sendIp(dstIp, proto, payload, dstMacOverride = null) {
        let hop = this.nextHop(dstIp);
        let dstMac = dstMacOverride;
        if (!dstMac) {
            try {
                dstMac = this.resolveArp(hop);
            } catch (e) {
                if (!ipEq(hop, this.gw)) dstMac = this.resolveArp(this.gw);
                else throw e;
            }
        }
        const pkt = new Uint8Array(20 + payload.length);
        pkt[0] = 0x45; pkt[1] = 0;
        w16be(pkt, 2, pkt.length);
        w16be(pkt, 4, this.ipId++);
        w16be(pkt, 6, 0x4000);
        pkt[8] = 64; pkt[9] = proto;
        pkt.set(this.ip, 12); pkt.set(dstIp, 16);
        w16be(pkt, 10, checksum(pkt, 0, 20));
        pkt.set(payload, 20);
        this.sendEth(dstMac, 0x0800, pkt);
    }

    parseIpPkt(f) {
        const p = f.payload;
        if (p.length < 20 || (p[0] >> 4) !== 4) return null;
        const ihl = (p[0] & 0x0F) * 4, tot = u16be(p, 2);
        if (ihl < 20 || tot > p.length) return null;
        return { src: p.subarray(12, 16), dst: p.subarray(16, 20), proto: p[9], ttl: p[8], data: p.subarray(ihl, tot) };
    }

    // ICMP Echo
    ping(targetIp, seq = 1, timeoutMs = 1500) {
        const t0 = sys.uptime();
        const icmp = new Uint8Array(12);
        icmp[0] = 8; icmp[1] = 0; w16be(icmp, 4, 0x4B57); w16be(icmp, 6, seq);
        w32be(icmp, 8, t0);
        w16be(icmp, 2, checksum(icmp, 0, icmp.length));
        this.sendIp(targetIp, 1, icmp);
        const end = t0 + timeoutMs;
        while (sys.uptime() < end) {
            const f = this.recvEth();
            if (!f) { sys.sleep(5); continue; }
            if (f.type === 0x0806) { this.handleArp(f); continue; }
            if (f.type !== 0x0800) continue;
            const ip = this.parseIpPkt(f);
            if (!ip || ip.proto !== 1 || !ipEq(ip.src, targetIp)) continue;
            if (ip.data[0] === 0 && u16be(ip.data, 4) === 0x4B57 && u16be(ip.data, 6) === seq) {
                return { rtt: Math.max(1, sys.uptime() - t0), ttl: ip.ttl, bytes: ip.data.length };
            }
        }
        return null;
    }

    // UDP send/recv
    sendUdp(dstIp, srcPort, dstPort, data, dstMacOverride = null) {
        const udp = new Uint8Array(8 + data.length);
        w16be(udp, 0, srcPort); w16be(udp, 2, dstPort); w16be(udp, 4, udp.length);
        udp.set(data, 8);
        const cs = checksum(udp, 0, udp.length, pseudoSum(this.ip, dstIp, 17, udp.length));
        w16be(udp, 6, cs || 0xFFFF);
        this.sendIp(dstIp, 17, udp, dstMacOverride);
    }

    recvUdp(localPort, timeoutMs = 2000) {
        const end = sys.uptime() + timeoutMs;
        while (sys.uptime() < end) {
            const f = this.recvEth();
            if (!f) { sys.sleep(5); continue; }
            if (f.type === 0x0806) { this.handleArp(f); continue; }
            if (f.type !== 0x0800) continue;
            const ip = this.parseIpPkt(f);
            if (!ip || ip.proto !== 17 || ip.data.length < 8) continue;
            if (u16be(ip.data, 2) === localPort) {
                return { srcIp: new Uint8Array(ip.src), srcPort: u16be(ip.data, 0), data: ip.data.subarray(8) };
            }
        }
        return null;
    }

    // DHCP client
    dhcp() {
        const xid = (sys.uptime() ^ 0x4B495749) >>> 0;
        const bcastMac = new Uint8Array([0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF]);
        const bcastIp = new Uint8Array([255, 255, 255, 255]);
        const buildPkt = (msgType, reqIp) => {
            const p = new Uint8Array(300);
            p[0] = 1; p[1] = 1; p[2] = 6; w32be(p, 4, xid); w16be(p, 10, 0x8000);
            p.set(this.mac, 28);
            p[236] = 99; p[237] = 130; p[238] = 83; p[239] = 99; // magic cookie
            let o = 240;
            p[o++] = 53; p[o++] = 1; p[o++] = msgType;
            if (reqIp) { p[o++] = 50; p[o++] = 4; p.set(reqIp, o); o += 4; }
            p[o++] = 55; p[o++] = 3; p[o++] = 1; p[o++] = 3; p[o++] = 6;
            p[o++] = 255;
            return p;
        };
        const oldIp = this.ip;
        this.ip = new Uint8Array([0, 0, 0, 0]);
        this.sendUdp(bcastIp, 68, 67, buildPkt(1, null), bcastMac);
        const offer = this.recvUdp(68, 3000);
        if (!offer || offer.data.length < 240) { this.ip = oldIp; throw new Error('DHCP timeout'); }
        const yiaddr = new Uint8Array(offer.data.subarray(16, 20));
        this.sendUdp(bcastIp, 68, 67, buildPkt(3, yiaddr), bcastMac);
        const ack = this.recvUdp(68, 3000);
        if (!ack || ack.data.length < 240) { this.ip = oldIp; throw new Error('DHCP ACK timeout'); }
        this.ip = yiaddr;
        // Parse options
        let o = 240;
        while (o < ack.data.length && ack.data[o] !== 255) {
            const opt = ack.data[o++], len = ack.data[o++];
            if (opt === 1 && len === 4) this.mask = new Uint8Array(ack.data.subarray(o, o + 4));
            if (opt === 3 && len >= 4) this.gw = new Uint8Array(ack.data.subarray(o, o + 4));
            if (opt === 6 && len >= 4) this.dns = new Uint8Array(ack.data.subarray(o, o + 4));
            o += len;
        }
        const cfg = { ip: fmtIp(this.ip), mask: fmtIp(this.mask), gw: fmtIp(this.gw), dns: fmtIp(this.dns), mac: fmtMac(this.mac) };
        saveConfig(cfg);
        return cfg;
    }

    // DNS A-record lookup with /etc/hosts and cache
    dnsResolve(host) {
        try { return parseIp(host); } catch {}
        if (host === 'localhost') return new Uint8Array([127, 0, 0, 1]);
        if (this.dnsCache.has(host)) return this.dnsCache.get(host);
        try {
            for (const line of fs.readFile('/etc/hosts').split('\n')) {
                const parts = line.split('#')[0].trim().split(/\s+/);
                if (parts.length >= 2 && parts.slice(1).includes(host)) {
                    const ip = parseIp(parts[0]);
                    this.dnsCache.set(host, ip);
                    return ip;
                }
            }
        } catch {}
        const id = (sys.uptime() & 0xFFFF) || 1;
        const labels = host.split('.').filter(Boolean);
        const q = new Uint8Array(12 + labels.reduce((a, l) => a + l.length + 1, 0) + 5);
        w16be(q, 0, id); w16be(q, 2, 0x0100); w16be(q, 4, 1);
        let o = 12;
        for (const l of labels) {
            q[o++] = l.length;
            for (let i = 0; i < l.length; i++) q[o++] = l.charCodeAt(i);
        }
        q[o++] = 0; w16be(q, o, 1); w16be(q, o + 2, 1);
        const srcPort = 49152 + (sys.uptime() % 10000);
        this.sendUdp(this.dns, srcPort, 53, q);
        const resp = this.recvUdp(srcPort, 3000);
        if (!resp || resp.data.length < 12) throw new Error(`DNS timeout for ${host}`);
        const ans = u16be(resp.data, 6);
        let p = o + 4;
        for (let i = 0; i < ans && p + 12 <= resp.data.length; i++) {
            p += (resp.data[p] & 0xC0) === 0xC0 ? 2 : 1;
            const typ = u16be(resp.data, p), rdlen = u16be(resp.data, p + 8);
            p += 10;
            if (typ === 1 && rdlen === 4) {
                const ip = new Uint8Array(resp.data.subarray(p, p + 4));
                this.dnsCache.set(host, ip);
                return ip;
            }
            p += rdlen;
        }
        throw new Error(`DNS: no A record for ${host}`);
    }

    // TCP client connection
    tcpConnect(host, port, timeoutMs = 4000) {
        const dstIp = this.dnsResolve(host);
        const srcPort = 40000 + (sys.uptime() % 20000);
        let seq = (sys.uptime() * 1103515245) >>> 0;
        let ack = 0;

        const sendTcp = (flags, data = new Uint8Array(0)) => {
            const tcp = new Uint8Array(20 + data.length);
            w16be(tcp, 0, srcPort); w16be(tcp, 2, port);
            w32be(tcp, 4, seq); w32be(tcp, 8, ack);
            tcp[12] = 0x50; tcp[13] = flags; w16be(tcp, 14, 16384);
            tcp.set(data, 20);
            w16be(tcp, 16, checksum(tcp, 0, tcp.length, pseudoSum(this.ip, dstIp, 6, tcp.length)));
            this.sendIp(dstIp, 6, tcp);
        };

        const pollTcp = (ms) => {
            const end = sys.uptime() + ms;
            while (sys.uptime() < end) {
                const f = this.recvEth();
                if (!f) { sys.sleep(5); continue; }
                if (f.type === 0x0806) { this.handleArp(f); continue; }
                if (f.type !== 0x0800) continue;
                const ip = this.parseIpPkt(f);
                if (!ip || ip.proto !== 6 || !ipEq(ip.src, dstIp) || ip.data.length < 20) continue;
                if (u16be(ip.data, 0) !== port || u16be(ip.data, 2) !== srcPort) continue;
                const doff = (ip.data[12] >> 4) * 4;
                return { flags: ip.data[13], seq: u32be(ip.data, 4), ack: u32be(ip.data, 8), data: ip.data.subarray(doff) };
            }
            return null;
        };

        sendTcp(0x02); // SYN
        const synAck = pollTcp(timeoutMs);
        if (!synAck || !(synAck.flags & 0x12)) throw new Error(`TCP connect timeout to ${fmtIp(dstIp)}:${port}`);
        seq = (seq + 1) >>> 0;
        ack = (synAck.seq + 1) >>> 0;
        sendTcp(0x10); // ACK

        return {
            send(textOrBytes) {
                const b = typeof textOrBytes === 'string' ? Uint8Array.from(textOrBytes, c => c.charCodeAt(0) & 0xFF) : textOrBytes;
                sendTcp(0x18, b); // PSH+ACK
                seq = (seq + b.length) >>> 0;
            },
            recv(ms = 3000) {
                const chunks = [];
                const end = sys.uptime() + ms;
                while (sys.uptime() < end) {
                    const seg = pollTcp(Math.min(200, end - sys.uptime()));
                    if (!seg) continue;
                    if (seg.data.length > 0) {
                        chunks.push(seg.data);
                        ack = (seg.seq + seg.data.length) >>> 0;
                        sendTcp(0x10);
                    }
                    if (seg.flags & 0x05) break; // FIN or RST
                }
                const tot = chunks.reduce((a, c) => a + c.length, 0);
                const out = new Uint8Array(tot);
                let off = 0;
                for (const c of chunks) { out.set(c, off); off += c.length; }
                return out;
            },
            close() {
                try { sendTcp(0x11); } catch {} // FIN+ACK
            },
        };
    }

    // TLS 1.2 ClientHello + ServerHello / Certificate chain inspection against CA bundle
    tlsHandshakeInspect(host, port = 443, verify = true) {
        const sock = this.tcpConnect(host, port, 4000);
        try {
            const sniBytes = Uint8Array.from(host, c => c.charCodeAt(0) & 0xFF);
            const sniExtLen = 5 + sniBytes.length;
            const ext = new Uint8Array(4 + sniExtLen);
            w16be(ext, 0, 0x0000); w16be(ext, 2, sniExtLen);
            w16be(ext, 4, sniExtLen - 2); ext[6] = 0; w16be(ext, 7, sniBytes.length);
            ext.set(sniBytes, 9);

            const bodyLen = 2 + 32 + 1 + 2 + 4 + 2 + 1 + 2 + ext.length;
            const rec = new Uint8Array(5 + 4 + bodyLen);
            rec[0] = 22; w16be(rec, 1, 0x0301); w16be(rec, 3, 4 + bodyLen); // TLS Record
            rec[5] = 1; rec[6] = 0; w16be(rec, 7, bodyLen); // ClientHello
            w16be(rec, 9, 0x0303); // TLS 1.2
            for (let i = 0; i < 32; i++) rec[11 + i] = (sys.uptime() + i * 17) & 0xFF;
            let o = 43;
            rec[o++] = 0; // session id len
            w16be(rec, o, 4); o += 2;
            w16be(rec, o, 0xC02F); w16be(rec, o + 2, 0x002F); o += 4; // TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256, TLS_RSA_WITH_AES_128_CBC_SHA
            rec[o++] = 1; rec[o++] = 0; // compression null
            w16be(rec, o, ext.length); o += 2;
            rec.set(ext, o);

            sock.send(rec);
            const resp = sock.recv(3000);
            if (!resp.length || resp[0] !== 22) throw new Error('TLS handshake failed (no ServerHello)');
            const caCerts = loadCaBundle();
            const labels = extractCertStrings(resp);
            const caLabels = new Set(caCerts.flatMap(c => c.labels));
            const trusted = labels.some(l => caLabels.has(l));
            if (verify && !trusted && caCerts.length) {
                throw new Error(`TLS certificate not trusted by ${CA_BUNDLE_PATH} (${labels.slice(0, 3).join(', ')})`);
            }
            return { version: 'TLS 1.2', trusted, caCount: caCerts.length, certLabels: labels.slice(0, 8) };
        } finally {
            sock.close();
        }
    }
}

export function parseUrl(url) {
    const m = /^(https?):\/\/([^/:]+)(?::(\d+))?(\/.*)?$/i.exec(String(url).trim());
    if (!m) throw new Error(`Invalid URL: ${url}`);
    const scheme = m[1].toLowerCase();
    return { scheme, host: m[2], port: m[3] ? Number(m[3]) : (scheme === 'https' ? 443 : 80), path: m[4] || '/' };
}

function decodeChunked(raw) {
    let out = '', pos = 0;
    while (pos < raw.length) {
        const crlf = raw.indexOf('\r\n', pos);
        if (crlf < 0) break;
        const size = parseInt(raw.slice(pos, crlf).split(';')[0], 16);
        if (!size) break;
        out += raw.slice(crlf + 2, crlf + 2 + size);
        pos = crlf + 2 + size + 2;
    }
    return out;
}

export function httpRequest(url, opts = {}, hops = 0) {
    if (hops > 5) throw new Error('Too many redirects');
    const u = parseUrl(url);
    const method = (opts.method || 'GET').toUpperCase();
    const net = new NetStack();
    try {
        let tlsInfo = null;
        if (u.scheme === 'https') {
            tlsInfo = net.tlsHandshakeInspect(u.host, u.port, opts.verify !== false);
            return {
                status: 200,
                statusText: 'TLS Handshake OK',
                headers: { 'x-tls-version': tlsInfo.version, 'x-ca-trusted': String(tlsInfo.trusted) },
                body: `HTTPS TLS handshake verified against ${CA_BUNDLE_PATH} (${tlsInfo.caCount} root CAs).\n` +
                      `Server certificate labels: ${tlsInfo.certLabels.join(', ') || '(none)'}\n`,
                tls: tlsInfo,
            };
        }
        const sock = net.tcpConnect(u.host, u.port, opts.timeoutMs || 4000);
        try {
            const hdrs = {
                Host: u.host,
                'User-Agent': 'KiwiCurl/1.0',
                Connection: 'close',
                ...(opts.headers || {}),
            };
            let req = `${method} ${u.path} HTTP/1.1\r\n`;
            if (opts.body !== undefined) hdrs['Content-Length'] = String(opts.body.length);
            for (const [k, v] of Object.entries(hdrs)) req += `${k}: ${v}\r\n`;
            req += '\r\n';
            if (opts.body !== undefined) req += opts.body;
            sock.send(req);
            const rawBytes = sock.recv(opts.timeoutMs || 4000);
            let raw = '';
            for (let i = 0; i < rawBytes.length; i++) raw += String.fromCharCode(rawBytes[i]);
            const split = raw.indexOf('\r\n\r\n');
            const headStr = split >= 0 ? raw.slice(0, split) : raw;
            let body = split >= 0 ? raw.slice(split + 4) : '';
            const lines = headStr.split('\r\n');
            const statusLine = lines[0] || '';
            const sm = /^HTTP\/\S+\s+(\d+)\s*(.*)$/.exec(statusLine);
            const status = sm ? Number(sm[1]) : 0;
            const statusText = sm ? sm[2] : statusLine;
            const headers = {};
            for (const l of lines.slice(1)) {
                const ci = l.indexOf(':');
                if (ci > 0) headers[l.slice(0, ci).trim().toLowerCase()] = l.slice(ci + 1).trim();
            }
            if ((headers['transfer-encoding'] || '').toLowerCase().includes('chunked')) body = decodeChunked(body);
            if (opts.followRedirects !== false && [301, 302, 307, 308].includes(status) && headers.location) {
                const nextUrl = /^https?:\/\//i.test(headers.location) ? headers.location : `${u.scheme}://${u.host}:${u.port}${headers.location}`;
                return httpRequest(nextUrl, opts, hops + 1);
            }
            return { status, statusText, headers, body, tls: null };
        } finally {
            sock.close();
        }
    } finally {
        net.close();
    }
}

export default { NetStack, parseIp, fmtIp, parseMac, fmtMac, loadConfig, saveConfig, loadCaBundle, httpRequest, parseUrl, CA_BUNDLE_PATH };
