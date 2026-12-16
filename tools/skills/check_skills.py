#!/usr/bin/env python3
"""Check the agent skills under skills/.

    python3 tools/skills/check_skills.py                                    structure and links
    python3 tools/skills/check_skills.py --runner build-scene/scene_json    and render every example document

Structure: every directory under skills/ with a SKILL.md has frontmatter
with a `name` equal to its directory and a `description`, a body of at most
MAX_BODY lines, and a row in skills/README.md. Links: every relative
Markdown link in a skill resolves to a file in the repository, and one that
leaves skills/ lands on a document an SDK archive carries. Examples: with
--runner, every examples/*.json that is a scene document is run, must be
accepted, and must draw something. A document that needs a pack or a runner
of its own says so in a file beside it, `<name>.check`, holding either extra
arguments for the runner (such as `--pack readouts.pack.json`) or the one
word `skip` and why.
"""
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
SKILLS = os.path.join(ROOT, "skills")
MAX_BODY = 160
LINK = re.compile(r"\[[^\]]*\]\(([^)\s]+)\)")
problems = []


def problem(path, text):
    problems.append(f"{os.path.relpath(path, ROOT)}: {text}")


def frontmatter(path):
    text = open(path, encoding="utf-8").read()
    if not text.startswith("---\n"):
        return None, text
    end = text.find("\n---\n", 4)
    if end < 0:
        return None, text
    fields = {}
    for line in text[4:end].splitlines():
        if ":" in line and not line.startswith(" "):
            key, value = line.split(":", 1)
            fields[key.strip()] = value.strip()
    return fields, text[end + 5:]


def installed_documents():
    """The repository files an SDK archive carries beside the skills, as tools/package_release.py lays them out:
    a skill's link out of skills/ must land on one of them, or it breaks in an installed SDK."""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    from package_release import ADDITIONAL_REFERENCES, EXAMPLES, GUIDES
    del sys.path[0]
    files = {f"docs/{name}" for name in GUIDES} | set(ADDITIONAL_REFERENCES) | {"LICENSE", "NOTICE"}
    files |= {f"bindings/{language}/README.md" for language in ("rust", "python", "go", "typescript")}
    for top in ["docs/recipes"] + [f"examples/{name}" for name in EXAMPLES]:
        for directory, _, names in os.walk(os.path.join(ROOT, top)):
            files |= {os.path.relpath(os.path.join(directory, name), ROOT).replace(os.sep, "/") for name in names}
    return files


INSTALLED = installed_documents()


def check_links(path):
    text = open(path, encoding="utf-8").read()
    text = re.sub(r"```.*?```", "", text, flags=re.S)       # commands and documents are not links
    for target in LINK.findall(text):
        if re.match(r"[a-z]+://|mailto:|#", target):
            continue
        target = target.split("#", 1)[0]
        if not target:
            continue
        resolved = os.path.normpath(os.path.join(os.path.dirname(path), target))
        if not os.path.exists(resolved):
            problem(path, f"link to {target} does not resolve")
            continue
        inside = os.path.relpath(resolved, ROOT).replace(os.sep, "/")
        if not inside.startswith("skills/") and inside not in INSTALLED:
            problem(path, f"link to {target} leaves the skills for {inside}, which an SDK archive does not carry: "
                          "link to it in the public repository instead")


def check_example(path, runner, work):
    try:
        doc = json.load(open(path, encoding="utf-8"))
    except ValueError as error:
        problem(path, f"not JSON: {error}")
        return 0
    if not (isinstance(doc, list) or (isinstance(doc, dict) and "steps" in doc)):
        return 0                                             # a pack or other data, not a scene document
    extra, note = [], path[:-5] + ".check"
    if os.path.exists(note):
        words = open(note, encoding="utf-8").read().split()
        if words and words[0].rstrip(":") == "skip":
            return 0
        extra = [os.path.join(os.path.dirname(path), w) if w.endswith(".json") else w for w in words]
    dump = os.path.join(work, "frame.cells")
    done = subprocess.run([runner, path, "--dump", dump, *extra], capture_output=True, text=True)
    if done.returncode:
        message = done.stderr.strip().splitlines()[-1] if done.stderr.strip() else "no message"
        problem(path, f"refused by the runner: {message}")
        return 1
    lit = sum(1 for line in open(dump) if len(line.split()) >= 3 and line.split()[2] != "32")
    if lit < 5:
        problem(path, f"accepted, but draws {lit} glyph cells")
    return 1


def check_install(work):
    """install.sh puts every skill where an agent looks, takes away what it put there under the earlier names, leaves
    what is not its own alone, and takes its own away again."""
    script, old = os.path.join(SKILLS, "install.sh"), "nocturne"
    names = sorted(n for n in os.listdir(SKILLS) if os.path.exists(os.path.join(SKILLS, n, "SKILL.md")))
    for mode in ([], ["--copy"]):
        project = tempfile.mkdtemp(dir=work)
        place = os.path.join(project, ".claude", "skills")
        os.makedirs(os.path.join(place, old + "-mine"))                                       # somebody's own
        os.symlink(os.path.join(work, "gone", "skills", old + "-screens"), os.path.join(place, old + "-screens"))
        os.symlink(os.path.join(work, "elsewhere"), os.path.join(place, old + "-other"))      # not a skill of ours
        os.makedirs(os.path.join(place, old + "-effects"))
        open(os.path.join(place, old + "-effects", "." + old + "-skill"), "w").close()
        run = lambda *more: subprocess.run(["bash", script, "--project", project, "--only", "claude", *mode, *more], capture_output=True, text=True)
        for what, wanted in (([], names + [old + "-mine", old + "-other"]), ([], names + [old + "-mine", old + "-other"]),
                             (["--remove"], [old + "-mine", old + "-other"])):
            done = run(*what)
            if done.returncode:
                problem(script, f"{mode + what}: exit {done.returncode}: {done.stdout}{done.stderr}".strip())
            if sorted(os.listdir(place)) != sorted(wanted):
                problem(script, f"{mode + what}: left {sorted(os.listdir(place))}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--runner", help="path to scene_json; with it, example documents are rendered")
    args = ap.parse_args()
    if args.runner and not os.path.exists(args.runner):
        sys.exit(f"check_skills: no runner at {args.runner}")
    index_path = os.path.join(SKILLS, "README.md")
    index = open(index_path, encoding="utf-8").read() if os.path.exists(index_path) else ""
    if not index:
        problem(index_path, "missing")
    else:
        check_links(index_path)
    names, rendered = [], 0
    with tempfile.TemporaryDirectory(prefix="argand-skills-") as work:
        if os.name == "posix":
            check_install(work)
        for name in sorted(os.listdir(SKILLS)):
            directory = os.path.join(SKILLS, name)
            skill = os.path.join(directory, "SKILL.md")
            if not os.path.isdir(directory):
                continue
            if not os.path.exists(skill):
                problem(directory, "a directory under skills/ without a SKILL.md")
                continue
            names.append(name)
            fields, body = frontmatter(skill)
            if fields is None:
                problem(skill, "no frontmatter")
            else:
                if fields.get("name") != name:
                    problem(skill, f"frontmatter name is {fields.get('name')!r}, the directory is {name!r}")
                if len(fields.get("description", "")) < 40:
                    problem(skill, "the description is missing or too short to choose by")
            lines = body.strip().count("\n") + 1
            if lines > MAX_BODY:
                problem(skill, f"the body is {lines} lines; move detail to references/ (limit {MAX_BODY})")
            if f"({name}/SKILL.md)" not in index:
                problem(index_path, f"no row for {name}")
            for folder, _, files in os.walk(directory):
                for file in sorted(files):
                    path = os.path.join(folder, file)
                    if file.endswith(".md"):
                        check_links(path)
                    elif file.endswith(".json") and args.runner and os.sep + "examples" in folder:
                        rendered += check_example(path, args.runner, work)
    for line in problems:
        print(line)
    print(f"{len(names)} skills, {rendered} example documents rendered, {len(problems)} problems")
    sys.exit(1 if problems else 0)


if __name__ == "__main__":
    main()
