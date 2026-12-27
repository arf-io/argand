#!/usr/bin/env python3
"""Fail when a ctest junit file holds a test that did not run and pass.

A test that is skipped because a tool is missing proves nothing, so a skip is
a failure here unless it is named with --allow (an exact test name, repeatable).
Failures and errors fail too, a test whose status is "fail" fails even when
it carries no failure element, a file with no test cases fails, and
--require NAME (repeatable) fails when no test of that name ran at all.

--annotate says instead, for GitHub's page of a run, which tests failed and the end
of what each printed. It leaves out a file that was never written.

usage: check_junit.py [--allow NAME]... [--require NAME]... FILE...
       check_junit.py --annotate FILE...
"""
import argparse
import os
import sys
import xml.etree.ElementTree as ET


def problems(paths, allowed, required):
    found, ran = [], set()
    for path in paths:
        cases = list(ET.parse(path).iter('testcase'))
        if not cases:
            found.append(f'{path}: no test cases')
        for case in cases:
            name = case.get('name')
            bad = [tag for tag in ('failure', 'error') if case.find(tag) is not None]
            if case.get('status') == 'fail' and not bad:
                bad.append('failed')
            skipped = case.find('skipped') is not None or case.get('status') == 'notrun'
            if skipped and name not in allowed:
                bad.append('skipped')
            if bad:
                found.append(f'{name} ({path}): {", ".join(bad)}')
            elif not skipped:
                ran.add(name)
    found += [f'{name}: required and did not run' for name in sorted(required - ran)]
    return found


def annotations(paths, kept=3000):
    """GitHub's error lines: a line break and a percent sign inside one are written as %0A and %25."""
    found = []
    for path in filter(os.path.exists, paths):
        for case in ET.parse(path).iter('testcase'):
            if case.get('status') == 'fail' or any(case.find(tag) is not None for tag in ('failure', 'error')):
                said = (case.findtext('system-out') or 'it printed nothing').strip()[-kept:]
                said = said.replace('%', '%25').replace('\r', '%0D').replace('\n', '%0A')
                found.append(f"::error title={case.get('name')}::{said}")
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('files', nargs='+')
    parser.add_argument('--allow', action='append', default=[])
    parser.add_argument('--require', action='append', default=[])
    parser.add_argument('--annotate', action='store_true')
    args = parser.parse_args()
    if args.annotate:
        print('\n'.join(annotations(args.files)))
        return 0
    found = problems(args.files, set(args.allow), set(args.require))
    for line in found:
        print(line)
    print(f'{len(found)} tests skipped, failed or missing in {len(args.files)} files')
    return 1 if found else 0


if __name__ == '__main__':
    sys.exit(main())
