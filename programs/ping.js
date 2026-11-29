#!/bin/kjs
// ping - send ICMPv4 echo requests over /dev/net0.
import * as sys from 'sys';
import { NetStack, fmtIp } from 'net';

const host = sys.argv[1];
if (!host) {
    sys.write(2, 'usage: ping <host|ip> [count]\n');
    sys.exit(2);
}
const count = Number(sys.argv[2]) || 4;
const net = new NetStack();
try {
    const ip = net.dnsResolve(host);
    sys.write(1, `PING ${host} (${fmtIp(ip)}): 12 data bytes\n`);
    for (let i = 1; i <= count; i++) {
        const r = net.ping(ip, i, 1500);
        if (r) sys.write(1, `${r.bytes} bytes from ${fmtIp(ip)}: icmp_seq=${i} ttl=${r.ttl} time=${r.rtt} ms\n`);
        else sys.write(1, `Request timeout for icmp_seq ${i}\n`);
        if (i < count) sys.sleep(500);
    }
} finally {
    net.close();
}
