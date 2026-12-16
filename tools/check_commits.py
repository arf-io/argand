#!/usr/bin/env python3
"""Fail unless every commit in a range has the expected identity.

usage: check_commits.py --expect 'Name <email>' --range A..B [--check committer|author|both]
                        [--min N] [--allow-empty] [--repo PATH]

--check says whose identity is judged: the committer, the author, or both
(the default). A project that keeps a contributor's authorship checks the
committer. The name and the email must both match.

--min N fails a range with fewer than N commits, so a range that came out
empty because a base could not be found is not read as a pass. A range git
cannot resolve, or one with an empty side (`..B`), fails with status 2.

A range is empty exactly when B is already contained in A. Two pushes give such
a range and introduce nothing to judge: a forced push that rewinds a branch (B
is an older commit on the line A was on), and a push whose head is already on
the line its base was taken from (a base found as the merge base with the main
line equals the head). --allow-empty passes these, says which one it saw, and
does not excuse anything else: a range with a missing or unresolvable end still
fails with status 2, and a rewind that also adds commits is judged on the
commits it adds. Without the flag --min decides, and an empty range fails it.

Only short hashes and which field differs are printed: the identities of
other people are not written into logs.
"""
import argparse
import subprocess
import sys


def commits(repo, revision_range):
    left, dots, right = revision_range.partition('..')
    if not dots or not left or not right or right.startswith('.') or '...' in revision_range:
        print(f'check_commits: {revision_range!r} is not a range A..B with both ends named', file=sys.stderr)
        sys.exit(2)
    run = subprocess.run(['git', '-C', repo, 'log', '--format=%h%x09%an <%ae>%x09%cn <%ce>', revision_range, '--'],
                         capture_output=True, text=True)
    if run.returncode:
        print(f'check_commits: git cannot read {revision_range}: {run.stderr.strip()}', file=sys.stderr)
        sys.exit(2)
    return [line.split('\t') for line in run.stdout.splitlines()]


def contained(repo, left, right):
    """Why the range left..right is empty: 'same' when the two are one commit, 'behind' when right
    is an ancestor of left (a rewind), None when it is not contained at all."""
    def rev(name):
        run = subprocess.run(['git', '-C', repo, 'rev-parse', '--verify', '--quiet', name + '^{commit}'],
                             capture_output=True, text=True)
        return run.stdout.strip() if run.returncode == 0 else None
    a, b = rev(left), rev(right)
    if a is None or b is None:
        return None
    if a == b:
        return 'same'
    ancestor = subprocess.run(['git', '-C', repo, 'merge-base', '--is-ancestor', b, a], capture_output=True)
    return 'behind' if ancestor.returncode == 0 else None


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--expect', required=True, metavar='"Name <email>"')
    parser.add_argument('--range', required=True, dest='revision_range', metavar='A..B')
    parser.add_argument('--check', choices=('committer', 'author', 'both'), default='both')
    parser.add_argument('--min', type=int, default=0, dest='minimum')
    parser.add_argument('--allow-empty', action='store_true',
                        help='pass an empty range whose head is already contained in its base (a rewind, or a head already on the base\'s line)')
    parser.add_argument('--repo', default='.')
    args = parser.parse_args()
    found = commits(args.repo, args.revision_range)
    if not found and args.allow_empty:
        left, _, right = args.revision_range.partition('..')
        why = contained(args.repo, left, right)
        if why:
            print(f'0 commits in {args.revision_range}: ' + (
                'the head is the base, so nothing is new' if why == 'same' else
                'the head is behind the base (a rewound branch), so nothing is new'))
            return 0
    wrong = []
    for short, author, committer in found:
        fields = [name for name, value in (('author', author), ('committer', committer))
                  if args.check in (name, 'both') and value != args.expect]
        if fields:
            wrong.append((short, fields))
    for short, fields in wrong:
        print(f'{short}  {" and ".join(fields)} differ{"s" if len(fields) == 1 else ""} from the expected identity')
    print(f'{len(found)} commits in {args.revision_range}, {len(wrong)} with another {args.check} identity')
    if len(found) < args.minimum:
        print(f'check_commits: fewer than the {args.minimum} commits required in {args.revision_range}', file=sys.stderr)
        return 1
    return 1 if wrong else 0


if __name__ == '__main__':
    sys.exit(main())
