#!/usr/bin/env python3
"""A document that names its palette, and parts of it that name no color: argand-play draws them in that palette.
palette_test.py ARGAND-PLAY"""
import json
import os
import subprocess
import sys
import tempfile

PLAY = os.path.abspath(sys.argv[1])
TEXT = {None: 0xb7b8d2, 'velvet': 0xb7b8d2}      # the role `text`; the others are asked of the SDK's own components

with tempfile.TemporaryDirectory(prefix='argand palette ') as top:
    path, dump = os.path.join(top, 'screen.json'), os.path.join(top, 'out.cells')

    def ink(document):
        """The color of the first letter on the screen."""
        with open(path, 'w') as file:
            json.dump(document, file)
        ran = subprocess.run([PLAY, path, '--size', '20x4', '--seconds', '0.2', '--dump', dump], capture_output=True, stdin=subprocess.DEVNULL, timeout=120)
        assert ran.returncode == 0, ran
        with open(dump) as file:
            for line in file:
                cell = line.split()
                if cell[2] != '32':
                    return int(cell[3])
        raise AssertionError('nothing is seen')

    label = {'op': 'label', 'id': 'a', 'text': 'words'}
    placed = {'format': 'argand.pack.v2', 'name': 'own', 'title': 'Own', 'version': '1.0.0', 'description': 'One word.',
              'components': [{'name': 'word', 'title': 'Word', 'description': 'A word.', 'size': [9, 1], 'params': {}, 'commands': [{'op': 'label', 'id': '$id', 'text': 'words', 'foreground': '$text'}]}]}
    pack = os.path.join(top, 'own.json')
    with open(pack, 'w') as file:
        json.dump(placed, file)
    for palette in ('tidal', 'desert', 'moss'):
        told = json.loads(subprocess.run([PLAY, '--expand', pack, 'word', 'a', palette], capture_output=True, check=True, timeout=120).stdout)
        TEXT[palette] = int(told['commands'][0]['foreground'][1:7], 16)
    assert len(set(TEXT.values())) == 4, TEXT
    for palette, wanted in TEXT.items():
        words = {} if palette is None else {'palette': palette}
        for steps in ([label], [[label]], [[], [label]], [[label], []], [[{'op': 'box', 'id': 'top'}], [{**label, 'parent': 'top'}]]):
            assert ink({**words, 'steps': steps}) == wanted, (palette, steps, hex(wanted))
        assert ink({**words, 'steps': [{**label, 'foreground': '#123456'}]}) == 0x123456, palette
    assert ink([label]) == TEXT[None]
    # A list within a list within the steps is no step.
    with open(path, 'w') as file:
        json.dump({'steps': [[[label]]]}, file)
    refused = subprocess.run([PLAY, path, '--size', '20x4', '--seconds', '0.2', '--dump', dump], capture_output=True, stdin=subprocess.DEVNULL, timeout=120)
    assert refused.returncode != 0 and b'Command object required' in refused.stderr, refused
    # A document that has no commands is still one.
    for steps in ([], [[]], [[], []]):
        with open(path, 'w') as file:
            json.dump({'palette': 'tidal', 'steps': steps}, file)
        assert subprocess.run([PLAY, path, '--size', '20x4', '--seconds', '0.2', '--dump', dump], capture_output=True, stdin=subprocess.DEVNULL, timeout=120).returncode == 0, steps
print('parts without a color are in the palette of their document')
