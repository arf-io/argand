// A program run beside the page: an application in a thread of its own, which sends back only the cells that changed.
//
// As a worker it is asked by message and answers by message. Where a page has no module workers, player(post) runs the
// same thing in the page.
//   {start: {module, args, env, files}}                    answers {ready: true}; files: {path: text}. A second one takes
//                                                      the first one's place: its next change is the whole picture
//   {tick: {timeUs, columns, rows, reduced, glyphs}}           answers {change}: what App.change gave, null for no change
//   {input: ['key' | 'text' | 'pointer' | 'wheel', ...]}   what App's own method of that name takes; answered only by
//                                                      {ended: true}, when the program has left
//   {ask: ['copy' | 'cut' | 'all', keyed]}                 the browser's copy, cut or select all, and whether a key was
//                                                      pressed for it: answers {answer: the text copied, or null}
//   {tab: back}                                        Tab, or Shift+Tab: answers {answer: whether the program used it}
//   {copied: text}                                     what the program copied without being asked
//   {failed: text}                                     instead of either, and then nothing more
import {App, Files} from './host.mjs';

const INPUT = new Set(['key', 'text', 'pointer', 'wheel']);

export function player(post) {
    let app = null, failed = false, before = Promise.resolve();
    const act = async ({start, tick, input, ask, tab}) => {
        if (start) {
            const files = new Files();
            for (const [path, text] of Object.entries(start.files ?? {})) files.set(path, text);
            app = await App.start(start.module, {args: start.args, env: start.env, files, log: (fd, line) => console.debug(`[${start.args[0]}] ${line}`)});
            app.oncopy = text => { post({copied: text}); return true; };
            post({ready: true});
        } else if (ask && app) {
            post({answer: app.ask(...ask)});
            if (!app.running) post({ended: true});
        } else if (tab !== undefined && app) {
            post({answer: app.tab(tab)});
            if (!app.running) post({ended: true});
        } else if (input && app) {
            const [what, ...args] = input;
            if (INPUT.has(what)) app[what](...args);
            if (!app.running) post({ended: true});
        } else if (tick && app?.running) {
            app.reduced = tick.reduced;
            app.glyphs = tick.glyphs ?? 0;
            const change = app.change(tick.timeUs, tick.columns, tick.rows);
            if (!app.running) post({ended: true});
            post({change}, change ? [change.words.buffer, change.runs.buffer] : []);
        }
    };
    // One after another: a tick that arrives while the program starts waits for it.
    return message => {
        before = before.then(() => (failed ? null : act(message))).catch(error => { failed = true; post({failed: String(error?.message ?? error)}); });
        return before;
    };
}

if (typeof WorkerGlobalScope !== 'undefined' && globalThis instanceof WorkerGlobalScope) {
    const take = player((message, transfer) => globalThis.postMessage(message, transfer));
    globalThis.addEventListener('message', event => take(event.data));
}
