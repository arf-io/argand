// What a browser knows of a pointer besides the cell it is over, for the web
// host's page and for the website: which finger it is, what points, how hard it
// is pressed and how far it went in parts of a cell.

export const DEVICE = {mouse: 1, touch: 2, pen: 3};

export class Pointers {
    constructor() { this.known = new Map(); }

    // finger: a number of its own for each finger that is down, from 1; 0 for a mouse and a pen, of which there is one.
    // cell: how large a cell is on the page, {width, height}.
    say(e, cell) {
        let was = this.known.get(e.pointerId);
        const down = e.type === 'pointerdown';
        if (!was || (down && !was.down)) {
            let finger = 0;
            if (e.pointerType === 'touch') for (finger = 1; [...this.known.values()].some(p => p.finger === finger); finger++);
            this.known.set(e.pointerId, was = {finger, x: e.clientX, y: e.clientY, down: false});
        }
        if (down) was.down = true;
        const dx = (e.clientX - was.x) / cell.width, dy = (e.clientY - was.y) / cell.height;
        was.x = e.clientX; was.y = e.clientY;
        // A mouse says 0.5 for any button, which is no pressure.
        const pressure = e.pointerType === 'mouse' ? 0 : Math.min(1, Math.max(0, e.pressure || 0));
        return {finger: was.finger, device: DEVICE[e.pointerType] ?? 0, pressure, dx: Number.isFinite(dx) ? dx : 0, dy: Number.isFinite(dy) ? dy : 0};
    }
    // It went up, or the browser took it away. The finger it was, or null for one that was never down.
    gone(e) {
        const was = this.known.get(e.pointerId);
        if (e.pointerType === 'touch') this.known.delete(e.pointerId);
        else if (was) was.down = false;
        return was ? was.finger : null;
    }
}
