"""Text from a file, written into what Argand Stage generates: every site checked by its structure.

Each hostile string goes into a project as its name, its note, a label's text, a source's label, a live data
format, a piece id and a resource id, and into the name of an imported file. The export is then read, never run:
each string literal is decoded the way its language decodes it and must hold the text and end where it should;
each comment must stay one comment; TOML and JSON must parse and hold their values; the README must keep its
structure. C is also checked with the compiler's -fsyntax-only under -std=c99, where trigraphs are read.
"""
import json
import os
import re
import shutil
import subprocess
import tomllib

C = chr
C_DEFINITIONS = ('_POSIX_C_SOURCE=200809L', '_DARWIN_C_SOURCE')
LS, PS, NEL, BOM = C(0x2028), C(0x2029), C(0x85), C(0xFEFF)
BIDI = [C(x) for x in list(range(0x202A, 0x202F)) + list(range(0x2066, 0x206A)) + [0x200E, 0x200F, 0x061C]]

HOSTILE = [LS, PS, NEL, C(0x202E), C(0x2066), BOM, '*/', '??/', '??=', '\\' + '\n', '"', "'", '`', '"""', "'''", '${x}',
           '#', '\n', '\r', '\t', '```', '<b>&amp;</b>', '\\', '%s %d {} {{', 'caf' + C(0xE9), C(0x1F319), '\x1b[2J', '</script>',
           'Café "Night?" <second edition>']

# What a name may not hold: controls, line and paragraph separators, bidi controls, a byte order mark, slashes.
def name_refused(text):
    return any(ord(c) < 0x20 or ord(c) == 0x7F or 0x80 <= ord(c) <= 0x9F or c in (LS, PS, BOM, '/', '\\') or c in BIDI for c in text)

# Characters that end a line in a comment of one of the languages (JavaScript's are the widest).
TERMINATORS = ['\n', '\r', LS, PS, NEL, '\x0b', '\x0c']


class Bad(Exception):
    pass


def need(condition, message):
    if not condition:
        raise Bad(message)


# ---- decoding string literals as each language does --------------------------------------------------------------

def _hex(text, i, count):
    digits = text[i:i + count]
    need(len(digits) == count and all(c in '0123456789abcdefABCDEF' for c in digits), f'a bad escape at {i}: {text[i - 2:i + count]!r}')
    return int(digits, 16)


def _one(text, i, lang):
    """One literal from its opening quote: (bytes, index after the closing quote)."""
    need(text[i] == '"', f'no string literal at {i}: {text[i:i + 30]!r}')
    i += 1
    out = bytearray()
    while True:
        need(i < len(text), 'a string literal that does not end')
        c = text[i]
        if c == '"':
            return bytes(out), i + 1
        need(c not in '\n\r' or lang == 'rust', f'a line break inside a {lang} string literal')
        if c != '\\':
            out += c.encode()
            i += 1
            continue
        e = text[i + 1]
        i += 2
        simple = {'n': 10, 't': 9, 'r': 13, '\\': 92, '"': 34, "'": 39, '0': 0}
        if lang in ('c', 'go', 'python', 'typescript'):
            simple.update({'a': 7, 'b': 8, 'f': 12, 'v': 11})
        if lang == 'c':
            simple['?'] = 63
        if e in simple and not (e == '0' and lang in ('c', 'go', 'python') and i < len(text) and text[i] in '01234567'):
            out.append(simple[e])
        elif e == 'x':
            if lang == 'c':
                j = i
                while j < len(text) and text[j] in '0123456789abcdefABCDEF':
                    j += 1
                need(j > i, 'an empty \\x escape')
                out.append(int(text[i:j], 16) & 255)
                i = j
            else:
                value = _hex(text, i, 2)
                i += 2
                out += bytes([value]) if lang == 'go' else chr(value).encode()
        elif e == 'u' and i < len(text) and text[i] == '{':
            need(lang in ('rust', 'typescript'), f'\\u{{}} in {lang}')
            j = text.index('}', i)
            out += chr(int(text[i + 1:j], 16)).encode()
            i = j + 1
        elif e in 'uU':
            need(lang != 'rust', '\\u without braces in Rust')
            count = 4 if e == 'u' else 8
            value = _hex(text, i, count)
            i += count
            if lang == 'typescript' and 0xD800 <= value <= 0xDBFF and text[i:i + 2] == '\\u':
                low = _hex(text, i + 2, 4)
                if 0xDC00 <= low <= 0xDFFF:
                    value = 0x10000 + ((value - 0xD800) << 10) + (low - 0xDC00)
                    i += 6
            need(not 0xD800 <= value <= 0xDFFF, 'a lone surrogate')
            out += chr(value).encode()
        elif e in '01234567' and lang in ('c', 'go', 'python'):
            j = i - 1
            while j < len(text) and j < i + 2 and text[j] in '01234567':
                j += 1
            out.append(int(text[i - 1:j], 8) & 255)
            i = j
        elif e == '\n' and lang == 'rust':
            while i < len(text) and text[i] in ' \t\n\r':
                i += 1
        else:
            raise Bad(f'an escape {lang} does not have, or that changes meaning: \\{e}')


def literals(text, at, lang):
    """The literals that start at index at, joined as the language joins them: (bytes, index after the last)."""
    out, i = b'', at
    while True:
        while text[i] in ' \t\n\r':
            i += 1
        value, i = _one(text, i, lang)
        out += value
        j = i
        while j < len(text) and text[j] in ' \t\n\r':
            j += 1
        if lang in ('go', 'typescript') and text[j:j + 1] == '+':
            j += 1
        elif lang == 'rust' and text[j:j + 1] == ',':
            j += 1
        while j < len(text) and text[j] in ' \t\n\r':
            j += 1
        if text[j:j + 1] != '"':
            return out, i
        i = j


def after(text, anchor):
    at = text.find(anchor)
    need(at >= 0, f'the anchor {anchor!r} is missing')
    return at + len(anchor)


def literal_at(text, anchor, lang, follows):
    """The literal after anchor, which must be followed by follows. A single file holds its runtime, whose comments
    show the same call: the occurrence taken is the one whose literal ends as the program's does."""
    seen = []
    at = text.find(anchor)
    need(at >= 0, f'the anchor {anchor!r} is missing')
    while at >= 0:
        try:
            value, end = literals(text, at + len(anchor), lang)
            if text[end:end + len(follows)] == follows:
                return value.decode('utf-8')
            seen.append(text[end:end + 40])
        except Bad as bad:
            seen.append(str(bad))
        at = text.find(anchor, at + 1)
    raise Bad(f'no {lang} literal after {anchor!r} is followed by {follows!r}: {seen}')


# Where each program's title, scene and live data are, and what follows each.
ANCHORS = {
    'c': (('argand_app_main(argc, argv, ', ', scene, live, '), ('static const char scene[] =', ';'), ('static const char live[] =', ';')),
    'rust': (('argand_app::App::new(', ', SCENE, LIVE, size)'), ('const SCENE: &str = concat!(', ',\n)'), ('const LIVE: &str = concat!(', ',\n)')),
    'go': (('Title: ', ', Steps: scene'), ('const scene = ', '\n\n'), ('const live = ', '\n\n')),
    'python': (('sys.exit(App(', ', SCENE, LIVE, '), ('SCENE = (', '\n)'), ('LIVE = (', '\n)')),
    'typescript': (('run({ title: ', ', steps: scene'), ('const scene = ', ';'), ('const live = ', ';')),
}
COMMENTS = {'c': '/* ', 'rust': '//! ', 'go': '// ', 'python': '"""', 'typescript': '// '}


def check_program(path, lang, name, text_value, format_value):
    with open(path, encoding='utf-8') as f:
        text = f.read()
    # Plain ASCII throughout: text beyond it is written as escapes, so no compiler, linter or editor reads it as
    # direction, a line break or a byte order mark.
    beyond = sorted({hex(ord(c)) for c in text if ord(c) > 0x7E or (ord(c) < 0x20 and c not in '\n\t')})
    need(not beyond, f'{path}: holds characters outside plain ASCII: {beyond[:6]}')
    lines = text.split('\n')
    first = 1 if lang == 'python' else 0
    head = lines[first]
    need(head.startswith(COMMENTS[lang]), f'{path}: line {first + 1} does not open its comment: {head[:40]!r}')
    need(not any(t in head for t in TERMINATORS[1:]), f'{path}: the heading comment holds a line terminator')
    need('??' not in head, f'{path}: the heading comment holds a trigraph opener')
    if lang == 'c':
        need(text.index('*/') == text.index('comes in. */') + len('comes in. '), f'{path}: the heading comment ends early')
    if lang == 'python':
        opening = text.index('"""')
        need('\\' not in head and text.index('"""', opening + 3) == text.index('comes in."""') + len('comes in.'), f'{path}: the docstring ends early')
    else:
        need(lines[first + 1].strip() in ('//', '//!', '*', '* Made in Argand Stage. The scene is data: change it here, or reopen'),
             f'{path}: line {first + 2} is not the comment going on: {lines[first + 1][:40]!r}')
    (title_anchor, title_after), (scene_anchor, scene_after), (live_anchor, live_after) = ANCHORS[lang]
    need(literal_at(text, title_anchor, lang, title_after) == name, f'{path}: the title literal does not hold the name')
    scene = json.loads(literal_at(text, scene_anchor, lang, scene_after))
    labels = [c.get('text') for c in scene if c.get('op') == 'label']
    need(text_value in labels, f'{path}: the scene literal does not hold the label text')
    live = json.loads(literal_at(text, live_anchor, lang, live_after))
    need(any(entry.get('format') == format_value for entry in live), f'{path}: the live data literal does not hold the format')
    need(text.count('argand-project-base64 begin') == 1, f'{path}: the carried project is not there once')


SLUG = re.compile(r'^[a-z0-9]+(-[a-z0-9]+)*$')


def check_builds(out, slug):
    with open(os.path.join(out, 'rust', 'Cargo.toml'), 'rb') as f:
        cargo = tomllib.load(f)
    with open(os.path.join(out, 'python', 'pyproject.toml'), 'rb') as f:
        pyproject = tomllib.load(f)
    with open(os.path.join(out, 'typescript', 'package.json')) as f:
        package = json.load(f)
    with open(os.path.join(out, 'go', 'go.mod')) as f:
        gomod = f.read().split('\n')
    with open(os.path.join(out, 'c', 'CMakeLists.txt')) as f:
        cmake = f.read()
    need(SLUG.match(slug), f'the file name {slug!r} is not a slug')
    need(cargo['package']['name'] == slug and cargo['bin'][0]['name'] == slug, 'Cargo.toml does not hold the slug')
    need(pyproject['project']['name'] == slug, 'pyproject.toml does not hold the slug')
    need(package['name'] == slug, 'package.json does not hold the slug')
    need(gomod[0] == f'module {slug}', 'go.mod does not name the slug')
    need(f'project({slug} LANGUAGES C)' in cmake and f'add_executable({slug} main.c)' in cmake, 'CMakeLists.txt does not hold the slug')
    need(f'target_compile_definitions({slug} PRIVATE {" ".join(C_DEFINITIONS)})' in cmake,
         'the syntax check and the exported target disagree on compiler definitions')


def unescaped(line, ch):
    return any(c == ch and (k == 0 or line[k - 1] != '\\') for k, c in enumerate(line))


def outside_code(line):
    """A Markdown line without its code spans: a run of backticks opens one that the next run of the same length
    closes; a run that nothing closes is text."""
    out, k = [], 0
    while k < len(line):
        if line[k] != '`':
            out.append(line[k])
            k += 1
            continue
        n = k
        while n < len(line) and line[n] == '`':
            n += 1
        fence = line[k:n]
        close = n
        while True:
            close = line.find(fence, close)
            if close < 0 or (close + len(fence) >= len(line) or line[close + len(fence)] != '`') and (close == 0 or line[close - 1] != '`'):
                break
            close += 1
        if close < 0:
            out.append(fence)
            k = n
        else:
            k = close + len(fence)
    return ''.join(out)


def check_readme(out, fences):
    with open(os.path.join(out, 'README.md'), encoding='utf-8') as f:
        lines = f.read().split('\n')
    need(lines[0].startswith('# ') and lines[1] == '', 'the README heading is not one line')
    need(sum(1 for line in lines if line.startswith('```')) == fences, 'the README has other code fences')
    for line in lines:
        need(not any(t in line for t in TERMINATORS[1:]) and not any(b in line for b in BIDI) and '\x1b' not in line,
             'the README holds a terminator, a bidi control or an escape')
    for line in [lines[0]] + [line for line in lines if line.startswith('- `')]:
        text = outside_code(line)
        need(not unescaped(text, '<') and not unescaped(text, '>'), f'raw HTML in the README: {line[:60]!r}')


def project_file(name, value, ids=('title', 'clock'), resource='paint1'):
    return {
        'schema': 'argand.project.v2', 'name': name, 'viewport': {'columns': 40, 'rows': 12}, 'background': '#101820',
        'story': 0, 'seconds': 4, 'note': value, 'sources': [{'id': resource, 'from': value}],
        'commands': [{'op': 'paint', 'id': resource, 'kind': 'solid', 'solid': {'color': '#7fb2e5'}}],
        'elements': [
            {'id': ids[0], 'op': 'label', 'x': 1, 'y': 1, 'width': 30, 'height': 1, 'fields': {'text': value, 'foreground': '#e8e0d0'}},
            {'id': ids[1], 'op': 'label', 'x': 1, 'y': 3, 'width': 12, 'height': 1, 'fields': {'text': '--', 'foreground': '#e8e0d0'},
             'data': {'feeds': [{'field': 'text', 'source': 'clock', 'format': value}]}},
        ],
    }


def run_hostile(studio, work, env, prefix, fixtures, benign_fences):
    """Every hostile string through every site. Returns the lines to print."""
    printed, checked = [], 0
    include = os.path.join(prefix, 'include')
    for k, h in enumerate(HOSTILE):
        value = 'A' + h + 'Z'
        tag = f'{k:02d} {value!r}'
        refused_name = name_refused(value)
        name = 'Hostile' if refused_name else value
        path = os.path.join(work, f'h{k}.argand.json')
        out = os.path.join(work, f'h{k}-out')
        # A note holds lines of text: one with another control or a bidi character is refused (project_members), so
        # such a value goes everywhere but the note.
        note = 'plain note' if name_refused(value.replace('\n', '')) else value
        document = project_file(name, value)
        document['note'] = note
        with open(path, 'w', encoding='utf-8') as f:
            json.dump(document, f, ensure_ascii=False)
        run = subprocess.run([studio, path, '--export', out], cwd=work, env=env, capture_output=True, text=True, timeout=300)
        need(run.returncode == 0, f'{tag}: the export failed: {run.stdout}{run.stderr}')
        with open(os.path.join(out, 'project.json'), encoding='utf-8') as f:
            saved = json.load(f)
        need(saved['name'] == name and saved['note'] == note and saved['elements'][0]['fields']['text'] == value, f'{tag}: project.json')
        need(saved['elements'][1]['data']['feeds'][0]['format'] == value, f'{tag}: project.json format')
        sources = {s['id']: s['from'] for s in saved.get('sources', [])}
        need(sources.get('paint1') in (value, None), f'{tag}: project.json source')
        with open(os.path.join(out, 'scene.json'), encoding='utf-8') as f:
            document = json.load(f)
        need(value in [c.get('text') for c in document['steps']], f'{tag}: scene.json')
        slug = next(f[:-2] for f in os.listdir(os.path.join(out, 'single')) if f.endswith('.c'))
        for lang, main, single in (('c', 'c/main.c', 'c'), ('rust', 'rust/src/main.rs', 'rs'), ('go', 'go/main.go', 'go'),
                                   ('python', 'python/main.py', 'py'), ('typescript', 'typescript/main.ts', 'ts')):
            for program in (os.path.join(out, main), os.path.join(out, 'single', f'{slug}.{single}')):
                try:
                    check_program(program, lang, name, value, value)
                except Bad as bad:
                    raise Bad(f'{tag}: {bad}')
                checked += 1
        check_builds(out, slug)
        check_readme(out, benign_fences)
        # C, read by the compiler, with trigraphs on: nothing in the name or the text may change the program.
        for source in (os.path.join(out, 'c', 'main.c'), os.path.join(out, 'single', f'{slug}.c')):
            cc = subprocess.run(['cc', '-fsyntax-only', '-std=c99', '-Werror=trigraphs', '-Wall', *['-D' + d for d in C_DEFINITIONS],
                                 '-I', include, '-I', os.path.join(out, 'c'), source], capture_output=True, text=True, timeout=300)
            need(cc.returncode == 0, f'{tag}: {source} does not pass -fsyntax-only: {cc.stderr[-600:]}')
        # A name Argand Stage refuses: opening a project with it is refused, with the reason.
        if refused_name:
            bad = os.path.join(work, f'h{k}-named.argand.json')
            with open(bad, 'w', encoding='utf-8') as f:
                json.dump(project_file(value, 'x'), f, ensure_ascii=False)
            run = subprocess.run([studio, bad, '--export', os.path.join(work, f'h{k}-named')], cwd=work, env=env, capture_output=True, text=True, timeout=300)
            need(run.returncode != 0 and 'name' in run.stderr and not os.path.exists(os.path.join(work, f'h{k}-named')),
                 f'{tag}: a project named with it was not refused: {run.returncode} {run.stderr}')
        # A piece id or a resource id holding it: refused (ids are scene ids).
        for kind, document_with in (('piece id', project_file('Ids', 'x', ids=(value, 'clock'))), ('resource id', project_file('Ids', 'x', resource=value))):
            bad = os.path.join(work, f'h{k}-id.argand.json')
            with open(bad, 'w', encoding='utf-8') as f:
                json.dump(document_with, f, ensure_ascii=False)
            target = os.path.join(work, f'h{k}-id')
            run = subprocess.run([studio, bad, '--export', target], cwd=work, env=env, capture_output=True, text=True, timeout=300)
            need(run.returncode != 0 and not os.path.exists(target), f'{tag}: a {kind} holding it was not refused')
        # The name of an imported file: the project's name comes from it, restricted.
        if '/' not in h and '\x00' not in h:
            program = os.path.join(work, f'A{h}Z.py')
            shutil.copy(os.path.join(fixtures, 'hello.py'), program)
            target = os.path.join(work, f'h{k}-file')
            run = subprocess.run([studio, '--import', program, '--export', target], cwd=work, env=env, capture_output=True, text=True, timeout=300)
            need(run.returncode == 0, f'{tag}: importing a file of that name failed: {run.stderr}')
            said = run.stdout + run.stderr
            need('\x1b' not in said and not any(t in said for t in TERMINATORS[2:]) and not any(b in said for b in BIDI),
                 f'{tag}: what the import printed holds an escape, a line separator or a bidi control')
            with open(os.path.join(target, 'project.json'), encoding='utf-8') as f:
                imported = json.load(f)['name']
            need(not name_refused(imported), f'{tag}: the name taken from the file holds what a name may not: {imported!r}')
            check_readme(target, benign_fences)
            for lang, main in (('rust', 'rust/src/main.rs'), ('go', 'go/main.go'), ('typescript', 'typescript/main.ts'), ('python', 'python/main.py')):
                with open(os.path.join(target, main), encoding='utf-8') as f:
                    head = f.read().split('\n')[1 if lang == 'python' else 0]
                need(not any(t in head for t in TERMINATORS[1:]) and '??' not in head, f'{tag}: {main} heading from a file name')
        printed.append(f'    {tag}: {"refused as a name; " if refused_name else ""}every site holds it')
    return printed, checked
