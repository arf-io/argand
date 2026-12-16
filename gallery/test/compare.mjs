import {execFileSync} from 'node:child_process';
import {readFileSync} from 'node:fs';
import {join} from 'node:path';

const RUNNER = {core: 'scene_json', window: 'scene_json_window', sky: 'scene_json_sky', weather: 'scene_json_weather',
                float: 'scene_json_float'};

// The native scene-json runner's dump of a catalogue entry at timeMs,
// with the entry's runner build and dump style.
export function nativeDump(runners, repo, entry, timeMs, scratch) {
    const out = join(scratch, `${entry.id}-${timeMs}.tsv`);
    const args = [join(repo, entry.source ?? entry.document), '--time', String(timeMs), '--dump', out];
    if (entry.check.dumpStyle === 'lead') args.push('--dump-style', 'lead');
    // The catalog command vocabulary's runner is built from catalog/ (catalog/README.md).
    const runner = entry.check.runner === 'catalog' ?
        process.env.CATALOG_RUN ?? join(repo, 'build-catalog', 'catalog_run') : join(runners, RUNNER[entry.check.runner]);
    if (entry.check.runner === 'catalog') args.splice(args.indexOf('--time') + 1, 1, String(timeMs * 1000));
    execFileSync(runner, args, {stdio: ['ignore', 'ignore', 'pipe']});
    return readFileSync(out, 'utf8');
}

// Cell dumps compared field by field: the runner separates a cell's five
// fields by tabs, examples by spaces.
export function differing(a, b) {
    const x = a.trimEnd().split('\n'), y = b.trimEnd().split('\n');
    const out = [];
    for (let i = 0; i < Math.max(x.length, y.length); i++)
        if ((x[i] ?? '').split(/\s+/).join(' ') !== (y[i] ?? '').split(/\s+/).join(' ')) out.push(i);
    return {cells: x.length, differing: out, first: out.slice(0, 3).map(i => [x[i], y[i]])};
}
