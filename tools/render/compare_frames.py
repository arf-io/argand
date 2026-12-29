"""Compare native Gallery and scene example cell dumps from two local commits on Linux CI.

python3 tools/render/compare_frames.py BASE HEAD --output build-frame-comparison

The output directory must be new. It retains both exports, installs and dumps on failure.
"""
import argparse
import filecmp
import json
import os
from pathlib import Path
import re
import stat
import subprocess
import sys
import tarfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/scenes'))
from check_documents import STREAMS

SIZES = ('80x24', '120x36', '200x56')
STREAM_RUNNERS = {row[2]: row[8] for row in STREAMS if len(row) > 8}
# Both feeds display wall time. Tidewatch also reads a monotonic clock between
# samples. Give just these two feeds the same clock inputs in both builds.
CLOCK_SOURCE = """#define _POSIX_C_SOURCE 200809L
#include <time.h>
time_t sample_time(time_t *out) {
    time_t value = 1704067200;
    if (out) *out = value;
    return value;
}
int sample_clock(clockid_t id, struct timespec *out) {
    (void)id;
    *out = (struct timespec){.tv_sec = 1};
    return 0;
}
"""

# tarfile's own 'data' extraction filter, where this Python has it (3.12, and the releases of 3.8 to 3.11 that took
# the fix; 3.11.2 did not). unpack() makes its own checks on every version and adds the filter where it exists.
STANDARD_FILTER = hasattr(tarfile, 'data_filter')


def refusal(member, root):
    """Why an archive member may not be written under root (a resolved path), or None when it may.

    A source archive holds files, directories and symbolic links that stay inside the tree. Everything else is
    refused: a name that is absolute or climbs with '..', a name that lands outside root through a link written
    earlier, a link whose target is absolute or leaves root, a hard link, a device, a FIFO."""
    name = member.name
    if not name or name.startswith(('/', os.sep)) or os.path.isabs(name):
        return 'an absolute name'
    if '..' in name.replace(os.sep, '/').split('/'):
        return "a name with '..'"
    target = os.path.realpath(os.path.join(root, name))
    if target != root and os.path.commonpath([root, target]) != root:
        return 'a name outside the destination'
    if member.issym():
        link = member.linkname
        if not link or link.startswith(('/', os.sep)) or os.path.isabs(link):
            return 'a link to an absolute path'
        aimed = os.path.realpath(os.path.join(os.path.dirname(target), link))
        if aimed != root and os.path.commonpath([root, aimed]) != root:
            return 'a link out of the destination'
        return None
    if member.isdir() or member.isreg():
        return None
    return 'a hard link' if member.islnk() else 'not a file, a directory or a symbolic link'


def unpack(stream, destination, standard=STANDARD_FILTER):
    """Write the tar archive read from stream under destination, one member at a time as it arrives.

    Any member refusal() names stops the extraction with ValueError before that member is written. What is written
    belongs to the caller and carries no set-id, sticky or group and other write bits."""
    root = os.path.realpath(destination)
    more = {'filter': 'data'} if standard else {}
    with tarfile.open(fileobj=stream, mode='r|') as files:
        for member in files:
            why = refusal(member, root)
            if why:
                raise ValueError(f'archive member refused, {why}: {member.name!r}')
            member.mode &= ~(stat.S_ISUID | stat.S_ISGID | stat.S_ISVTX | stat.S_IWGRP | stat.S_IWOTH) & 0o7777
            member.uid, member.gid, member.uname, member.gname = os.getuid(), os.getgid(), '', ''
            files.extract(member, root, **more)


def build(ref, work):
    source = work / 'source'
    source.mkdir(parents=True)
    sha = subprocess.check_output(['git', 'rev-parse', '--verify', '--end-of-options',
                                   ref + '^{commit}'], cwd=ROOT, text=True).strip()
    print(f'Building {sha} in {work}', flush=True)
    # Only tracked files from the named revision enter the build.
    with subprocess.Popen(['git', 'archive', sha], cwd=ROOT, stdout=subprocess.PIPE) as archive:
        unpack(archive.stdout, source)
        if archive.wait():
            raise RuntimeError(f'git archive failed for {sha}')
    prefix = work / 'install'
    def configure(directory, src, *options):
        subprocess.run(['cmake', '-S', src, '-B', directory, '-DCMAKE_BUILD_TYPE=Release',
                        f'-DCMAKE_PREFIX_PATH={prefix}', *options], check=True)
    sdk = work / 'sdk'
    configure(sdk, source, '-DBUILD_TESTING=OFF', '-DARGAND_BUILD_EXAMPLES=OFF')
    subprocess.run(['cmake', '--build', sdk, '-j', '2'], check=True)
    subprocess.run(['cmake', '--install', sdk, '--prefix', prefix], check=True)
    harness = work / 'harness'
    harness.mkdir()
    (harness / 'clock.c').write_text(CLOCK_SOURCE)
    (harness / 'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.20)
project(FrameComparison LANGUAGES C)
add_subdirectory(../source/apps apps)
set(exhibits "${CMAKE_CURRENT_SOURCE_DIR}/../source/apps/exhibits")
set_property(SOURCE "${exhibits}/departures/feed.c" "${exhibits}/tidewatch/feed.c"
    TARGET_DIRECTORY argand_exhibits APPEND PROPERTY COMPILE_DEFINITIONS
    time=sample_time clock_gettime=sample_clock DEPARTURES_SIMULATED_CLOCK)
target_sources(argand-gallery PRIVATE clock.c)
''')
    apps = work / 'apps'
    configure(apps, harness)
    subprocess.run(['cmake', '--build', apps, '-j', '2', '--target', 'argand-gallery'], check=True)
    scene = work / 'scene'
    configure(scene, source / 'examples/scene-json')
    subprocess.run(['cmake', '--build', scene, '-j', '2'], check=True)
    return source, apps / 'apps/gallery/argand-gallery', scene


def capture(ref, work):
    source, gallery, runners = build(ref, work)
    dumps = work / 'dumps'
    env = dict(os.environ, LC_ALL='C', TZ='UTC', ARGAND_KIT_ZONE='UTC', ARGAND_KIT_ANONYMOUS='1', TIDEWATCH_DEMO='1')
    env.pop('ARGAND_OBJ', None)
    exhibits = (source / 'apps/exhibits/ORDER').read_text().splitlines()
    for size in SIZES:
        dest = dumps / size / 'gallery'
        dest.mkdir(parents=True)
        for name in (name for name in exhibits if re.fullmatch(r'[a-z][a-z0-9_]*', name)):
            script = work / 'gallery.script'
            script.write_text(f'wait 250\ndump {name}-250.cells\nwait 750\ndump {name}-1000.cells\n')
            subprocess.run([gallery, '--exhibit', name, '--inside', '--size', size, '--script', script],
                           cwd=dest, env=env, check=True)
            for t in (250, 1000):
                require_dump(dest / f'{name}-{t}.cells', size)
        for doc in documents(source):
            folder = dumps / size / doc.relative_to(source).parent
            folder.mkdir(parents=True, exist_ok=True)
            runner = runners / STREAM_RUNNERS.get(doc.name, 'scene_json')
            if doc.name == 'simulation-full.json':
                runner = runners / 'scene_json_float'
            restore = []
            if doc.name == 'part2.json':
                snapshot = work / 'part1.snapshot'
                subprocess.run([runner, doc.with_name('part1.json'), '--size', size, '--snapshot', snapshot],
                               cwd=source, env=env, check=True)
                restore = ['--restore', snapshot]
            data = json.loads(doc.read_text())
            steps = data['steps'] if isinstance(data, dict) else data
            last = max([s.get('advance', 0) for s in steps if isinstance(s, dict)] +
                       [data.get('timeUs', 0) if isinstance(data, dict) else 0])
            start = (last + 999) // 1000
            for ms in (start, start + 1000):
                path = folder / f'{doc.stem}-{ms}.cells'
                subprocess.run([runner, doc, '--size', size, '--time', str(ms), '--dump', path, *restore],
                               cwd=source, env=env, check=True)
                require_dump(path, size)
    return dumps


def documents(source):
    """The scene documents of a tree. A test of a screen lies beside its document and is none."""
    return sorted(p for p in (source / 'examples/scene-json').rglob('*.json') if not p.name.endswith('.test.json'))


def require_dump(path, size):
    columns, rows = map(int, size.split('x'))
    with path.open('rb') as stream:
        if sum(1 for _ in stream) != columns * rows:
            raise ValueError(f'incomplete {size} dump: {path}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base')
    parser.add_argument('head')
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    base = capture(args.base, out / 'base')
    head = capture(args.head, out / 'head')
    paths = [{p.relative_to(d) for p in d.rglob('*.cells')} for d in (base, head)]
    compared = 0
    errors = []
    for p in sorted(paths[0] | paths[1]):
        if p not in paths[0] or p not in paths[1]:
            errors.append(f'missing on one revision: {p}')
        else:
            compared += 1
            if not filecmp.cmp(base / p, head / p, shallow=False):
                errors.append(f'byte mismatch: {p}')
    print(*errors, sep='\n')
    print(f'{compared} dump pairs compared, {len(errors)} differences')
    return int(not compared or bool(errors))


if __name__ == '__main__':
    sys.exit(main())
