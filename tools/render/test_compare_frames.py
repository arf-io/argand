#!/usr/bin/env python3
"""compare_frames.py's archive extraction, on archives written here: what a source archive holds is written, and
every member that could write or point outside the destination is refused before it is written."""
import io
import os
import stat
import sys
import tarfile
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import compare_frames


def archive(*members):
    """A tar archive in memory. A member is (name, type, more): more is the bytes of a file, the target of a link,
    or the mode of anything else."""
    data = io.BytesIO()
    with tarfile.open(fileobj=data, mode='w') as out:
        for name, kind, more in members:
            info = tarfile.TarInfo(name)
            info.type = kind
            info.mode = 0o755 if kind == tarfile.DIRTYPE else 0o644
            body = None
            if kind == tarfile.REGTYPE:
                body, info.mode = more if isinstance(more, tuple) else (more, 0o644)
                info.size = len(body)
            elif kind in (tarfile.SYMTYPE, tarfile.LNKTYPE):
                info.linkname = more
            out.addfile(info, io.BytesIO(body) if body is not None else None)
    data.seek(0)
    return data


# Both ways unpack() runs: with its own checks alone, as on a Python without tarfile's filter, and with the filter.
WAYS = [False] + ([True] if compare_frames.STANDARD_FILTER else [])


class Unpack(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.top = Path(os.path.realpath(self.temporary.name))

    def room(self, way):
        """A new destination with a neighbour beside it, where an escaping member would land."""
        base = self.top / f'way-{int(way)}-{len(list(self.top.iterdir()))}'
        (base / 'destination').mkdir(parents=True)
        (base / 'outside').mkdir()
        return base / 'destination', base / 'outside'

    def test_a_source_archive_is_written(self):
        for way in WAYS:
            with self.subTest(standard=way):
                destination, outside = self.room(way)
                compare_frames.unpack(archive(
                    ('apps', tarfile.DIRTYPE, None),
                    ('apps/exhibits/signal/feed.go', tarfile.REGTYPE, b'package signal\n'),
                    ('apps/players/go/exhibits/signal/feed.go', tarfile.SYMTYPE, '../../../../exhibits/signal/feed.go'),
                    ('tools/run.sh', tarfile.REGTYPE, (b'#!/bin/sh\n', 0o755)),
                    ('tools/loose', tarfile.REGTYPE, (b'x', 0o6777)),
                    ('empty', tarfile.REGTYPE, b'')), destination, standard=way)
                self.assertEqual((destination / 'apps/exhibits/signal/feed.go').read_bytes(), b'package signal\n')
                link = destination / 'apps/players/go/exhibits/signal/feed.go'
                self.assertTrue(link.is_symlink())
                self.assertEqual(os.readlink(link), '../../../../exhibits/signal/feed.go')
                self.assertEqual(link.read_bytes(), b'package signal\n')
                self.assertEqual(stat.S_IMODE((destination / 'tools/run.sh').stat().st_mode) & 0o700, 0o700)
                self.assertFalse(stat.S_IMODE((destination / 'apps/exhibits/signal/feed.go').stat().st_mode) & 0o111)
                loose = stat.S_IMODE((destination / 'tools/loose').stat().st_mode)
                self.assertFalse(loose & (stat.S_ISUID | stat.S_ISGID | stat.S_ISVTX | stat.S_IWGRP | stat.S_IWOTH))
                self.assertEqual((destination / 'empty').read_bytes(), b'')
                self.assertEqual(list(outside.iterdir()), [])

    def refused(self, why, *members, prepare=None):
        for way in WAYS:
            with self.subTest(standard=way, members=[m[0] for m in members]):
                destination, outside = self.room(way)
                if prepare:
                    prepare(destination, outside)
                with self.assertRaises(ValueError) as raised:
                    compare_frames.unpack(archive(('kept.txt', tarfile.REGTYPE, b'kept'), *[
                        (name.replace('OUTSIDE', str(outside)), kind,
                         more.replace('OUTSIDE', str(outside)) if isinstance(more, str) else more)
                        for name, kind, more in members]), destination, standard=way)
                self.assertIn(why, str(raised.exception))
                # The members before the refused one are there; nothing landed beside the destination.
                self.assertEqual((destination / 'kept.txt').read_bytes(), b'kept')
                self.assertEqual(list(outside.iterdir()), [])

    def test_an_absolute_name_is_refused(self):
        self.refused('an absolute name', ('OUTSIDE/absolute.txt', tarfile.REGTYPE, b'x'))

    def test_a_climbing_name_is_refused(self):
        self.refused("a name with '..'", ('../outside/climbed.txt', tarfile.REGTYPE, b'x'))
        self.refused("a name with '..'", ('a/b/../../../outside/climbed.txt', tarfile.REGTYPE, b'x'))
        self.refused("a name with '..'", ('..', tarfile.DIRTYPE, None))

    def test_a_link_to_an_absolute_path_is_refused(self):
        self.refused('a link to an absolute path', ('door', tarfile.SYMTYPE, 'OUTSIDE'))

    def test_a_link_out_of_the_destination_is_refused(self):
        self.refused('a link out of the destination', ('door', tarfile.SYMTYPE, '../outside'))
        self.refused('a link out of the destination', ('a/b/door', tarfile.SYMTYPE, '../../../outside'))
        # The file that would have gone through the link is never reached.
        self.refused('a link out of the destination', ('door', tarfile.SYMTYPE, '../outside'),
                     ('door/through.txt', tarfile.REGTYPE, b'x'))

    def test_a_name_through_a_link_already_there_is_refused(self):
        def door(destination, outside):
            os.symlink(outside, destination / 'door')
        self.refused('a name outside the destination', ('door/through.txt', tarfile.REGTYPE, b'x'), prepare=door)

    def test_hard_links_devices_and_fifos_are_refused(self):
        self.refused('a hard link', ('twin', tarfile.LNKTYPE, 'kept.txt'))
        for kind in (tarfile.CHRTYPE, tarfile.BLKTYPE, tarfile.FIFOTYPE):
            self.refused('not a file, a directory or a symbolic link', ('special', kind, None))


class Documents(unittest.TestCase):
    def test_tests_of_screens_are_no_documents(self):
        with tempfile.TemporaryDirectory() as top:
            folder = Path(top, 'examples/scene-json/tests')
            folder.mkdir(parents=True)
            for name in ('settings.json', 'settings.test.json', 'settings-saved.cells'):
                (folder / name).write_text('[]')
            self.assertEqual([p.name for p in compare_frames.documents(Path(top))], ['settings.json'])


if __name__ == '__main__':
    unittest.main()
