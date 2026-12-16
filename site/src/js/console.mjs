// What this page has said to its console, for the Gallery's Logbook to read.
//
// A page cannot read its browser's console. It can hear its own part of it:
// every console.log, info, warn, error and debug called on this page (typed
// by the visitor in the browser's console included), errors nothing caught,
// promises refused with nobody listening, what the content policy blocked,
// and the files the page loaded, which the browser reports as they arrive.
// What the browser itself prints there (a blocked request, a deprecation)
// never reaches a page, and the Logbook says so.
//
// Every call still goes to the real console. The lines are kept as text, the
// newest LINES of them, in this page's memory; none is stored or sent. An
// application reads them as the file /console/page.log:
//
//   #console SEQUENCE SECONDS_SINCE_THE_PAGE_OPENED
//   SEQUENCE \t MILLISECONDS \t HH:MM:SS \t LEVEL \t SOURCE \t TEXT
const LINES = 400, LENGTH = 400, EACH_SECOND = 100;
export const CONSOLE_FILE = '/console/page.log';

// One argument as a console shows it, without keeping or changing it. Deep
// or large values are cut; a getter that throws is said to have.
function shown(value) {
    try {
        if (typeof value === 'string') return value;
        if (value instanceof Error) return value.stack?.split('\n', 2).join(' ') || String(value);
        if (typeof value === 'function') return `function ${value.name || '(unnamed)'}`;
        if (value instanceof Element) return `<${value.tagName.toLowerCase()}${value.id ? ` id="${value.id}"` : ''}>`;
        if (typeof value !== 'object' || value === null) return String(value);
        let left = 40;
        const text = JSON.stringify(value, (key, inner) => {
            if (--left < 0) return undefined;
            if (Array.isArray(inner) && inner.length > 40) return inner.slice(0, 40);
            return typeof inner === 'bigint' ? `${inner}n` : typeof inner === 'string' ? inner.slice(0, LENGTH) : inner;
        });
        return text === undefined || text === '{}' ? Object.prototype.toString.call(value) : text;
    } catch { return '(a value that cannot be shown)'; }
}

// %s, %d, %i, %f, %o, %O take the next argument; %c takes a style and shows nothing.
export function phrase(args) {
    const rest = [...args];
    let first = '';
    if (typeof rest[0] === 'string')
        first = rest.shift().replace(/%([sdifoOc%])/g, (all, kind) => {
            if (kind === '%') return '%';
            if (!rest.length) return all;
            const value = rest.shift();
            if (kind === 'c') return '';
            if (kind === 'd' || kind === 'i') return String(Math.trunc(Number(value)));
            return kind === 'f' ? String(Number(value)) : shown(value);
        });
    return [first, ...rest.map(shown)].filter(part => part !== '').join(' ');
}

// One line of it: no control characters, no more than LENGTH characters.
// eslint-disable-next-line no-control-regex
export const plain = text => text.slice(0, LENGTH * 4).replace(/[\u0000-\u001f\u007f-\u009f\u2028\u2029]+/g, ' ').trim().slice(0, LENGTH);

export class Console {
    constructor({now = () => performance.now(), clock = () => new Date().toTimeString().slice(0, 8)} = {}) {
        this.now = now; this.clock = clock;
        this.lines = []; this.sequence = 0; this.second = -1; this.taken = 0; this.missed = 0;
        this.files = new Set(); this.due = 0;
    }
    // A page that logs without end costs a bounded amount: past EACH_SECOND
    // lines in one second the rest are counted, and the count is a line.
    add(level, source, text) {
        const at = this.now(), second = Math.floor(at / 1000);
        if (second !== this.second) {
            const missed = this.missed;
            this.second = second; this.taken = 0; this.missed = 0;
            if (missed) this.keep(at, 'warn', 'logbook', `${missed} more lines in one second, not kept`);
        }
        if (++this.taken > EACH_SECOND) { this.missed++; return; }
        this.keep(at, level, source, text);
    }
    keep(at, level, source, text) {
        this.lines.push(`${++this.sequence}\t${Math.round(at)}\t${this.clock()}\t${level}\t${plain(source).slice(0, 32)}\t${plain(text)}`);
        if (this.lines.length > LINES) this.lines.shift();
        this.write();
    }
    text() { return `#console ${this.sequence} ${Math.round(this.now() / 1000)}\n${this.lines.join('\n')}${this.lines.length ? '\n' : ''}`; }
    // Into every application that reads it, at most ten times a second.
    write() {
        if (this.due || !this.files.size) return;
        this.due = setTimeout(() => { this.due = 0; for (const files of this.files) files.set(CONSOLE_FILE, this.text()); }, 100);
    }
    attach(files) {
        files.dirs.add('/console');
        files.set(CONSOLE_FILE, this.text());
        this.files.add(files);
    }
    // Listen to a page: its console object, its errors and what it loads.
    listen(page) {
        const {console: real} = page;
        for (const level of ['log', 'info', 'warn', 'error', 'debug']) {
            const call = real[level];
            if (typeof call !== 'function') continue;
            const heard = (...args) => {
                // The real console first: what happens here never costs the caller its line.
                call.apply(real, args);
                try { this.add(level, 'console', phrase(args)); } catch { /* nothing to show */ }
            };
            real[level] = heard;
        }
        const here = url => { try { const u = new URL(url, page.location.href); return u.origin === page.location.origin ? u.pathname : u.host; } catch { return ''; } };
        page.addEventListener('error', event => {
            if (event.message) this.add('error', event.filename ? `${here(event.filename).split('/').pop()}:${event.lineno}` : 'page', event.message);
        });
        page.addEventListener('unhandledrejection', event => this.add('error', 'promise', `Refused and not handled: ${shown(event.reason)}`));
        page.document?.addEventListener('securitypolicyviolation', event =>
            this.add('warn', 'policy', `${event.effectiveDirective} blocked ${event.blockedURI}`));
        try {
            new page.PerformanceObserver(list => {
                for (const entry of list.getEntries()) {
                    const size = entry.transferSize ? `, ${(entry.transferSize / 1024).toFixed(1)} KB` : entry.decodedBodySize ? ', from the cache' : '';
                    const failed = entry.responseStatus >= 400;
                    this.add(failed ? 'error' : 'info', 'loaded', `${here(entry.name)} in ${Math.round(entry.duration)} ms${size}${failed ? `, status ${entry.responseStatus}` : ''}`);
                }
            }).observe({type: 'resource', buffered: true});
        } catch { /* a browser that does not report what it loads */ }
        return this;
    }
}
