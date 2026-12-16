#!/usr/bin/env python3
"""Fail when a ctest junit file holds a test that did not run and pass.

A test that is skipped because a tool is missing proves nothing, so a skip is
a failure here unless it is named with --allow (an exact test name, repeatable).
Failures and errors fail too, a test whose status is "fail" fails even when
it carries no failure element, a file with no test cases fails, and
--require NAME (repeatable) fails when no test of that name ran at all.

usage: check_junit.py [--allow NAME]... [--require NAME]... FILE...
"""
import argparse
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


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('files', nargs='+')
    parser.add_argument('--allow', action='append', default=[])
    parser.add_argument('--require', action='append', default=[])
    args = parser.parse_args()
    found = problems(args.files, set(args.allow), set(args.require))
    for line in found:
        print(line)
    print(f'{len(found)} tests skipped, failed or missing in {len(args.files)} files')
    return 1 if found else 0


if __name__ == '__main__':
    sys.exit(main())
