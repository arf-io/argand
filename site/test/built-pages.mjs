// The pages of a built site as they are served: no link leads to the site by its own full address, which would take a
// visitor of a copy of it somewhere else, and an address-like word in code carries the marks that keep Cloudflare from
// writing it anew as an e-mail address.
//   node site/test/built-pages.mjs DIST_DIR
// Exits 1 with the pages when a check fails.
import {readFileSync, readdirSync, existsSync} from 'node:fs';
import {join, relative} from 'node:path';
import {ADDRESS} from '../pages.mjs';
import {guardAddresses} from '../docs-html.mjs';

const dist = process.argv[2] ?? 'dist-site', failures = [];
const pages = readdirSync(dist, {recursive: true, withFileTypes: true}).filter(f => f.isFile() && f.name.endsWith('.html')).map(f => join(f.parentPath, f.name));
let links = 0, marked = 0;
for (const file of pages) {
    const name = relative(dist, file), html = readFileSync(file, 'utf8').replace(/<(script|style)\b[^>]*>[\s\S]*?<\/\1>/g, '');
    for (const [tag, address] of html.matchAll(/<[a-z][^>]*?\s(?:href|src|action)="([^"]*)"[^>]*>/g)) {
        ++links;
        if (/^<link rel="canonical"/.test(tag)) continue;
        if (address.startsWith(ADDRESS.replace(/\/$/, '')) || address.startsWith(ADDRESS.replace(/^https:|\/$/g, ''))) failures.push(`${name}: ${tag}`);
    }
    if (guardAddresses(html) !== html) failures.push(`${name}: a word like an address in code has no marks`);
    marked += html.split('<!--email_off-->').length - 1;
}
if (!pages.length || !existsSync(join(dist, 'index.html'))) failures.push(`${dist} holds no site`);
for (const failure of failures) console.log(`FAIL ${failure}`);
console.log(`${pages.length} pages, ${links} links, ${marked} words marked, ${failures.length} failed`);
process.exit(failures.length ? 1 : 0);
