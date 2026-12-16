#!/usr/bin/env python3
"""The catalog reset op: every catalog object is removed, the shell stays, the
seed is replaced when one is given, the prompt's record stays on request, and
a seed outside 0..4294967295 or not an integer is refused."""
import json
import os
import subprocess
import sys
import tempfile

runner = sys.argv[1]
work = tempfile.mkdtemp(prefix='catalog-reset-')


def run(commands, seed=5):
    document = os.path.join(work, 'doc.json')
    info = os.path.join(work, 'info.json')
    with open(document, 'w') as f:
        json.dump({'seed': seed, 'commands': commands}, f)
    done = subprocess.run([runner, document, '--info', info], capture_output=True, text=True, timeout=120)
    elements = {}
    if done.returncode == 0:
        with open(info) as f:
            elements = {e['id']: e for e in json.load(f)['elements']}
    return done, elements


def check(condition, what):
    if not condition:
        print('FAILED:', what)
        sys.exit(1)


made = [{'op': 'widget', 'id': 1, 'kind': 'donut', 'x': 4, 'y': 3, 'width': 28, 'height': 12},
        {'op': 'environment', 'stars': 10}, {'op': 'resize', 'width': 100, 'height': 30},
        {'op': 'prompt', 'active': True}]
done, before = run(made)
check(done.returncode == 0, 'the setup commands run: ' + done.stderr)
records = lambda elements: sorted(i for i, e in elements.items() if e['op'].startswith('catalog.') and e['op'] not in ('catalog.shell', 'catalog.screen-followed'))
check(records(before), 'there is something to reset')

done, after = run(made + [{'op': 'reset'}])
check(done.returncode == 0, 'reset runs: ' + done.stderr)
check(records(after) == [], 'reset removed every catalog record: ' + str(records(after)))
check('old.shell' in after and 'shell.prompt' in after, 'the shell stays')
check(after['old.shell']['args']['seed'] == 5, 'the seed is kept when none is given')

done, after = run(made + [{'op': 'reset', 'seed': 77}])
check(done.returncode == 0 and after['old.shell']['args']['seed'] == 77, 'reset replaces the seed')

done, after = run(made + [{'op': 'reset', 'preservePrompt': True}])
check(done.returncode == 0, 'reset with preservePrompt runs: ' + done.stderr)
kept = records(after)
check(kept and all(after[i]['op'].startswith('catalog.prompt') for i in kept), 'only the prompt stays: ' + str(kept))

# The world is as it was made: the same commands after a reset give the same elements as without it.
done, again = run(made + [{'op': 'reset'}] + made)
check(done.returncode == 0 and records(again) == records(before), 'a reset world takes the same commands again')

for bad in (-1, 1.5, 4294967296):
    done, _ = run([{'op': 'reset', 'seed': bad}])
    check(done.returncode != 0 and 'seed' in done.stderr, f'seed {bad} is refused: {done.stderr!r}')
print('catalog reset ok')
