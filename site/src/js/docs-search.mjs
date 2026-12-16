// The search the documentation palette runs over the index the build writes
// (docs/search.json): [{p: slug, t: title, g: group, s: [[id, heading, text]]}].
// No browser is needed, so the tests run it as it is.
export const words = query => query.toLowerCase().split(/[^\p{L}\p{N}_]+/u).filter(Boolean);

// Pages, then their sections; a hit is scored by where the words are found.
export function search(pages, query, limit = 24) {
    const terms = words(query);
    if (!terms.length) return [];
    const hits = [];
    for (const page of pages) {
        const title = page.t.toLowerCase();
        for (const [id, heading, text] of page.s) {
            const h = heading.toLowerCase(), body = text.toLowerCase();
            let score = 0, ok = true;
            for (const term of terms) {
                const inTitle = title.includes(term), inHead = h.includes(term), inBody = body.includes(term);
                if (!inTitle && !inHead && !inBody) { ok = false; break; }
                score += (inTitle ? (id ? 1 : 6) : 0) + (inHead ? 10 : 0) + (inBody ? 2 : 0) + (h.startsWith(term) || (!id && title.startsWith(term)) ? 4 : 0);
            }
            if (!ok) continue;
            if (!id) score += 3;                   // the page itself
            if (h === query.toLowerCase().trim()) score += 12;
            hits.push({page, id, heading, text, score});
        }
    }
    hits.sort((a, b) => b.score - a.score || a.page.t.localeCompare(b.page.t));
    // One hit per page and heading is already unique; keep at most 4 sections of a page so one page cannot fill the list.
    const per = new Map();
    return hits.filter(hit => { const n = (per.get(hit.page.p) ?? 0) + 1; per.set(hit.page.p, n); return n <= 4; }).slice(0, limit);
}

export function snippet(text, terms) {
    const low = text.toLowerCase();
    const at = Math.min(...terms.map(t => low.indexOf(t)).filter(i => i >= 0), text.length);
    const from = Math.max(0, at - 40);
    return (from > 0 ? '… ' : '') + text.slice(from, from + 170) + (from + 170 < text.length ? ' …' : '');
}

