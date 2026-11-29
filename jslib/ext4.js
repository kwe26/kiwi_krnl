// ext4: complete read/write ext2/ext3/ext4 filesystem driver bundled with compat.
// Supports ATA PIO drives (0x1F0/0x170) and .ext4/.img disk image files.
// Requires the `compat` driver to be running.
import * as sys from 'sys';
import * as kernel from 'kernel';
import drv from 'drv';

const EXT4_SUPER_OFF = 1024;
const EXT4_MAGIC = 0xEF53;
const EXT4_EXT_MAGIC = 0xF30A;
const EXT4_EXTENTS_FL = 0x00080000;

export function compatActive() {
    try { return drv.status('compat').running; } catch { return false; }
}

function ensureCompat() {
    if (!compatActive())
        throw new Error('compat driver is stopped (start compat to access ext4 drives)');
}

function toBytes(data) {
    if (data instanceof Uint8Array) return data;
    if (data instanceof ArrayBuffer) return new Uint8Array(data);
    const s = String(data);
    const out = new Uint8Array(s.length);
    for (let i = 0; i < s.length; i++) out[i] = s.charCodeAt(i) & 0xFF;
    return out;
}

// ---- Block device backends ----
export class FileBlockDev {
    constructor(path, name) {
        this.path = path;
        this.name = name || path.split('/').pop();
        this.kind = 'image';
        const st = sys.stat(path);
        this.size = st ? st.size : 0;
    }
    readBytes(offset, length) {
        const fd = sys.open(this.path, sys.O_RDONLY);
        try {
            sys.seek(fd, offset, sys.SEEK_SET);
            const out = new Uint8Array(length);
            let pos = 0;
            while (pos < length) {
                const chunk = sys.read(fd, Math.min(4096, length - pos), true);
                if (!chunk || chunk.byteLength === 0) break;
                out.set(new Uint8Array(chunk), pos);
                pos += chunk.byteLength;
            }
            return out;
        } finally {
            sys.close(fd);
        }
    }
    writeBytes(offset, data) {
        const bytes = toBytes(data);
        const fd = sys.open(this.path, sys.O_RDWR | sys.O_CREAT);
        try {
            sys.seek(fd, offset, sys.SEEK_SET);
            let pos = 0;
            while (pos < bytes.length) {
                const n = Math.min(4096, bytes.length - pos);
                const slice = bytes.slice(pos, pos + n);
                sys.write(fd, slice.buffer);
                pos += n;
            }
            if (offset + bytes.length > this.size) this.size = offset + bytes.length;
        } finally {
            sys.close(fd);
        }
    }
}

export class AtaBlockDev {
    constructor(base, ctrl, slave, name, sectors, model) {
        this.base = base;
        this.ctrl = ctrl;
        this.slave = slave;
        this.name = name;
        this.kind = 'ata';
        this.sectors = sectors;
        this.size = sectors * 512;
        this.model = model;
    }
    waitReady(drq = false) {
        for (let i = 0; i < 100000; i++) {
            const st = kernel.inb(this.base + 7);
            if (st & 0x01) throw new Error('ATA device error');
            if (!(st & 0x80) && (!drq || (st & 0x08))) return;
        }
        throw new Error('ATA timeout');
    }
    readSector(lba, out, outOff) {
        const b = this.base;
        this.waitReady(false);
        kernel.outb(b + 6, (this.slave ? 0xF0 : 0xE0) | ((lba >>> 24) & 0x0F));
        kernel.outb(b + 2, 1);
        kernel.outb(b + 3, lba & 0xFF);
        kernel.outb(b + 4, (lba >>> 8) & 0xFF);
        kernel.outb(b + 5, (lba >>> 16) & 0xFF);
        kernel.outb(b + 7, 0x20); // READ SECTORS
        this.waitReady(true);
        for (let w = 0; w < 256; w++) {
            const word = kernel.inw(b);
            out[outOff + w * 2] = word & 0xFF;
            out[outOff + w * 2 + 1] = (word >>> 8) & 0xFF;
        }
    }
    writeSector(lba, data, dataOff) {
        const b = this.base;
        this.waitReady(false);
        kernel.outb(b + 6, (this.slave ? 0xF0 : 0xE0) | ((lba >>> 24) & 0x0F));
        kernel.outb(b + 2, 1);
        kernel.outb(b + 3, lba & 0xFF);
        kernel.outb(b + 4, (lba >>> 8) & 0xFF);
        kernel.outb(b + 5, (lba >>> 16) & 0xFF);
        kernel.outb(b + 7, 0x30); // WRITE SECTORS
        this.waitReady(true);
        for (let w = 0; w < 256; w++) {
            const lo = data[dataOff + w * 2] || 0;
            const hi = data[dataOff + w * 2 + 1] || 0;
            kernel.outw(b, lo | (hi << 8));
        }
        this.waitReady(false);
        kernel.outb(b + 7, 0xE7); // CACHE FLUSH
        this.waitReady(false);
    }
    readBytes(offset, length) {
        const startSec = Math.floor(offset / 512);
        const endSec = Math.floor((offset + length - 1) / 512);
        const count = endSec - startSec + 1;
        const tmp = new Uint8Array(count * 512);
        for (let i = 0; i < count; i++) this.readSector(startSec + i, tmp, i * 512);
        const skip = offset - startSec * 512;
        return tmp.slice(skip, skip + length);
    }
    writeBytes(offset, data) {
        const bytes = toBytes(data);
        if (!bytes.length) return;
        const startSec = Math.floor(offset / 512);
        const endSec = Math.floor((offset + bytes.length - 1) / 512);
        const count = endSec - startSec + 1;
        const tmp = new Uint8Array(count * 512);
        const skip = offset - startSec * 512;
        if (skip !== 0 || (skip + bytes.length) % 512 !== 0) {
            this.readSector(startSec, tmp, 0);
            if (count > 1) this.readSector(endSec, tmp, (count - 1) * 512);
        }
        tmp.set(bytes, skip);
        for (let i = 0; i < count; i++) this.writeSector(startSec + i, tmp, i * 512);
    }
}

function probeAtaBus(base, ctrl, slave, name) {
    try {
        kernel.outb(base + 6, slave ? 0xB0 : 0xA0);
        for (let i = 0; i < 4; i++) kernel.inb(ctrl);
        const st0 = kernel.inb(base + 7);
        if (st0 === 0xFF || st0 === 0x00) return null;
        kernel.outb(base + 2, 0); kernel.outb(base + 3, 0);
        kernel.outb(base + 4, 0); kernel.outb(base + 5, 0);
        kernel.outb(base + 7, 0xEC);
        const st = kernel.inb(base + 7);
        if (st === 0 || st === 0xFF) return null;
        for (let i = 0; i < 50000; i++) {
            const s = kernel.inb(base + 7);
            if (s & 0x01) return null;
            if (!(s & 0x80) && (s & 0x08)) break;
            if (i === 49999) return null;
        }
        const id = new Uint16Array(256);
        for (let i = 0; i < 256; i++) id[i] = kernel.inw(base);
        const sectors = (id[61] << 16) | id[60];
        if (!sectors) return null;
        let model = '';
        for (let i = 27; i < 47; i++) model += String.fromCharCode(id[i] >> 8, id[i] & 0xFF);
        return new AtaBlockDev(base, ctrl, slave, name, sectors, model.trim());
    } catch { return null; }
}

export function listDrives() {
    ensureCompat();
    const drives = [];
    for (const [b, c, s, n] of [[0x1F0, 0x3F6, 0, 'hda'], [0x1F0, 0x3F6, 1, 'hdb'], [0x170, 0x376, 0, 'hdc'], [0x170, 0x376, 1, 'hdd']]) {
        const d = probeAtaBus(b, c, s, n);
        if (d) drives.push(d);
    }
    for (const dir of ['/mnt', '/home', '/tmp']) {
        try {
            for (const e of sys.readdir(dir)) {
                if (e.type === 'file' && /\.(ext[234]|img)$/i.test(e.name))
                    drives.push(new FileBlockDev(`${dir}/${e.name}`, e.name));
            }
        } catch {}
    }
    return drives;
}

// ---- Byte helpers ----
function u16(b, o) { return b[o] | (b[o + 1] << 8); }
function u32(b, o) { return (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0; }
function w16(b, o, v) { b[o] = v & 0xFF; b[o + 1] = (v >>> 8) & 0xFF; }
function w32(b, o, v) { b[o] = v & 0xFF; b[o + 1] = (v >>> 8) & 0xFF; b[o + 2] = (v >>> 16) & 0xFF; b[o + 3] = (v >>> 24) & 0xFF; }
function str(b, o, max) { let s = ''; for (let i = 0; i < max && b[o + i]; i++) s += String.fromCharCode(b[o + i]); return s; }
function splitPath(p) {
    const parts = p.split('/').filter(Boolean);
    const name = parts.pop();
    return { parent: '/' + parts.join('/'), name };
}

// Format a block device as ext2/ext4 (1024-byte blocks)
export function mkfs(dev, label = 'KiwiOS', sizeBytes = 0) {
    ensureCompat();
    const totalBytes = sizeBytes || dev.size || 2 * 1024 * 1024;
    const bs = 1024;
    const blocksCount = Math.min(8000, Math.floor(totalBytes / bs));
    const inodesCount = Math.max(128, Math.floor(blocksCount / 4));
    const inodeSize = 128;
    const itableBlocks = Math.ceil((inodesCount * inodeSize) / bs);
    // Block 0: boot, Block 1: superblock, Block 2: BGDT, Block 3: blk bmp, Block 4: ino bmp, Block 5..: inode table
    const firstData = 5 + itableBlocks;
    const rootDirBlk = firstData;
    const freeBlocks = blocksCount - (rootDirBlk + 1);
    const freeInodes = inodesCount - 10; // reserve 1..10

    const img = new Uint8Array((rootDirBlk + 1) * bs);
    // Superblock at 1024
    const sb = img.subarray(1024, 2048);
    w32(sb, 0x00, inodesCount);
    w32(sb, 0x04, blocksCount);
    w32(sb, 0x0C, freeBlocks);
    w32(sb, 0x10, freeInodes);
    w32(sb, 0x14, 1); // first_data_block
    w32(sb, 0x18, 0); // log_block_size (1024)
    w32(sb, 0x20, 8192); // blocks_per_group
    w32(sb, 0x28, inodesCount); // inodes_per_group
    w16(sb, 0x38, EXT4_MAGIC);
    w16(sb, 0x3A, 1); // state = clean
    w32(sb, 0x4C, 1); // rev_level = 1
    w32(sb, 0x54, 11); // first_ino
    w16(sb, 0x58, inodeSize);
    for (let i = 0; i < Math.min(16, label.length); i++) sb[0x78 + i] = label.charCodeAt(i);

    // BGDT at block 2 (offset 2048)
    const gd = img.subarray(2048, 2080);
    w32(gd, 0x00, 3); // block_bitmap
    w32(gd, 0x04, 4); // inode_bitmap
    w32(gd, 0x08, 5); // inode_table
    w16(gd, 0x0C, freeBlocks);
    w16(gd, 0x0E, freeInodes);
    w16(gd, 0x10, 1); // used_dirs_count

    // Block bitmap at block 3 (mark blocks 1..rootDirBlk as used; bit 0 = block 1)
    const bb = img.subarray(3 * bs, 4 * bs);
    for (let b = 1; b <= rootDirBlk; b++) {
        const bit = b - 1;
        bb[bit >> 3] |= 1 << (bit & 7);
    }

    // Inode bitmap at block 4 (mark inodes 1..10 as used)
    const ib = img.subarray(4 * bs, 5 * bs);
    for (let i = 0; i < 10; i++) ib[i >> 3] |= 1 << (i & 7);

    // Root inode (#2) at inode table + 128
    const ri = img.subarray(5 * bs + 128, 5 * bs + 256);
    w16(ri, 0x00, 0x41ED); // dir 0755
    w32(ri, 0x04, bs);
    w16(ri, 0x1A, 2); // links_count
    w32(ri, 0x1C, bs / 512);
    w32(ri, 0x28, rootDirBlk);

    // Root dir block (`.` and `..`)
    const rd = img.subarray(rootDirBlk * bs, (rootDirBlk + 1) * bs);
    w32(rd, 0, 2); w16(rd, 4, 12); rd[6] = 1; rd[7] = 2; rd[8] = 46; // "."
    w32(rd, 12, 2); w16(rd, 16, bs - 12); rd[18] = 2; rd[19] = 2; rd[20] = 46; rd[21] = 46; // ".."

    dev.writeBytes(0, img);
    return new Ext4Volume(dev);
}

export class Ext4Volume {
    constructor(dev) {
        this.dev = dev;
        this.sb = dev.readBytes(EXT4_SUPER_OFF, 1024);
        const magic = u16(this.sb, 0x38);
        if (magic !== EXT4_MAGIC)
            throw new Error(`Not an ext2/3/4 filesystem (magic 0x${magic.toString(16)})`);
        this.inodesCount = u32(this.sb, 0x00);
        this.blocksCount = u32(this.sb, 0x04);
        this.firstDataBlock = u32(this.sb, 0x14);
        this.blockSize = 1024 << u32(this.sb, 0x18);
        this.blocksPerGroup = u32(this.sb, 0x20);
        this.inodesPerGroup = u32(this.sb, 0x28);
        const rev = u32(this.sb, 0x4C);
        this.inodeSize = rev >= 1 ? u16(this.sb, 0x58) : 128;
        this.descSize = (u32(this.sb, 0x60) & 0x80) ? (u16(this.sb, 0xFE) || 32) : 32;
        this.label = str(this.sb, 0x78, 16) || dev.name;
        this.bgdtOffset = (this.firstDataBlock + 1) * this.blockSize;
    }

    syncSuper() { this.dev.writeBytes(EXT4_SUPER_OFF, this.sb); }
    readBlock(blk) { return blk === 0 ? new Uint8Array(this.blockSize) : this.dev.readBytes(blk * this.blockSize, this.blockSize); }
    writeBlock(blk, data) { this.dev.writeBytes(blk * this.blockSize, data.subarray(0, this.blockSize)); }

    readGroupDesc(g) { return this.dev.readBytes(this.bgdtOffset + g * this.descSize, 32); }
    writeGroupDesc(g, gd) { this.dev.writeBytes(this.bgdtOffset + g * this.descSize, gd); }

    readInode(ino) {
        const idx = ino - 1, group = Math.floor(idx / this.inodesPerGroup), local = idx % this.inodesPerGroup;
        const gd = this.readGroupDesc(group);
        const off = u32(gd, 0x08) * this.blockSize + local * this.inodeSize;
        const raw = this.dev.readBytes(off, Math.min(this.inodeSize, 128));
        return {
            ino, raw, off,
            mode: u16(raw, 0x00),
            size: u32(raw, 0x04),
            links: u16(raw, 0x1A),
            blocks512: u32(raw, 0x1C),
            flags: u32(raw, 0x20),
            block: raw.slice(0x28, 0x28 + 60),
        };
    }

    writeInode(ino, inode) {
        const idx = ino - 1, group = Math.floor(idx / this.inodesPerGroup), local = idx % this.inodesPerGroup;
        const gd = this.readGroupDesc(group);
        const off = u32(gd, 0x08) * this.blockSize + local * this.inodeSize;
        const raw = inode.raw ? new Uint8Array(inode.raw) : new Uint8Array(Math.min(this.inodeSize, 128));
        w16(raw, 0x00, inode.mode);
        w32(raw, 0x04, inode.size);
        w16(raw, 0x1A, inode.links ?? 1);
        w32(raw, 0x1C, inode.blocks512 ?? Math.ceil(inode.size / 512));
        w32(raw, 0x20, inode.flags ?? 0);
        raw.set(inode.block.subarray(0, 60), 0x28);
        this.dev.writeBytes(off, raw);
    }

    allocBlock() {
        ensureCompat();
        const groups = Math.ceil(this.blocksCount / this.blocksPerGroup);
        for (let g = 0; g < groups; g++) {
            const gd = this.readGroupDesc(g);
            const free = u16(gd, 0x0C);
            if (!free) continue;
            const bmpBlk = u32(gd, 0x00);
            const bmp = this.readBlock(bmpBlk);
            const limit = Math.min(this.blocksPerGroup, this.blocksCount - g * this.blocksPerGroup);
            for (let i = 0; i < limit; i++) {
                if (!(bmp[i >> 3] & (1 << (i & 7)))) {
                    bmp[i >> 3] |= 1 << (i & 7);
                    this.writeBlock(bmpBlk, bmp);
                    w16(gd, 0x0C, free - 1);
                    this.writeGroupDesc(g, gd);
                    w32(this.sb, 0x0C, Math.max(0, u32(this.sb, 0x0C) - 1));
                    this.syncSuper();
                    return g * this.blocksPerGroup + this.firstDataBlock + i;
                }
            }
        }
        throw new Error('ext4: no free blocks');
    }

    freeBlock(blk) {
        if (!blk || blk < this.firstDataBlock) return;
        const rel = blk - this.firstDataBlock;
        const g = Math.floor(rel / this.blocksPerGroup);
        const i = rel % this.blocksPerGroup;
        const gd = this.readGroupDesc(g);
        const bmpBlk = u32(gd, 0x00);
        const bmp = this.readBlock(bmpBlk);
        if (bmp[i >> 3] & (1 << (i & 7))) {
            bmp[i >> 3] &= ~(1 << (i & 7));
            this.writeBlock(bmpBlk, bmp);
            w16(gd, 0x0C, u16(gd, 0x0C) + 1);
            this.writeGroupDesc(g, gd);
            w32(this.sb, 0x0C, u32(this.sb, 0x0C) + 1);
            this.syncSuper();
        }
    }

    allocInode(isDir = false) {
        ensureCompat();
        const groups = Math.ceil(this.inodesCount / this.inodesPerGroup);
        for (let g = 0; g < groups; g++) {
            const gd = this.readGroupDesc(g);
            const free = u16(gd, 0x0E);
            if (!free) continue;
            const bmpBlk = u32(gd, 0x04);
            const bmp = this.readBlock(bmpBlk);
            for (let i = 0; i < this.inodesPerGroup; i++) {
                if (!(bmp[i >> 3] & (1 << (i & 7)))) {
                    bmp[i >> 3] |= 1 << (i & 7);
                    this.writeBlock(bmpBlk, bmp);
                    w16(gd, 0x0E, free - 1);
                    if (isDir) w16(gd, 0x10, u16(gd, 0x10) + 1);
                    this.writeGroupDesc(g, gd);
                    w32(this.sb, 0x10, Math.max(0, u32(this.sb, 0x10) - 1));
                    this.syncSuper();
                    return g * this.inodesPerGroup + i + 1;
                }
            }
        }
        throw new Error('ext4: no free inodes');
    }

    freeInode(ino, isDir = false) {
        if (ino <= 10) return;
        const idx = ino - 1, g = Math.floor(idx / this.inodesPerGroup), i = idx % this.inodesPerGroup;
        const gd = this.readGroupDesc(g);
        const bmpBlk = u32(gd, 0x04);
        const bmp = this.readBlock(bmpBlk);
        if (bmp[i >> 3] & (1 << (i & 7))) {
            bmp[i >> 3] &= ~(1 << (i & 7));
            this.writeBlock(bmpBlk, bmp);
            w16(gd, 0x0E, u16(gd, 0x0E) + 1);
            if (isDir) w16(gd, 0x10, Math.max(0, u16(gd, 0x10) - 1));
            this.writeGroupDesc(g, gd);
            w32(this.sb, 0x10, u32(this.sb, 0x10) + 1);
            this.syncSuper();
        }
    }

    readInodeData(inode, maxBytes) {
        const target = Math.min(inode.size, maxBytes ?? inode.size);
        const out = new Uint8Array(target);
        if (target === 0) return out;
        let written = 0;
        const copyBlock = (blk) => {
            if (written >= target) return;
            const data = this.readBlock(blk);
            const n = Math.min(this.blockSize, target - written);
            out.set(data.subarray(0, n), written);
            written += n;
        };
        if (inode.flags & EXT4_EXTENTS_FL) {
            const walkExtent = (node) => {
                if (u16(node, 0) !== EXT4_EXT_MAGIC) return;
                const entries = u16(node, 2), depth = u16(node, 6);
                for (let i = 0; i < entries && written < target; i++) {
                    const e = node.subarray(12 + i * 12, 24 + i * 12);
                    if (depth === 0) {
                        const len = u16(e, 4) & 0x7FFF, start = u32(e, 8);
                        for (let b = 0; b < len && written < target; b++) copyBlock(start + b);
                    } else walkExtent(this.readBlock(u32(e, 4)));
                }
            };
            walkExtent(inode.block);
        } else {
            for (let i = 0; i < 12 && written < target; i++) copyBlock(u32(inode.block, i * 4));
            const ind = u32(inode.block, 48);
            if (ind && written < target) {
                const ptrs = this.readBlock(ind);
                for (let i = 0; i < this.blockSize / 4 && written < target; i++) copyBlock(u32(ptrs, i * 4));
            }
        }
        return out;
    }

    freeInodeBlocks(inode) {
        if (inode.flags & EXT4_EXTENTS_FL) {
            const walk = (node) => {
                if (u16(node, 0) !== EXT4_EXT_MAGIC) return;
                const entries = u16(node, 2), depth = u16(node, 6);
                for (let i = 0; i < entries; i++) {
                    const e = node.subarray(12 + i * 12, 24 + i * 12);
                    if (depth === 0) {
                        const len = u16(e, 4) & 0x7FFF, start = u32(e, 8);
                        for (let b = 0; b < len; b++) this.freeBlock(start + b);
                    } else {
                        const child = u32(e, 4);
                        walk(this.readBlock(child));
                        this.freeBlock(child);
                    }
                }
            };
            walk(inode.block);
        } else {
            for (let i = 0; i < 12; i++) { const b = u32(inode.block, i * 4); if (b) this.freeBlock(b); }
            const ind = u32(inode.block, 48);
            if (ind) {
                const ptrs = this.readBlock(ind);
                for (let i = 0; i < this.blockSize / 4; i++) { const b = u32(ptrs, i * 4); if (b) this.freeBlock(b); }
                this.freeBlock(ind);
            }
        }
        inode.block.fill(0);
        inode.flags &= ~EXT4_EXTENTS_FL;
    }

    writeInodeData(ino, inode, bytes) {
        this.freeInodeBlocks(inode);
        const needed = Math.ceil(bytes.length / this.blockSize);
        const maxDirect = 12, ptrsPerBlk = this.blockSize / 4;
        if (needed > maxDirect + ptrsPerBlk) throw new Error('ext4: file too large for single-indirect');
        let indBlk = 0, indBuf = null;
        for (let i = 0; i < needed; i++) {
            const blk = this.allocBlock();
            const chunk = new Uint8Array(this.blockSize);
            const start = i * this.blockSize;
            chunk.set(bytes.subarray(start, Math.min(bytes.length, start + this.blockSize)), 0);
            this.writeBlock(blk, chunk);
            if (i < maxDirect) {
                w32(inode.block, i * 4, blk);
            } else {
                if (!indBlk) { indBlk = this.allocBlock(); indBuf = new Uint8Array(this.blockSize); w32(inode.block, 48, indBlk); }
                w32(indBuf, (i - maxDirect) * 4, blk);
            }
        }
        if (indBlk) this.writeBlock(indBlk, indBuf);
        inode.size = bytes.length;
        inode.blocks512 = Math.ceil((needed + (indBlk ? 1 : 0)) * this.blockSize / 512);
        this.writeInode(ino, inode);
    }

    readdir(dirPath = '/') {
        ensureCompat();
        const inode = this.resolve(dirPath);
        if ((inode.mode & 0xF000) !== 0x4000) throw new Error(`${dirPath} is not a directory`);
        const data = this.readInodeData(inode);
        const entries = [];
        let off = 0;
        while (off + 8 <= data.length) {
            const ino = u32(data, off), recLen = u16(data, off + 4), nameLen = data[off + 6], ftype = data[off + 7];
            if (recLen < 8) break;
            if (ino !== 0 && nameLen > 0) {
                let name = '';
                for (let i = 0; i < nameLen; i++) name += String.fromCharCode(data[off + 8 + i]);
                if (name !== '.' && name !== '..') {
                    let size = 0, isDir = ftype === 2;
                    try { const c = this.readInode(ino); size = c.size; isDir = (c.mode & 0xF000) === 0x4000; } catch {}
                    entries.push({ name, ino, type: isDir ? 'dir' : 'file', size });
                }
            }
            off += recLen;
        }
        return entries;
    }

    resolve(p) {
        let ino = 2;
        for (const part of p.split('/').filter(Boolean)) {
            const inode = this.readInode(ino), data = this.readInodeData(inode);
            let off = 0, found = 0;
            while (off + 8 <= data.length) {
                const cino = u32(data, off), recLen = u16(data, off + 4), nameLen = data[off + 6];
                if (recLen < 8) break;
                if (cino !== 0 && nameLen > 0) {
                    let name = '';
                    for (let i = 0; i < nameLen; i++) name += String.fromCharCode(data[off + 8 + i]);
                    if (name === part) { found = cino; break; }
                }
                off += recLen;
            }
            if (!found) throw new Error(`ext4: ${p}: no such file or directory`);
            ino = found;
        }
        return this.readInode(ino);
    }

    addDirEntry(dirIno, childIno, name, ftype) {
        const dirInode = this.readInode(dirIno);
        const data = this.readInodeData(dirInode);
        const needLen = (8 + name.length + 3) & ~3;
        let off = 0;
        while (off + 8 <= data.length) {
            const ino = u32(data, off), recLen = u16(data, off + 4), nameLen = data[off + 6];
            if (recLen < 8) break;
            const actualLen = ino === 0 ? 0 : ((8 + nameLen + 3) & ~3);
            if (recLen - actualLen >= needLen) {
                if (ino !== 0) {
                    w16(data, off + 4, actualLen);
                    const noff = off + actualLen;
                    w32(data, noff, childIno); w16(data, noff + 4, recLen - actualLen);
                    data[noff + 6] = name.length; data[noff + 7] = ftype;
                    for (let i = 0; i < name.length; i++) data[noff + 8 + i] = name.charCodeAt(i);
                } else {
                    w32(data, off, childIno); w16(data, off + 4, recLen);
                    data[off + 6] = name.length; data[off + 7] = ftype;
                    for (let i = 0; i < name.length; i++) data[off + 8 + i] = name.charCodeAt(i);
                }
                this.writeInodeData(dirIno, dirInode, data);
                return;
            }
            off += recLen;
        }
        // Append new directory block
        const grown = new Uint8Array(data.length + this.blockSize);
        grown.set(data, 0);
        const noff = data.length;
        w32(grown, noff, childIno); w16(grown, noff + 4, this.blockSize);
        grown[noff + 6] = name.length; grown[noff + 7] = ftype;
        for (let i = 0; i < name.length; i++) grown[noff + 8 + i] = name.charCodeAt(i);
        this.writeInodeData(dirIno, dirInode, grown);
    }

    removeDirEntry(dirIno, name) {
        const dirInode = this.readInode(dirIno);
        const data = this.readInodeData(dirInode);
        let off = 0, prevOff = -1;
        while (off + 8 <= data.length) {
            const ino = u32(data, off), recLen = u16(data, off + 4), nameLen = data[off + 6];
            if (recLen < 8) break;
            if (ino !== 0 && nameLen === name.length) {
                let n = '';
                for (let i = 0; i < nameLen; i++) n += String.fromCharCode(data[off + 8 + i]);
                if (n === name) {
                    if (prevOff >= 0 && Math.floor(prevOff / this.blockSize) === Math.floor(off / this.blockSize)) {
                        w16(data, prevOff + 4, u16(data, prevOff + 4) + recLen);
                    } else {
                        w32(data, off, 0);
                    }
                    this.writeInodeData(dirIno, dirInode, data);
                    return ino;
                }
            }
            prevOff = off;
            off += recLen;
        }
        throw new Error(`ext4: ${name}: not found`);
    }

    readFile(p, maxBytes = 1048576, binary = false) {
        ensureCompat();
        const inode = this.resolve(p);
        if ((inode.mode & 0xF000) === 0x4000) throw new Error(`${p} is a directory`);
        const bytes = this.readInodeData(inode, maxBytes);
        if (binary) return bytes;
        let s = '';
        for (let i = 0; i < bytes.length; i++) s += String.fromCharCode(bytes[i]);
        return s;
    }

    writeFile(p, data) {
        ensureCompat();
        const bytes = toBytes(data);
        let inode;
        try {
            inode = this.resolve(p);
        } catch {
            const { parent, name } = splitPath(p);
            const parentInode = this.resolve(parent);
            const ino = this.allocInode(false);
            inode = { ino, mode: 0x81A4, size: 0, links: 1, blocks512: 0, flags: 0, block: new Uint8Array(60) };
            this.writeInode(ino, inode);
            this.addDirEntry(parentInode.ino, ino, name, 1);
        }
        this.writeInodeData(inode.ino, inode, bytes);
    }

    mkdir(p) {
        ensureCompat();
        try { this.resolve(p); return; } catch {}
        const { parent, name } = splitPath(p);
        const parentInode = this.resolve(parent);
        const ino = this.allocInode(true);
        const dirBlock = new Uint8Array(this.blockSize);
        w32(dirBlock, 0, ino); w16(dirBlock, 4, 12); dirBlock[6] = 1; dirBlock[7] = 2; dirBlock[8] = 46;
        w32(dirBlock, 12, parentInode.ino); w16(dirBlock, 16, this.blockSize - 12); dirBlock[18] = 2; dirBlock[19] = 2; dirBlock[20] = 46; dirBlock[21] = 46;
        const inode = { ino, mode: 0x41ED, size: 0, links: 2, blocks512: 0, flags: 0, block: new Uint8Array(60) };
        this.writeInodeData(ino, inode, dirBlock);
        this.addDirEntry(parentInode.ino, ino, name, 2);
        parentInode.links = (parentInode.links || 2) + 1;
        this.writeInode(parentInode.ino, parentInode);
    }

    unlink(p) {
        ensureCompat();
        const { parent, name } = splitPath(p);
        const parentInode = this.resolve(parent);
        const inode = this.resolve(p);
        if ((inode.mode & 0xF000) === 0x4000) throw new Error(`${p} is a directory`);
        this.removeDirEntry(parentInode.ino, name);
        this.freeInodeBlocks(inode);
        this.freeInode(inode.ino, false);
    }

    rmdir(p) {
        ensureCompat();
        const { parent, name } = splitPath(p);
        const parentInode = this.resolve(parent);
        const inode = this.resolve(p);
        if ((inode.mode & 0xF000) !== 0x4000) throw new Error(`${p} is not a directory`);
        if (this.readdir(p).length > 0) throw new Error(`${p}: directory not empty`);
        this.removeDirEntry(parentInode.ino, name);
        this.freeInodeBlocks(inode);
        this.freeInode(inode.ino, true);
    }
}

export function openVolume(dev) {
    ensureCompat();
    return new Ext4Volume(dev);
}

export default { compatActive, listDrives, FileBlockDev, AtaBlockDev, Ext4Volume, openVolume, mkfs };
