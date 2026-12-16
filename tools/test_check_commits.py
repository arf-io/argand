#!/usr/bin/env python3
"""check_commits.py against a repository made here: matching and mismatching
authors and committers, the empty range, and a range git cannot resolve."""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOL = Path(__file__).with_name('check_commits.py')
RIGHT = ('Expected Person', 'expected@example.invalid')
OTHER = ('Another Person', 'another@example.invalid')


class Repository(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.path = self.directory.name
        self.git('init', '-q')
        self.count = 0

    def tearDown(self):
        self.directory.cleanup()

    def git(self, *args, author=RIGHT, committer=RIGHT):
        env = dict(os.environ, GIT_AUTHOR_NAME=author[0], GIT_AUTHOR_EMAIL=author[1],
                   GIT_COMMITTER_NAME=committer[0], GIT_COMMITTER_EMAIL=committer[1],
                   GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_SYSTEM=os.devnull)
        done = subprocess.run(['git', '-C', self.path, '-c', 'commit.gpgsign=false', *args], env=env,
                              capture_output=True, text=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        return done.stdout.strip()

    def commit(self, author=RIGHT, committer=RIGHT):
        self.count += 1
        Path(self.path, 'file').write_text(str(self.count))
        self.git('add', 'file')
        self.git('commit', '-q', '-m', f'change {self.count}', author=author, committer=committer)
        return self.git('rev-parse', '--short', 'HEAD')

    def check(self, revision_range, expect=None, *extra):
        expect = expect or '{} <{}>'.format(*RIGHT)
        return subprocess.run([sys.executable, '-I', str(TOOL), '--expect', expect, '--range', revision_range,
                               '--repo', self.path, *extra], capture_output=True, text=True)

    def test_all_matching_passes(self):
        base = self.commit()
        self.commit()
        self.commit()
        done = self.check(f'{base}..HEAD')
        self.assertEqual(done.returncode, 0, done.stdout)
        self.assertIn('2 commits', done.stdout)

    def test_another_author_fails_and_is_named(self):
        base = self.commit()
        bad = self.commit(author=OTHER)
        good = self.commit()
        done = self.check(f'{base}..HEAD')
        self.assertEqual(done.returncode, 1)
        self.assertIn(bad, done.stdout)
        self.assertNotIn(good, done.stdout.split('commits in')[0])

    def test_another_committer_fails(self):
        base = self.commit()
        bad = self.commit(committer=OTHER)
        done = self.check(f'{base}..HEAD')
        self.assertEqual(done.returncode, 1)
        self.assertIn(bad, done.stdout)

    def test_name_and_email_must_both_match(self):
        base = self.commit()
        name_only = self.commit(author=(RIGHT[0], OTHER[1]), committer=(RIGHT[0], OTHER[1]))
        email_only = self.commit(author=(OTHER[0], RIGHT[1]), committer=(OTHER[0], RIGHT[1]))
        done = self.check(f'{base}..HEAD')
        self.assertEqual(done.returncode, 1)
        self.assertIn(name_only, done.stdout)
        self.assertIn(email_only, done.stdout)

    def test_commits_before_the_range_are_not_judged(self):
        self.commit(author=OTHER, committer=OTHER)
        base = self.commit()
        self.commit()
        self.assertEqual(self.check(f'{base}..HEAD').returncode, 0)

    def test_empty_range_passes(self):
        self.commit()
        done = self.check('HEAD..HEAD')
        self.assertEqual(done.returncode, 0)
        self.assertIn('0 commits', done.stdout)

    def test_unresolvable_range_fails_with_status_2(self):
        self.commit()
        done = self.check('0123456789abcdef0123456789abcdef01234567..HEAD')
        self.assertEqual(done.returncode, 2)
        self.assertIn('cannot read', done.stderr)

    def test_a_range_with_an_empty_side_fails_with_status_2(self):
        self.commit()
        for revision_range in ('..HEAD', 'HEAD..', 'HEAD', 'HEAD...HEAD'):
            done = self.check(revision_range, None, '--min', '1')
            self.assertEqual(done.returncode, 2, revision_range)

    def test_min_fails_an_empty_range(self):
        self.commit()
        self.assertEqual(self.check('HEAD..HEAD', None, '--min', '1').returncode, 1)
        base = self.commit()
        self.commit()
        self.assertEqual(self.check(f'{base}..HEAD', None, '--min', '1').returncode, 0)
        self.assertEqual(self.check(f'{base}..HEAD', None, '--min', '2').returncode, 1)

    def test_a_rewound_branch_has_nothing_to_judge_when_the_flag_says_so(self):
        # A forced push moved the branch from its old tip back to an older commit: base is the old tip.
        older = self.commit(author=OTHER, committer=OTHER)
        old_tip = self.commit()
        self.assertEqual(self.check(f'{old_tip}..{older}', None, '--min', '1').returncode, 1)
        done = self.check(f'{old_tip}..{older}', None, '--min', '1', '--allow-empty')
        self.assertEqual(done.returncode, 0, done.stdout)
        self.assertIn('behind the base', done.stdout)

    def test_a_head_already_on_the_base_line_has_nothing_to_judge_when_the_flag_says_so(self):
        # The merge base of a pushed main-line head with the main line is the head itself.
        self.commit()
        head = self.commit()
        self.git('branch', '-f', 'main-line', head)
        base = self.git('merge-base', 'main-line', head)
        self.assertEqual(self.check(f'{base}..{head}', None, '--min', '1').returncode, 1)
        done = self.check(f'{base}..{head}', None, '--min', '1', '--allow-empty')
        self.assertEqual(done.returncode, 0, done.stdout)
        self.assertIn('the head is the base', done.stdout)

    def test_the_flag_does_not_excuse_an_unresolvable_or_one_sided_range(self):
        self.commit()
        for revision_range in ('0123456789abcdef0123456789abcdef01234567..HEAD', '..HEAD', 'HEAD..'):
            done = self.check(revision_range, None, '--min', '1', '--allow-empty')
            self.assertEqual(done.returncode, 2, revision_range)

    def test_a_rewind_that_adds_commits_is_judged_on_those_commits(self):
        self.commit()
        fork = self.commit()
        old_tip = self.commit()
        self.git('checkout', '-q', '-b', 'rewritten', fork)
        bad = self.commit(committer=OTHER)
        done = self.check(f'{old_tip}..{bad}', None, '--min', '1', '--allow-empty', '--check', 'committer')
        self.assertEqual(done.returncode, 1)
        self.assertIn(bad, done.stdout)

    def test_the_flag_does_not_lower_min_for_a_range_with_commits(self):
        base = self.commit()
        self.commit()
        done = self.check(f'{base}..HEAD', None, '--min', '2', '--allow-empty')
        self.assertEqual(done.returncode, 1)

    def test_no_address_is_printed(self):
        base = self.commit()
        self.commit(author=OTHER, committer=OTHER)
        done = self.check(f'{base}..HEAD')
        self.assertEqual(done.returncode, 1)
        self.assertNotIn('example.invalid', done.stdout + done.stderr)
        self.assertNotIn(OTHER[0], done.stdout + done.stderr)

    def test_check_committer_ignores_the_author(self):
        base = self.commit()
        self.commit(author=OTHER)
        self.assertEqual(self.check(f'{base}..HEAD', None, '--check', 'committer').returncode, 0)
        self.assertEqual(self.check(f'{base}..HEAD', None, '--check', 'author').returncode, 1)
        self.assertEqual(self.check(f'{base}..HEAD').returncode, 1)

    def test_check_committer_still_fails_a_foreign_committer(self):
        base = self.commit()
        self.commit(committer=OTHER)
        self.assertEqual(self.check(f'{base}..HEAD', None, '--check', 'committer').returncode, 1)


if __name__ == '__main__':
    unittest.main()
