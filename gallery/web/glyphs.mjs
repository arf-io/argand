// Cell geometry for braille, block elements, sextants, octants, wedges and box drawing, so the look
// of a frame does not depend on the fonts a machine has. Coordinates are
// device pixels; a cell is w x h at (x, y). paintGeometric returns false for
// a scalar it does not draw.
import {OCTANTS, WEDGES} from './glyph-geometry.mjs';

// Arms of U+2500..U+257F as [up, right, down, left]: 1 light, 2 heavy, 3 double.
const BOX = new Map();
const arms = (from, list) => list.forEach((a, i) => { if (a) BOX.set(from + i, a.split('').map(Number)); });
arms(0x2500, ['0101', '0202', '1010', '2020']);
arms(0x250c, ['0110', '0210', '0120', '0220', '0011', '0012', '0021', '0022', '1100', '1200', '2100', '2200',
              '1001', '1002', '2001', '2002', '1110', '1210', '2110', '1120', '2120', '2210', '1220', '2220',
              '1011', '1012', '2011', '1021', '2021', '2012', '1022', '2022', '0111', '0112', '0211', '0212',
              '0121', '0122', '0221', '0222', '1101', '1102', '1201', '1202', '2101', '2102', '2201', '2202',
              '1111', '1112', '1211', '1212', '2111', '1121', '2121', '2112', '2211', '1122', '1221', '2212',
              '1222', '2122', '2221', '2222']);
arms(0x2550, ['0303', '3030', '0310', '0130', '0330', '0013', '0031', '0033', '1300', '3100', '3300', '1003',
              '3001', '3003', '1310', '3130', '3330', '1013', '3031', '3033', '0313', '0131', '0333', '1303',
              '3101', '3303', '1313', '3131', '3333']);
arms(0x2574, ['0001', '1000', '0100', '0010', '0002', '2000', '0200', '0020', '0201', '1020', '0102', '2010']);
// Dashed lines: [horizontal?, weight, dashes].
const DASH = new Map([[0x2504, [1, 1, 3]], [0x2505, [1, 2, 3]], [0x2506, [0, 1, 3]], [0x2507, [0, 2, 3]],
                      [0x2508, [1, 1, 4]], [0x2509, [1, 2, 4]], [0x250a, [0, 1, 4]], [0x250b, [0, 2, 4]],
                      [0x254c, [1, 1, 2]], [0x254d, [1, 2, 2]], [0x254e, [0, 1, 2]], [0x254f, [0, 2, 2]]]);

function rect(ctx, x0, y0, x1, y1) {
    const a = Math.round(x0), b = Math.round(y0);
    const w = Math.max(1, Math.round(x1) - a), h = Math.max(1, Math.round(y1) - b);
    ctx.fillRect(a, b, w, h);
}

function boxLines(ctx, a, x, y, w, h) {
    const t1 = Math.max(1, Math.round(w / 9)), t2 = Math.max(t1 + 1, Math.round(t1 * 2));
    const cx = x + Math.floor(w / 2), cy = y + Math.floor(h / 2);
    const width = k => (k === 2 ? t2 : t1);
    const off = t1;  // a double line's strokes sit off either side of the centre
    const [up, right, down, left] = a;
    const vertical = Math.max(up === 3 ? 0 : up, down === 3 ? 0 : down), horizontal = Math.max(left === 3 ? 0 : left, right === 3 ? 0 : right);
    const anyDoubleV = up === 3 || down === 3, anyDoubleH = left === 3 || right === 3;
    // single or heavy arms: from the centre (covering the joint) to the edge
    const reachH = vertical ? Math.ceil(width(vertical) / 2) : 0, reachV = horizontal ? Math.ceil(width(horizontal) / 2) : 0;
    const extH = anyDoubleV ? off + Math.ceil(t1 / 2) : reachH, extV = anyDoubleH ? off + Math.ceil(t1 / 2) : reachV;
    if (right && right !== 3) { const t = width(right); rect(ctx, cx - extH, cy - t / 2, x + w, cy - t / 2 + t); }
    if (left && left !== 3) { const t = width(left); rect(ctx, x, cy - t / 2, cx + extH, cy - t / 2 + t); }
    if (down && down !== 3) { const t = width(down); rect(ctx, cx - t / 2, cy - extV, cx - t / 2 + t, y + h); }
    if (up && up !== 3) { const t = width(up); rect(ctx, cx - t / 2, y, cx - t / 2 + t, cy + extV); }
    // double arms: two strokes; a stroke stops at the inner corner where an
    // arm leaves on its side, and reaches the outer stroke otherwise
    const h1 = t1 / 2;
    if (right === 3) for (const s of [-1, 1]) {
        const side = s < 0 ? up : down;
        rect(ctx, side ? cx + off - h1 : cx - off - h1, cy + s * off - h1, x + w, cy + s * off - h1 + t1);
    }
    if (left === 3) for (const s of [-1, 1]) {
        const side = s < 0 ? up : down;
        rect(ctx, x, cy + s * off - h1, (side ? cx - off - h1 : cx + off - h1) + t1, cy + s * off - h1 + t1);
    }
    if (down === 3) for (const s of [-1, 1]) {
        const side = s < 0 ? left : right;
        rect(ctx, cx + s * off - h1, side ? cy + off - h1 : cy - off - h1, cx + s * off - h1 + t1, y + h);
    }
    if (up === 3) for (const s of [-1, 1]) {
        const side = s < 0 ? left : right;
        rect(ctx, cx + s * off - h1, y, cx + s * off - h1 + t1, (side ? cy - off - h1 : cy + off - h1) + t1);
    }
}

function dashes(ctx, [horizontal, weight, n], x, y, w, h) {
    const t = Math.max(1, Math.round(w / 9)) * weight;
    const cx = x + Math.floor(w / 2), cy = y + Math.floor(h / 2);
    const length = horizontal ? w : h, step = length / n, on = step * 0.6;
    for (let i = 0; i < n; i++) {
        const a = i * step + (step - on) / 2;
        if (horizontal) rect(ctx, x + a, cy - t / 2, x + a + on, cy - t / 2 + t);
        else rect(ctx, cx - t / 2, y + a, cx - t / 2 + t, y + a + on);
    }
}

function arc(ctx, cp, x, y, w, h) {
    const t = Math.max(1, Math.round(w / 9));
    const cx = x + Math.floor(w / 2) + (t % 2 ? 0.5 : 0), cy = y + Math.floor(h / 2) + (t % 2 ? 0.5 : 0);
    const r = Math.min(w, h) / 2;
    const toX = cp === 0x256d || cp === 0x2570 ? x + w : x, toY = cp === 0x256d || cp === 0x256e ? y + h : y;
    ctx.save();
    ctx.lineWidth = t;
    ctx.lineCap = 'butt';
    ctx.strokeStyle = ctx.fillStyle;
    ctx.beginPath();
    ctx.moveTo(cx, toY);
    ctx.lineTo(cx, cy + (toY > cy ? r : -r));
    ctx.arcTo(cx, cy, cx + (toX > cx ? r : -r), cy, r);
    ctx.lineTo(toX, cy);
    ctx.stroke();
    ctx.restore();
}

function diagonal(ctx, cp, x, y, w, h) {
    ctx.save();
    ctx.lineWidth = Math.max(1, Math.round(w / 9));
    ctx.strokeStyle = ctx.fillStyle;
    ctx.beginPath();
    if (cp !== 0x2572) { ctx.moveTo(x + w, y); ctx.lineTo(x, y + h); }
    if (cp !== 0x2571) { ctx.moveTo(x, y); ctx.lineTo(x + w, y + h); }
    ctx.stroke();
    ctx.restore();
}

// Braille: the eight dots on a 2 x 4 lattice of equal squares.
const DOTS = [[0, 0], [0, 1], [0, 2], [1, 0], [1, 1], [1, 2], [0, 3], [1, 3]];
function braille(ctx, bits, x, y, w, h) {
    const sw = w / 2, sh = h / 4;
    const d = Math.max(1, Math.round(Math.min(sw, sh) * 0.62));
    for (let k = 0; k < 8; k++) {
        if (!(bits & (1 << k))) continue;
        const [col, row] = DOTS[k];
        const px = Math.round(x + col * sw + (sw - d) / 2), py = Math.round(y + row * sh + (sh - d) / 2);
        ctx.fillRect(px, py, d, d);
    }
}

function blocks(ctx, cp, x, y, w, h) {
    const X = f => x + w * f, Y = f => y + h * f;
    if (cp === 0x2580) rect(ctx, x, y, x + w, Y(0.5));
    else if (cp >= 0x2581 && cp <= 0x2588) rect(ctx, x, Y(1 - (cp - 0x2580) / 8), x + w, y + h);
    else if (cp >= 0x2589 && cp <= 0x258f) rect(ctx, x, y, X((0x2590 - cp) / 8), y + h);
    else if (cp === 0x2590) rect(ctx, X(0.5), y, x + w, y + h);
    else if (cp >= 0x2591 && cp <= 0x2593) {
        ctx.save();
        ctx.globalAlpha = (cp - 0x2590) / 4;
        rect(ctx, x, y, x + w, y + h);
        ctx.restore();
    } else if (cp === 0x2594) rect(ctx, x, y, x + w, Y(1 / 8));
    else if (cp === 0x2595) rect(ctx, X(7 / 8), y, x + w, y + h);
    else {
        // quadrants U+2596..U+259F: upper-left, upper-right, lower-left, lower-right
        const q = {0x2596: 4, 0x2597: 8, 0x2598: 1, 0x2599: 1 | 4 | 8, 0x259a: 1 | 8, 0x259b: 1 | 2 | 4,
                   0x259c: 1 | 2 | 8, 0x259d: 2, 0x259e: 2 | 4, 0x259f: 2 | 4 | 8}[cp];
        if (q & 1) rect(ctx, x, y, X(0.5), Y(0.5));
        if (q & 2) rect(ctx, X(0.5), y, x + w, Y(0.5));
        if (q & 4) rect(ctx, x, Y(0.5), X(0.5), y + h);
        if (q & 8) rect(ctx, X(0.5), Y(0.5), x + w, y + h);
    }
}

// Sextants U+1FB00..U+1FB3B: 2 x 3 cells, the code points skipping the
// patterns that already exist (empty, left half, right half, full).
function sextant(ctx, cp, x, y, w, h) {
    let bits = cp - 0x1fb00 + 1;
    if (bits >= 21) bits++;
    if (bits >= 42) bits++;
    for (let k = 0; k < 6; k++)
        if (bits & (1 << k)) rect(ctx, x + (k % 2) * w / 2, y + Math.floor(k / 2) * h / 3,
                                  x + (k % 2 + 1) * w / 2, y + (Math.floor(k / 2) + 1) * h / 3);
}

// Octants: 2 x 4 parts, bit k the part k + 1, two to a row from the upper left.
function octant(ctx, parts, x, y, w, h) {
    for (let k = 0; k < 8; k++)
        if (parts & (1 << k)) rect(ctx, x + (k % 2) * w / 2, y + Math.floor(k / 2) * h / 4,
                                   x + (k % 2 + 1) * w / 2, y + (Math.floor(k / 2) + 1) * h / 4);
}

// Wedges U+1FB3C..U+1FB6F: a straight cut across the cell, its outline in sixths of the cell. The corners lie on
// whole pixels, where the parts of a sextant end, so that a slope goes on from cell to cell.
function wedge(ctx, at, x, y, w, h) {
    ctx.beginPath();
    for (let i = 0; i < at.length; i += 2) ctx.lineTo(Math.round(x + w * at[i] / 6), Math.round(y + h * at[i + 1] / 6));
    ctx.fill();
}

// Corner triangles U+25E2..U+25E5: half of the cell, cut from corner to corner.
function corner(ctx, cp, x, y, w, h) {
    const without = {0x25e2: 0, 0x25e3: 1, 0x25e4: 2, 0x25e5: 3}[cp];     // the corner it does not reach
    ctx.beginPath();
    [[x, y], [x + w, y], [x + w, y + h], [x, y + h]].forEach((at, i) => { if (i !== without) ctx.lineTo(...at); });
    ctx.fill();
}

export function isGeometric(cp) {
    return (cp >= 0x2800 && cp <= 0x28ff) || (cp >= 0x2580 && cp <= 0x259f) || BOX.has(cp) || DASH.has(cp) ||
           (cp >= 0x256d && cp <= 0x2573) || (cp >= 0x1fb00 && cp <= 0x1fb3b) || WEDGES.has(cp) || OCTANTS.has(cp) ||
           (cp >= 0x25e2 && cp <= 0x25e5);
}

// How a glyph's letters look, from the flags of its cell: 1 bold, 2 italic, 4 underlined and 8 struck, added together
// (ARGAND_LETTERS_ in argand/frame.h).
export const lettersOf = flags => flags >>> 24 & 15;
export const fontOf = (letters, px, family) => `${letters & 2 ? 'italic ' : ''}${letters & 1 ? 'bold ' : ''}${px}px ${family}`;

// The lines of underlined and struck letters, through all of the glyph's cells, so that words run on under one line.
export function paintLines(ctx, letters, x, y, w, h) {
    const thick = Math.max(1, Math.round(h / 16));
    if (letters & 4) ctx.fillRect(x, y + Math.round(h * 0.86), w, thick);
    if (letters & 8) ctx.fillRect(x, y + Math.round(h * 0.52), w, thick);
}

// Paint cp in the context's current fillStyle.
export function paintGeometric(ctx, cp, x, y, w, h) {
    if (cp >= 0x2800 && cp <= 0x28ff) braille(ctx, cp - 0x2800, x, y, w, h);
    else if (cp >= 0x2580 && cp <= 0x259f) blocks(ctx, cp, x, y, w, h);
    else if (BOX.has(cp)) boxLines(ctx, BOX.get(cp), x, y, w, h);
    else if (DASH.has(cp)) dashes(ctx, DASH.get(cp), x, y, w, h);
    else if (cp >= 0x256d && cp <= 0x2570) arc(ctx, cp, x, y, w, h);
    else if (cp >= 0x2571 && cp <= 0x2573) diagonal(ctx, cp, x, y, w, h);
    else if (cp >= 0x1fb00 && cp <= 0x1fb3b) sextant(ctx, cp, x, y, w, h);
    else if (WEDGES.has(cp)) wedge(ctx, WEDGES.get(cp), x, y, w, h);
    else if (cp >= 0x25e2 && cp <= 0x25e5) corner(ctx, cp, x, y, w, h);
    else if (OCTANTS.has(cp)) octant(ctx, OCTANTS.get(cp), x, y, w, h);
    else return false;
    return true;
}
