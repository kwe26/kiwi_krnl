#!/bin/kjs
// gltest - KiwiGL OpenGL test & interactive 3D demo (x64 Z-buffer+Gouraud / i686 fallback).
import * as gfx from 'gfx';
import * as sys from 'sys';

const W = 800, H = 600;
const quick = sys.argv.includes('--check') || sys.argv.includes('-1');

if (!gfx.open(W, H)) {
    sys.write(2, 'gltest: cannot open framebuffer\n');
    sys.exit(1);
}

const info = gfx.glInfo();
const gpu = gfx.gpuInfo();

// Cube vertices (-1..1) and 12 triangles with per-vertex RGB colors
const V = [
    [-1, -1, -1, 255,  64,  64], [ 1, -1, -1,  64, 255,  64],
    [ 1,  1, -1,  64, 128, 255], [-1,  1, -1, 255, 255,  64],
    [-1, -1,  1, 255,  64, 255], [ 1, -1,  1,  64, 255, 255],
    [ 1,  1,  1, 255, 255, 255], [-1,  1,  1, 255, 140,  40],
];
const TRIS = [
    [0,1,2],[0,2,3], [4,6,5],[4,7,6],
    [0,4,5],[0,5,1], [3,2,6],[3,6,7],
    [0,3,7],[0,7,4], [1,5,6],[1,6,2],
];

// Intersecting pyramid to test Z-buffer depth sorting
const PV = [
    [ 0, -1.45,  0, 255, 220,  60],
    [-1.25, 1.0, -1.25,  40, 200, 255],
    [ 1.25, 1.0, -1.25, 255,  80, 180],
    [ 1.25, 1.0,  1.25,  80, 255, 120],
    [-1.25, 1.0,  1.25, 255, 100,  60],
];
const PTRIS = [[0,1,2],[0,2,3],[0,3,4],[0,4,1]];

function project(v, ax, ay) {
    const cx = Math.cos(ax), sx = Math.sin(ax);
    const cy = Math.cos(ay), sy = Math.sin(ay);
    let x = v[0], y = v[1], z = v[2];
    const x1 = x * cy + z * sy;
    const z1 = -x * sy + z * cy;
    const y2 = y * cx - z1 * sx;
    const z2 = y * sx + z1 * cx + 4.0;
    const scale = 290 / z2;
    return [
        Math.round(W / 2 + x1 * scale),
        Math.round(H / 2 + 12 + y2 * scale),
        Math.round(z2 * 1000),
        v[3], v[4], v[5],
    ];
}

function drawFrame(ax, ay, frame, fps) {
    gfx.glClear(0x0b1220);
    gfx.glBegin(4);
    for (const t of TRIS) {
        for (const idx of t) {
            const p = project(V[idx], ax, ay);
            gfx.glColor(p[3], p[4], p[5]);
            gfx.glVertex(p[0], p[1], p[2]);
        }
    }
    for (const t of PTRIS) {
        for (const idx of t) {
            const p = project(PV[idx], -ax * 0.7, ay * 1.3);
            gfx.glColor(p[3], p[4], p[5]);
            gfx.glVertex(p[0], p[1], p[2]);
        }
    }
    gfx.glEnd();

    gfx.fill(0, 0, W, 38, 0x131d2e);
    gfx.text(14, 11, `KiwiGL Test | ${info} | ${TRIS.length + PTRIS.length} tris | frame ${frame} (${fps} fps)`, 0xe2e8f0, -1, gfx.BOLD);
    gfx.text(14, H - 24, 'Keys: Space=Pause  R=Reset  Q/Esc=Exit', 0x94a3b8);
    gfx.flush();
}

let ax = 0.55, ay = 0.65, paused = false, frame = 0, fps = 0;
let lastT = sys.uptime(), lastFrames = 0;

if (quick) {
    drawFrame(ax, ay, 1, 60);
    gfx.close();
    sys.write(1, `gltest: ${info}\n`);
    if (gpu) sys.write(1, `gltest: gpu=${gpu.name} backend=${gpu.backendName} hw=${gpu.hardwareAccel}\n`);
    sys.exit(0);
}

let running = true;
while (running) {
    if (!paused) {
        ax += 0.035;
        ay += 0.05;
    }
    frame++;
    const now = sys.uptime();
    if (now - lastT >= 1000) {
        fps = frame - lastFrames;
        lastFrames = frame;
        lastT = now;
    }
    drawFrame(ax, ay, frame, fps);
    let ev = gfx.poll(16);
    while (ev) {
        if (ev.type === 'close') { running = false; break; }
        if (ev.type === 'key' && ev.down) {
            if (ev.code === gfx.KEY_ESC || ev.code === 16 || ev.ch === 113 || ev.ch === 81 || ev.ch === 3) {
                running = false;
                break;
            }
            if (ev.code === gfx.KEY_SPACE) paused = !paused;
            if (ev.ch === 114 || ev.ch === 82) { ax = 0.55; ay = 0.65; }
        }
        ev = gfx.poll(0);
    }
}
gfx.close();
