#!/usr/bin/env python3
"""Link and run the Rust binding's tests against an installed, sanitized SDK.

The SDK's archives call the sanitizer runtime's handlers, so the test
executables link only when the binding's build script names that runtime
where the linker keeps it. This builds the tests against PREFIX and runs
them. A PREFIX that publishes no -fsanitize link option fails, since the run
would prove nothing about the runtime. The app kit must be installed in PREFIX
too (apps/kit): the binding's feature "kit" links it.

usage: check_sanitized_rust.py PREFIX [TARGET_DIR]

TARGET_DIR is cargo's target directory (default: a new one under PREFIX's
parent, named for the prefix). CARGO_NET_OFFLINE and CARGO_BUILD_JOBS are
passed on to cargo.
"""
import os
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_link_options import published  # noqa: E402


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    prefix = Path(sys.argv[1]).resolve(strict=True)
    sanitizers = [option for option in published(prefix) if option.startswith('-fsanitize=')]
    if not sanitizers:
        sys.exit(f'{prefix} publishes no -fsanitize link option: build the SDK with -DARGAND_SANITIZE=ON')
    print('sanitizer options published by the SDK:', sanitizers)
    if not (prefix / 'lib' / 'cmake' / 'ArgandKit' / 'ArgandKitConfig.cmake').is_file():
        sys.exit(f'{prefix} has no app kit: install apps/kit into it')
    target = Path(sys.argv[2]) if len(sys.argv) == 3 else prefix.parent / (prefix.name + '-cargo-target')
    env = dict(os.environ, ARGAND_SDK_PREFIX=str(prefix), CARGO_TARGET_DIR=str(target))
    env.setdefault('ASAN_OPTIONS', 'detect_leaks=0')
    env.setdefault('UBSAN_OPTIONS', 'halt_on_error=1:print_stacktrace=1')
    done = subprocess.run(['cargo', 'test', '--manifest-path', str(REPO / 'bindings' / 'rust' / 'Cargo.toml'),
                           '--locked', '--all-features'], env=env)
    if done.returncode:
        sys.exit(f'cargo test against the sanitized SDK failed with status {done.returncode}')
    print('the Rust tests linked and passed against the sanitized SDK')


if __name__ == '__main__':
    main()
