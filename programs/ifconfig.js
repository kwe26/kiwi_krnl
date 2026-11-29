#!/bin/kjs
// ifconfig - configure or display IPv4 networking over /dev/net0.
import * as sys from 'sys';
import { NetStack, loadConfig, saveConfig } from 'net';

const args = sys.argv.slice(1);
if (args[0] === 'dhcp') {
    const net = new NetStack();
    try {
        const cfg = net.dhcp();
        sys.write(1, `DHCP leased: ip=${cfg.ip} mask=${cfg.mask} gw=${cfg.gw} dns=${cfg.dns}\n`);
    } finally { net.close(); }
} else if (args.length >= 2 && args[0] === 'set') {
    const cfg = loadConfig();
    cfg.ip = args[1];
    if (args[2]) cfg.mask = args[2];
    if (args[3]) cfg.gw = args[3];
    saveConfig(cfg);
    sys.write(1, `Updated /etc/net.conf: ip=${cfg.ip} mask=${cfg.mask} gw=${cfg.gw}\n`);
} else {
    const cfg = loadConfig();
    sys.write(1, `net0: mac=${cfg.mac} ip=${cfg.ip} mask=${cfg.mask} gw=${cfg.gw} dns=${cfg.dns}\n`);
}
