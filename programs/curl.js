#!/bin/kjs
// curl - HTTP/HTTPS client using Kiwi's TCP/IPv4 stack and /etc/ssl/certs/ca-bundle.crt.
import * as sys from 'sys';
import { httpRequest } from 'net';

const argv = sys.argv.slice(1);
let method = 'GET', headOnly = false, verify = true, follow = false, verbose = false, outFile = '', body;
const headers = {};
let url = '';

for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '-I' || a === '--head') { headOnly = true; method = 'HEAD'; }
    else if (a === '-k' || a === '--insecure') verify = false;
    else if (a === '-L' || a === '--location') follow = true;
    else if (a === '-v' || a === '--verbose') verbose = true;
    else if (a === '-X' && i + 1 < argv.length) method = argv[++i];
    else if (a === '-d' && i + 1 < argv.length) { body = argv[++i]; if (method === 'GET') method = 'POST'; }
    else if (a === '-o' && i + 1 < argv.length) outFile = argv[++i];
    else if (a === '-H' && i + 1 < argv.length) {
        const h = argv[++i], ci = h.indexOf(':');
        if (ci > 0) headers[h.slice(0, ci).trim()] = h.slice(ci + 1).trim();
    } else if (!a.startsWith('-')) url = a;
}

if (!url) {
    sys.write(2, 'usage: curl [-I] [-k] [-L] [-v] [-X METHOD] [-H HDR] [-d DATA] [-o FILE] <url>\n');
    sys.exit(2);
}

try {
    const res = httpRequest(url, { method, headers, body, verify, followRedirects: follow });
    if (verbose || headOnly) {
        sys.write(1, `HTTP/1.1 ${res.status} ${res.statusText}\n`);
        for (const [k, v] of Object.entries(res.headers)) sys.write(1, `${k}: ${v}\n`);
        sys.write(1, '\n');
    }
    if (!headOnly && res.body) {
        if (outFile) sys.writeFile(outFile, res.body);
        else sys.write(1, res.body);
    }
} catch (e) {
    sys.write(2, `curl: ${e.message}\n`);
    sys.exit(1);
}
