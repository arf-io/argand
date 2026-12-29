#!/usr/bin/env python3
"""Tests of tools/unbounded_prints.py: it finds sprintf and vsprintf where they are called, and only there."""
import os
import subprocess
import sys
import tempfile

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "unbounded_prints.py")
failures = 0


def run(sources):
    with tempfile.TemporaryDirectory() as folder:
        for name, text in sources.items():
            os.makedirs(os.path.dirname(os.path.join(folder, name)), exist_ok=True)
            with open(os.path.join(folder, name), "w") as f:
                f.write(text)
        done = subprocess.run([sys.executable, TOOL, "check", folder], capture_output=True, text=True)
        return done.returncode, done.stdout


def expect(condition, what):
    global failures
    if not condition:
        failures += 1
        print("FAILED:", what)


# A call is found, with its file and line.
code, out = run({"a.c": "#include <stdio.h>\nvoid f(char *o) {\n    sprintf(o, \"%d\", 1);\n}\n"})
expect(code == 1 and "a.c:3: sprintf" in out, "a call of sprintf is found at its line: %r" % out)

# So is vsprintf, a call with the bracket on the next line, and one inside a macro and a header.
code, out = run({"b.c": "void f(char *o, va_list a) { vsprintf(o, \"%d\", a); }\n",
                 "c.h": "#define SAY(o) sprintf (o, \"x\")\n",
                 "deep/d.inc": "int n = sprintf\n    (o, \"x\");\n"})
expect(code == 1 and "b.c:1: vsprintf" in out and "c.h:1: sprintf" in out and "d.inc:1: sprintf" in out and "3 in 3 sources" in out,
       "vsprintf, a macro and a call over two lines are found: %r" % out)

# What is not a call of them: the bounded ones, longer names, comments, strings and characters.
clean = ("#include <stdio.h>\n"
         "/* sprintf(a, b) was here */\n"
         "// and vsprintf(a, b, c) too\n"
         "static int my_sprintf(char *o) { return 0; }\n"
         "void f(char *o, size_t n) {\n"
         "    snprintf(o, n, \"use sprintf(o) no more \\\" sprintf(\");\n"
         "    vsnprintf(o, n, \"x\", 0); my_sprintf(o); char c = '\"'; (void)c;\n"
         "    int sprintf_count = 0; (void)sprintf_count;\n"
         "}\n")
code, out = run({"e.c": clean})
expect(code == 0 and "0 in 1 sources" in out, "bounded prints, longer names, comments and strings are left alone: %r" % out)

# A call after a string that holds a quote is still found: the string ends where it ends.
code, out = run({"f.c": "const char *s = \"a\\\"b\"; void f(char *o) { sprintf(o, s); }\n"})
expect(code == 1 and "f.c:1: sprintf" in out, "a call after a string with a quote in it is found: %r" % out)

# What a build makes is not read, and a folder with no C source is an error, not a pass.
code, out = run({"build-x/g.c": "void f(char *o) { sprintf(o, \"x\"); }\n", "h.c": "int h;\n"})
expect(code == 0 and "0 in 1 sources" in out, "a build folder is left out: %r" % out)
code, out = run({"notes.txt": "sprintf(o)\n"})
expect(code == 2 and "no C source" in out, "nothing to read is refused: %r" % out)
done = subprocess.run([sys.executable, TOOL, "check", os.path.join(tempfile.gettempdir(), "no-such-folder-of-argand")], capture_output=True, text=True)
expect(done.returncode == 2 and "no such folder" in done.stdout, "a folder that is not there is refused: %r" % done.stdout)
done = subprocess.run([sys.executable, TOOL], capture_output=True, text=True)
expect(done.returncode == 2, "without a command it prints its help and fails")

# This repository has none.
done = subprocess.run([sys.executable, TOOL, "check"], capture_output=True, text=True)
expect(done.returncode == 0, "the repository's own sources have none: %s" % done.stdout[-400:])

print("unbounded_prints: %s" % ("%d failed" % failures if failures else "all pass"))
sys.exit(1 if failures else 0)
