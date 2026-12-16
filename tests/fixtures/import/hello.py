#!/usr/bin/env python3
"""A hand-written screen in Python: triple quotes, f-strings, % and .format,
read without running it. '{"op":"label"}' in a docstring is no command."""
import sys

from nocturne.scene import Scene

TITLE = "Harbour"

# The page, in a raw string, and the caption in two literals side by side.
PAGE = r'{"op":"box","id":"page","kind":"column"}'
CAPTION = ('{"op":"label","id":"caption",'
           '"parent":"page","foreground":"#e8e0d0","text":"tide \u00b7 12 m"}')

SCENE = """[
  {"op": "label", "id": "note", "parent": "page", "foreground": "#e8e0d0", "text": "triple"}
]"""


def main():
    scene = Scene()
    scene.command(PAGE)
    scene.command(CAPTION)
    scene.command(SCENE)
    scene.command(f'{{"op":"label","id":"title","parent":"page","foreground":"#e8e0d0","text":"{TITLE}"}}')
    level = len(sys.argv)
    scene.command('{"op":"label","id":"level","parent":"page","foreground":"#e8e0d0","tabStop":%d,"text":"at %d%%"}' % (level, level))
    scene.command('{{"op":"label","id":"{name}","parent":"page","foreground":"#e8e0d0","text":"{}"}}'.format("one two", name="spliced"))
    scene.command(f"{{\"op\":\"label\",\"id\":\"nested\",\"parent\":\"page\",\"foreground\":\"#e8e0d0\",\"text\":\"{ {'k': 'v'}["k"] }\"}}")
    data = rb'\x00 not text'
    return data


if __name__ == "__main__":
    main()
