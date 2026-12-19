#!/usr/bin/env python3
"""Check that the bindings' build scripts carry an installed SDK's link options.

An SDK built with sanitizers publishes -fsanitize=... as a link option of
Argand::argand. A binding that links the archives itself has to repeat
it, or the link fails on the runtime's symbols. For the prefix given, this
reads the published options and checks that the Go configuration tool and the
Python build script pass every one on. (The Rust build script is exercised by
Argand Stage's Rust export tests.) An SDK with no link options passes trivially.

The Python build script imports cffi, so run this with an interpreter that has it.

usage: check_link_options.py PREFIX
"""
import os
import re
import shlex
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]


def published(prefix):
    options = []
    for path in Path(prefix).glob('lib*/cmake/Argand/ArgandTargets.cmake'):
        text = path.read_text()
        block = re.search(r'add_library\(Argand::argand .*?\n\)', text, re.S)
        found = re.search(r'INTERFACE_LINK_OPTIONS "([^"]*)"', block.group(0) if block else text)
        if found:
            options += [o for o in found.group(1).split(';') if o]
    return options


def lacking(options, carried):
    """The published options a binding's link flags do not carry."""
    return [option for option in options if option not in carried]


def main():
    prefix = Path(sys.argv[1]).resolve(strict=True)
    options = published(prefix)
    print('link options published by the SDK:', options or 'none')
    env = dict(os.environ, ARGAND_SDK_PREFIX=str(prefix))
    config = subprocess.run(['go', 'run', './cmd/argand-config', '-prefix', str(prefix), '-components', 'graph,spatial'],
                            cwd=REPO / 'bindings' / 'go', env=env, capture_output=True, text=True)
    if config.returncode:
        sys.exit('argand-config failed:\n' + config.stderr)
    flags = []
    for line in config.stdout.splitlines():
        if line.startswith('export CGO_LDFLAGS='):
            flags = shlex.split(shlex.split(line[len('export '):])[0].split('=', 1)[1])
    missing = lacking(options, flags)
    if missing:
        sys.exit(f'Go: CGO_LDFLAGS lacks {missing}: {flags}')
    print('Go carries them')
    sys.path.insert(0, str(REPO / 'bindings' / 'python'))
    os.environ['ARGAND_SDK_PREFIX'] = str(prefix)
    os.environ['ARGAND_PYTHON_COMPONENTS'] = 'graph,spatial'
    try:
        import build_ffi
    except ImportError as error:
        sys.exit(f'{error}: the Python build script needs cffi, so run this with an interpreter that has it '
                 '(the virtual environment the Python package is installed in)')
    *_, link_options = build_ffi.resolve_sdk(Path(build_ffi.__file__).resolve().parent, build_ffi.components())
    missing = lacking(options, link_options)
    if missing:
        sys.exit(f'Python: the build lacks {missing}: {link_options}')
    print('Python carries them')


if __name__ == '__main__':
    main()
