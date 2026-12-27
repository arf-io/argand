#!/usr/bin/env python3
"""Line coverage of the SDK's sources under its own tests.

    python3 tools/coverage.py                      build, test, print the table
    python3 tools/coverage.py --min 70             fail if the total is below 70%
    python3 tools/coverage.py --min 70 --files src/sky.c src/weather.c
                                                   fail if any named file is below 70%
    python3 tools/coverage.py --since origin/main --min 70
                                                   fail if, in any src/ file, the lines changed since that
                                                   commit are covered by less than 70%
    python3 tools/coverage.py --since origin/main --min 70 --not-below 95.8
                                                   the same, and fail if the total is lower than 95.8%
    python tools/coverage.py --windows-host --min 70 --files src/windows_host.c
                                                   measure the Windows adapter in an x64 developer shell

It configures a separate build directory (build-coverage) with clang's
source-based coverage, runs ctest there, merges the profiles and reads the
result with llvm-cov. It needs clang, llvm-profdata and llvm-cov (on macOS
they come with the command line tools and are found through xcrun).
Only files under src/ are counted: tests and examples are the measuring
instruments, not the measured code.
"""
import argparse
import glob
import json
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))



def only_directives(name, numbers):
    """Whether the given lines of a source file hold no code: preprocessor lines, comments and blank lines, as in a
    file that only includes the header that holds its functions. Nothing there can be reached."""
    try:
        with open(os.path.join(ROOT, name), encoding="utf-8", errors="replace") as f:
            text = f.read().split("\n")
    except OSError:
        return False
    for n in numbers:
        line = text[n - 1].strip() if 0 < n <= len(text) else ""
        if line and not line.startswith(("#", "//", "/*", "*")):
            return False
    return True

def tool(name):
    """llvm-profdata or llvm-cov: on PATH, versioned on PATH, or through xcrun."""
    found = shutil.which(name)
    if found:
        return [found]
    for version in range(25, 13, -1):
        found = shutil.which(f"{name}-{version}")
        if found:
            return [found]
    if shutil.which("xcrun") and subprocess.run(["xcrun", "--find", name], capture_output=True).returncode == 0:
        return ["xcrun", name]
    sys.exit(f"coverage: {name} not found (install LLVM, or the Xcode command line tools)")


def run(argv, **more):
    # Tools print UTF-8: source paths, test names and the diff of src/ hold characters that Windows' default code
    # page cannot decode, and there a failed decode leaves the output None instead of raising.
    if more.get("text"):
        more.setdefault("encoding", "utf-8")
    done = subprocess.run(argv, **more)
    if done.returncode:
        sys.exit(f"coverage: {' '.join(argv[:4])} ... exited {done.returncode}")
    return done


def skipped_tests(output):
    """The message to stop with when the tests ctest ran include skipped ones whose code the gate has to measure, else None.
    Every skipped test is named (it measures nothing); the GTK host's say why they skip, as they are the ones that skip
    for what a machine lacks."""
    skipped = [line.split(":")[1].split()[0] for line in output.splitlines() if "***Skipped" in line and ":" in line]
    gtk = [name for name in skipped if name.startswith("gtk_host_")]
    if not gtk:
        return None
    others = [name for name in skipped if name not in gtk]
    return ("coverage: tests were skipped, so what they run is not measured: " + ", ".join(skipped) +
            "\n  the GTK host's (" + ", ".join(gtk) + ") skip when Xvfb or the X libraries (libx11, libxtst) are missing, so"
            " src/gtk_host*.c is not measured: install xvfb libx11-6 libxtst6" +
            ("\n  the others (" + ", ".join(others) + ") skip for a tool or library of their own: see their output" if others else ""))


def merge(profdata, profiles, listing, merged):
    """Merge the profiles into one, and return those that cannot be read. A program that is killed while it writes its
    profile, as one is whose terminal goes away as it leaves, leaves a piece of it. What that program reached is then
    not counted, so a torn profile can make the coverage lower and never higher, and it is no reason to have none."""
    whole, torn = [], []
    for profile in profiles:
        read = subprocess.run(profdata + ["show", profile], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        (torn if read.returncode else whole).append(profile)
    if not whole:
        sys.exit(f"coverage: none of the {len(profiles)} profiles can be read")
    with open(listing, "w", encoding="utf-8") as out:
        out.write("\n".join(whole) + "\n")
    run(profdata + ["merge", "-sparse", "-f", listing, "-o", merged])
    return torn


# Which lines a test reaches differs a little from run to run, where a program waits for another.
SWAY = 0.05


def below(total, lowest):
    """Why a total, in percent, does not reach what the library had before, else None."""
    if total + SWAY >= lowest:
        return None
    return f"the total: {total:.2f}%, and it was {lowest:g}% before"


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--build", default=os.path.join(ROOT, "build-coverage"), help="build directory (build-coverage)")
    parser.add_argument("--min", type=float, default=None, help="lowest line coverage accepted, in percent")
    parser.add_argument("--files", nargs="*", default=None, help="check these src/ files instead of the total")
    parser.add_argument("--since", default=None, help="check every src/ file changed since this commit")
    parser.add_argument("--not-below", type=float, default=None, metavar="PERCENT",
                        help="with --min: the total's own lowest value, as the library had it before")
    parser.add_argument("--windows-host", action="store_true",
                        help="measure the Windows adapter with the native windows_console test and clang-cl")
    parser.add_argument("--jobs", default=str(os.cpu_count() or 4))
    parser.add_argument("--keep", action="store_true", help="reuse the build directory's profiles instead of running the tests")
    args = parser.parse_args()
    if args.not_below is not None and args.min is None:
        parser.error("--not-below goes with --min")

    profdata, cov = tool("llvm-profdata"), tool("llvm-cov")
    build, raw = args.build, os.path.join(args.build, "profiles")
    windows_source = "src/windows_host.c"
    targets, test_filter = [], []
    if args.windows_host:
        if os.name != "nt":
            sys.exit("coverage: --windows-host requires Windows and an x64 developer shell")
        targets = ["--target", "argand_windows_console"]
        test_filter = ["-R", "^windows_console$", "--no-tests=error"]
    if not args.keep:
        flags = "-fprofile-instr-generate -fcoverage-mapping"
        # The linker flags reach every language the project enables, so the
        # C++ compiler (used by one header test) must be clang's too.
        compilers = ["-DCMAKE_C_COMPILER=clang"] + (["-DCMAKE_CXX_COMPILER=clang++"] if shutil.which("clang++") else [])
        config = [f"-DCMAKE_C_FLAGS={flags}", f"-DCMAKE_EXE_LINKER_FLAGS={flags}"] + compilers
        if args.windows_host:
            runtime = run(["clang", "-print-runtime-dir"], capture_output=True, text=True).stdout.strip()
            config = ["-G", "Ninja", "-DCMAKE_C_COMPILER=clang-cl", "-DCMAKE_CXX_COMPILER=clang-cl",
                      "-DCMAKE_C_FLAGS=/clang:-fprofile-instr-generate /clang:-fcoverage-mapping",
                      f'-DCMAKE_EXE_LINKER_FLAGS=/LIBPATH:"{runtime}"']
        run(["cmake", "-S", ROOT, "-B", build, "-DCMAKE_BUILD_TYPE=Debug"] + config, stdout=subprocess.DEVNULL)
        run(["cmake", "--build", build, "-j", args.jobs] + targets, stdout=subprocess.DEVNULL)
        shutil.rmtree(raw, ignore_errors=True)
        os.makedirs(raw)
        env = dict(os.environ, LLVM_PROFILE_FILE=os.path.join(raw, "%p-%m.profraw"))
        tests = subprocess.run(["ctest", "--test-dir", build, "-j", args.jobs, "--output-on-failure"] + test_filter, env=env,
                               capture_output=True, text=True, encoding="utf-8", errors="replace")
        if tests.returncode:
            sys.stdout.write(tests.stdout)
            sys.exit("coverage: the tests failed, so there is nothing to measure")
        print("\n".join(line for line in tests.stdout.splitlines() if "tests passed" in line))
        # A skipped test measures nothing, and a gate that passes over it says the code is covered when it is not.
        refusal = skipped_tests(tests.stdout)
        if refusal:
            sys.exit(refusal)

    profiles = glob.glob(os.path.join(raw, "*.profraw"))
    if not profiles:
        sys.exit("coverage: no profiles were written")
    merged = os.path.join(build, "coverage.profdata")
    torn = merge(profdata, profiles, os.path.join(build, "profiles.txt"), merged)
    if torn:
        print(f"coverage: {len(torn)} of {len(profiles)} profiles were cut short and are not counted: " +
              ", ".join(sorted(os.path.basename(name) for name in torn)))

    listed = json.loads(run(["ctest", "--test-dir", build, "--show-only=json-v1"] + test_filter, capture_output=True, text=True).stdout)
    # A test is a program built here, or a script that is handed one (the GTK host's tests run a
    # probe through a Python driver): both are measured.
    programs = sorted({part for test in listed.get("tests", []) for part in test.get("command", [])
                       if os.path.isfile(part) and os.access(part, os.X_OK)
                       and os.path.realpath(part).startswith(os.path.realpath(build))})
    if not programs:
        sys.exit("coverage: ctest lists no test programs in the build directory")
    objects = [programs[0]] + [part for program in programs[1:] for part in ("-object", program)]
    exported = run(cov + ["export", "-format=lcov", f"-instr-profile={merged}"] + objects, capture_output=True, text=True)

    # lcov: SF:<file>, then DA:<line>,<count> for every line that holds code.
    source = os.path.normcase(os.path.join(os.path.realpath(ROOT), "src")) + os.sep
    lines, name = {}, None
    for record in exported.stdout.splitlines():
        if record.startswith("SF:"):
            path = os.path.normcase(os.path.realpath(record[3:]))
            name = "src/" + path[len(source):].replace(os.sep, "/") if path.startswith(source) else None
            if name:
                lines.setdefault(name, {})
        elif name and record.startswith("DA:"):
            number, count = record[3:].split(",")[:2]
            lines[name][int(number)] = max(lines[name].get(int(number), 0), int(count))
    lines = {name: hits for name, hits in lines.items() if hits}
    if not lines:
        sys.exit("coverage: no file under src/ was measured")
    if args.windows_host and windows_source not in lines:
        sys.exit("coverage: the native console test did not measure the Windows adapter")

    def share(hits, only=None):
        chosen = [count for number, count in hits.items() if only is None or number in only]
        return sum(1 for count in chosen if count), len(chosen)

    def percent(pair):
        return 100.0 * pair[0] / pair[1] if pair[1] else 100.0

    totals = {name: share(hits) for name, hits in lines.items()}
    for name in sorted(totals, key=lambda n: percent(totals[n])):
        print(f"{percent(totals[name]):6.1f}%  {totals[name][0]:6d} / {totals[name][1]:<6d}  {name}")
    covered, count = sum(t[0] for t in totals.values()), sum(t[1] for t in totals.values())
    print(f"{100.0 * covered / count:6.1f}%  {covered:6d} / {count:<6d}  total, {len(totals)} files under src/")

    if args.min is None:
        return
    failed = []
    if args.since:
        # The lines this change adds or alters, file by file.
        diff = run(["git", "-C", ROOT, "diff", "-U0", "--diff-filter=AM", args.since, "--", "src"],
                   capture_output=True, text=True).stdout
        changed, name = {}, None
        for record in diff.splitlines():
            if record.startswith("+++ "):
                name = record[6:] if record.startswith("+++ b/") else None
            elif name and record.startswith("@@"):
                added = record.split("+")[1].split(" ")[0]
                first, _, length = added.partition(",")
                changed.setdefault(name, set()).update(range(int(first), int(first) + int(length or 1)))
        print(f"\nlines changed since {args.since}:")
        all_covered = all_count = 0
        for name in sorted(changed):
            if not name.endswith((".c", ".h")):
                continue
            if args.windows_host and name != windows_source:
                continue
            if name == windows_source and os.name != "nt":
                print(f"  {name}: measured by the native Windows coverage job")
                continue
            pair = share(lines.get(name, {}), changed[name])
            if not pair[1]:
                if name.endswith(".c") and name not in lines and not only_directives(name, changed[name]):
                    why = " (the GTK host is built only where GTK 4 is installed: libgtk-4-dev, pkg-config)" if "gtk_host" in name else ""
                    failed.append(f"{name}: no test reaches this file{why}")
                continue
            print(f"{percent(pair):6.1f}%  {pair[0]:6d} / {pair[1]:<6d}  {name}")
            all_covered += pair[0]
            all_count += pair[1]
            if percent(pair) < args.min:
                failed.append(f"{name}: {percent(pair):.1f}% of its changed lines")
        if all_count:
            print(f"{100.0 * all_covered / all_count:6.1f}%  {all_covered:6d} / {all_count:<6d}  all changed lines")
        else:
            print("  none that hold code under src/")
    for given in args.files or []:
        name = os.path.relpath(os.path.realpath(given), os.path.realpath(ROOT)).replace(os.sep, "/")
        if name not in totals:
            failed.append(f"{name}: no test reaches this file")
        elif percent(totals[name]) < args.min:
            failed.append(f"{name}: {percent(totals[name]):.1f}%")
    if not args.since and not args.files and 100.0 * covered / count < args.min:
        failed.append(f"the total: {100.0 * covered / count:.1f}%")
    if args.not_below is not None:
        total = 100.0 * covered / count
        fallen = below(total, args.not_below)
        if fallen:
            failed.append(fallen)
        elif int(total * 10) / 10 > args.not_below:
            print(f"coverage: the total has risen from {args.not_below:g}% to {int(total * 10) / 10}%")
    if failed:
        sys.exit("coverage: too low, the least is {:g}%:\n  {}".format(args.min, "\n  ".join(failed)))
    print(f"coverage: at {args.min:g}% or more")


if __name__ == "__main__":
    main()
