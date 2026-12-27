#!/usr/bin/env python3
"""argand-play --check: the parts of a document that nobody sees are named, and a screen without any is good at each size.
check_test.py ARGAND-PLAY"""
import json
import os
import subprocess
import sys
import tempfile

PLAY = os.path.abspath(sys.argv[1])


def play(*arguments):
    ran = subprocess.run([PLAY, *arguments], capture_output=True, stdin=subprocess.DEVNULL, timeout=120)
    return ran.returncode, ran.stdout.decode(), ran.stderr.decode()


def label(name, text, foreground='#ffffff'):
    return {'op': 'label', 'id': name, 'parent': 'page', 'text': text, 'foreground': foreground}


with tempfile.TemporaryDirectory(prefix='argand check ') as top:
    path = os.path.join(top, 'screen.json')

    def save(*parts, **words):
        with open(path, 'w') as file:
            json.dump({'title': 'Screen', **words, 'steps': [{'op': 'box', 'id': 'page', 'kind': 'column'}, *parts]}, file)

    save(label('title', 'here'), label('ghost', 'boo', '#00000000'))
    code, out, err = play(path, '--check')
    assert code == 1 and out.splitlines() == [f'Screen at {size}: "ghost" (label) draws nothing in [0,1,3,1]' for size in ('80x24', '120x36', '200x56')], (code, out, err)
    # Six rows of text in five; and a screen is never smaller than 8x4, which is what is told then.
    save(*(label(f'row{i}', 'here') for i in range(6)))
    code, out, err = play(path, '--check', '--size', '10x5')
    assert code == 1 and out.count('\n') == 1 and out.startswith('Screen at 10x5: "row') and out.endswith('(label) got no room\n'), (code, out, err)
    save(*(label(f'row{i}', 'here') for i in range(5)))
    code, out, err = play(path, '--check', '--size', '1x1')
    assert code == 1 and out.startswith('Screen at 8x4: "row') and out.endswith('(label) got no room\n'), (code, out, err)
    save(label('title', 'here'))
    code, out, err = play(path, '--check')
    assert code == 0 and out == 'Screen: every part is seen\n', (code, out, err)
    # What cannot be looked at is no pass.
    for arguments, status, words in (([path, '--check', '--size', '10'], 2, '--size takes'), ([path, '--check', '--size', '10x0'], 2, '--size takes'), ([path + 'x.json', '--check'], 1, 'is not there')):
        code, out, err = play(*arguments)
        assert code == status and words in err, (arguments, code, out, err)
    save({'op': 'nope'})
    code, out, err = play(path, '--check')
    assert code == 1 and 'every part is seen' not in out and err, (code, out, err)
print('the check names what nobody sees')
