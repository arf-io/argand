// A demonstration: input sent to an application as a visitor would send
// it, until the visitor touches the stage. Steps:
//   ['wait', ms] ['click', x, y] ['drag', x0, y0, x1, y1, ms] ['key', name, mods] ['text', string] ['made']
// 'made' is where the screen is finished and only playing it is left. For a visitor who has asked for reduced motion
// the steps up to there are taken at once, out of sight, and the finished screen stands still.
const KEYS = {escape: 0x110000, enter: 0x110001, tab: 0x110002, backspace: 0x110003, home: 0x110006, end: 0x110007,
              up: 0x11000a, down: 0x11000b, left: 0x11000c, right: 0x11000d, space: 32};
export const DEMOS = {
    // Argand Stage at 170 x 50: place a title and a progress bar from the
    // shelf (each lands at the centre), move the bar under the title, make
    // the timeline 4 s, key the bar's value at the start, move the playhead
    // to 3 s and type 96, play it, then show the code. The cells are those
    // of that layout (the shelf and the configurator share the bar on the
    // left: each placement goes to the shelf tab first);
    // apps/studio/test/demo.script runs the same steps, and ARGAND_KIT_SCRIPT_TRACE=1
    // prints the cells its text-anchored steps land on.
    studio: [
        ['wait', 1400], ['key', 'space'], ['key', 'home'],
        ['click', 3, 4], ['wait', 300], ['click', 8, 9], ['wait', 400], ['click', 3, 4], ['wait', 300], ['click', 8, 27], ['wait', 400],
        ['drag', 113, 22, 113, 26, 500], ['wait', 900],
        ['click', 81, 43], ['wait', 100], ['click', 81, 43], ['text', '4'], ['key', 'enter'], ['wait', 600],
        ['click', 3, 24], ['wait', 600], ['key', 'k'], ['wait', 700],
        ['click', 143, 44], ['wait', 700],
        ['click', 3, 24], ['wait', 700], ['text', '96'], ['key', 'enter'], ['wait', 700],
        ['made'], ['key', 'home'], ['key', 'space'], ['wait', 7000],
        ['key', 'c'], ['wait', 5000], ['key', 'c'], ['wait', 1500],
    ],
};

export async function demo(stage, el) {
    const steps = DEMOS[el.dataset.demo];
    if (!steps) return;
    const still = matchMedia('(prefers-reduced-motion: reduce)').matches;
    el.classList.toggle('preparing', still);
    try { await play(stage, el, steps, still); }
    finally { el.classList.remove('preparing'); }
}

export async function play(stage, el, steps, still) {
    let taken = false;
    const take = () => { taken = true; el.classList.add('taken'); };
    for (const type of ['pointerdown', 'keydown']) el.addEventListener(type, take, {once: true, capture: true});
    const app = stage.app;
    // Shorter than this and two clicks on one field are taken for a double click.
    const wait = ms => new Promise(resolve => setTimeout(resolve, still ? Math.min(ms, 180) : ms));
    // Only while the stage is on screen: its clock stops when it is not.
    const shown = async () => { while (!stage.visible || document.hidden) await wait(300); };
    for (const [verb, ...a] of steps) {
        await shown();
        if (taken) return;
        if (verb === 'wait') await wait(a[0]);
        else if (verb === 'made') {
            el.dataset.made = 'true';
            if (still) return;
        } else if (verb === 'click') {
            app.pointer(0, a[0], a[1]); app.pointer(1, a[0], a[1], 1, 1);
            await wait(60);
            app.pointer(2, a[0], a[1], 1, 0);
        } else if (verb === 'drag') {
            const n = Math.max(2, Math.round(a[4] / 33));
            app.pointer(0, a[0], a[1]); app.pointer(1, a[0], a[1], 1, 1);
            for (let i = 1; i <= n && !taken; i++) {
                const t = i / n, e = t * t * (3 - 2 * t);
                app.pointer(0, Math.round(a[0] + (a[2] - a[0]) * e), Math.round(a[1] + (a[3] - a[1]) * e), 0, 1);
                await wait(33);
            }
            app.pointer(2, a[2], a[3], 1, 0);
        } else if (verb === 'key') {
            const code = KEYS[a[0]] ?? a[0].codePointAt(0);
            app.key(code, a[1] ?? 0, a[0].length === 1 ? a[0] : a[0] === 'space' ? ' ' : '');
            await wait(60);
        } else if (verb === 'text') {
            for (const ch of a[0]) { app.key(ch.codePointAt(0), 0, ch); await wait(120); }
        }
    }
}

