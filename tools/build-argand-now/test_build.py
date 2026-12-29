"""Runs build-argand-now on a small project of its own with the real CMake and compiler: it builds, says what went wrong,
goes on from there, and leaves the terminal as it found it. It compares the project with a release that a server here
has, and shows what differs. test_build.py BUILD-ARGAND-NOW REPOSITORY"""
import fcntl, hashlib, http.server, os, pty, re, select, shutil, signal, struct, subprocess, sys, tarfile, tempfile, termios, threading, time

program, repository = sys.argv[1:3]
failed = 0


def expect(good, what):
    global failed
    print(('ok    ' if good else 'FAIL  ') + what)
    failed += not good


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w') as file:
        file.write(text)


def project(folder):
    write(folder + '/CMakeLists.txt', 'cmake_minimum_required(VERSION 3.20)\nproject(Argand VERSION 7.0.0 LANGUAGES C)\nadd_library(small STATIC small.c)\n'
          'install(TARGETS small DESTINATION lib)\n')
    write(folder + '/small.c', 'int small(void);\nint small(void) { return 1; }\n')
    write(folder + '/apps/CMakeLists.txt', 'cmake_minimum_required(VERSION 3.20)\nproject(Apps C)\n'
          'find_library(SMALL small REQUIRED)\nadd_executable(app app.c)\ntarget_link_libraries(app PRIVATE ${SMALL})\n')
    write(folder + '/apps/app.c', 'int small(void);\nint main(void) { return small() - 1; }\n')
    os.makedirs(folder + '/build', exist_ok=True)
    os.makedirs(folder + '/apps/front/font')
    shutil.copy(repository + '/apps/front/font/AlfaSlabOne-Regular.ttf', folder + '/apps/front/font/')


class Releases(http.server.BaseHTTPRequestHandler):
    """Releases as GitHub has them: /latest leads to /tag/NAME, and the files are under /download/NAME/."""
    latest, files = None, {}

    def do_GET(self):
        if self.path == '/latest':
            self.send_response(302)
            self.send_header('Location', self.server.at + ('/tag/' + self.latest if self.latest else ''))
            self.send_header('Content-Length', '0')
            self.end_headers()
            return
        body = self.files.get(self.path)
        self.send_response(200 if body else 404)
        self.send_header('Content-Length', str(len(body or b'')))
        self.end_headers()
        self.wfile.write(body or b'')

    def log_message(self, *_):
        pass


server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Releases)
server.at = f'http://127.0.0.1:{server.server_port}'
threading.Thread(target=server.serve_forever, daemon=True).start()
os.environ['ARGAND_RELEASES'] = server.at
MADE = ('build', 'build-apps', 'install', 'there', '.git')


def source(folder):
    """Every file of the project but what a build makes, by name."""
    files = {}
    for at, folders, names in os.walk(folder):
        if at == folder:
            folders[:] = [name for name in folders if name not in MADE]
        for name in names:
            with open(os.path.join(at, name), 'rb') as file:
                files[os.path.relpath(os.path.join(at, name), folder)] = file.read()
    return files


def release(folder, version):
    """Publishes the project as it is. Returns the SHA-256 of its list."""
    files, tag = source(folder), 'Argand-v' + version
    listed = ''.join(f'{hashlib.sha256(files[name]).hexdigest()}  {name}\n' for name in sorted(files, key=os.fsencode)).encode()
    archive = f'{folder}.tar.gz'
    with tarfile.open(archive, 'w:gz') as tar:
        for name in files:
            tar.add(os.path.join(folder, name), f'argand-sdk-{version}/{name}')
    Releases.files[f'/download/{tag}/argand-source.sha256'] = listed
    with open(archive, 'rb') as file:
        Releases.files[f'/download/{tag}/argand-sdk-{version}-source.tar.gz'] = file.read()
    Releases.latest = tag
    return hashlib.sha256(listed).hexdigest()


def lines(*words):
    done = subprocess.run([program, *words], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=120, stdin=subprocess.DEVNULL)
    return done.returncode, done.stdout, done.stderr


class Terminal:
    """The program on a terminal of its own, with the settings from before it started."""
    def __init__(self, columns, rows, *words):
        self.child, self.end = pty.fork()
        if not self.child:
            fcntl.ioctl(0, termios.TIOCSWINSZ, struct.pack('HHHH', rows, columns, 0, 0))
            environment = {**os.environ, 'TERM': 'xterm-256color', 'COLORTERM': 'truecolor', 'LC_ALL': 'C.UTF-8'}
            environment.pop('NO_COLOR', None)
            os.execve(program, [program, *words], environment)
        self.said = b''

    def until(self, text, seconds=90):
        """Waits for the text among what is new, without its colours. What was read up to then is done with."""
        ends = time.monotonic() + seconds
        while time.monotonic() < ends:
            if self.has(text):
                self.said = b''
                return True
            if select.select([self.end], [], [], 0.2)[0]:
                try:
                    self.said += os.read(self.end, 65536)
                except OSError:
                    return self.has(text)
        return False

    def has(self, text):
        # Only what changes is written, and a blank that was blank before is not.
        said = re.sub(rb'\x1b\[[0-9;:?]*[A-Za-z]', b'', self.said).decode('utf-8', 'replace')
        return text.replace(' ', '') in said.replace(' ', '')

    def press(self, key):
        os.write(self.end, key.encode())

    def left(self):
        """What it ends with, and all it still says."""
        said = b''
        while True:
            try:
                more = os.read(self.end, 65536)
            except OSError:
                break
            if not more:
                break
            said += more
        _, status = os.waitpid(self.child, 0)
        os.close(self.end)
        return os.waitstatus_to_exitcode(status), said.decode('utf-8', 'replace')


with tempfile.TemporaryDirectory(prefix='build argand now ') as top:
    for words, says in ((['--jobs', 'many'], '--jobs takes a number'), (['--jobs', '0'], '--jobs takes a number'), (['--prefix'], 'needs a value'), (['--fast'], 'there is no option --fast'),
                        (['--root', top + '/none'], 'no folder')):
        code, out, error = lines(*words)
        expect(code == 2 and says in error and not out, f'{" ".join(words[:1])} is refused: {error.strip()[:70]}')
    code, out, _ = lines('--help')
    expect(code == 0 and '--prefix FOLDER' in out, '--help lists the options')
    # The script says the same before it makes anything, and a word that is none ends it there: no folder, no compiler.
    folder = top + '/words'
    os.makedirs(folder + '/tools/build-argand-now')
    shutil.copy(repository + '/build-argand-now', folder)
    shutil.copy(repository + '/tools/build-argand-now/main.c', folder + '/tools/build-argand-now/')
    for words, status, says in ((['--help'], 0, out), (['-h'], 0, out), (['--jobs', '2', '--help'], 0, out), (['--hlep'], 2, 'there is no option --hlep'), (['help'], 2, 'there is no option help'),
                                (['--jobs'], 2, '--jobs needs a value'), (['--prefix', '--help'], 2, '--prefix needs a value'), (['--record', ''], 2, '--record needs a value')):
        done = subprocess.run(['/bin/sh', folder + '/build-argand-now', *words], stdin=subprocess.DEVNULL, capture_output=True, text=True)
        said = done.stdout == says if status == 0 else says in done.stderr and not done.stdout
        expect(done.returncode == status and said and not os.path.exists(folder + '/build'), f'the script answers {" ".join(words)} at once: {done.returncode} {done.stderr.strip()[:60]}')

    for word in re.findall(r'^  (--[a-z-]+)( [A-Z]+)?', out, re.M):
        done = subprocess.run(['/bin/sh', folder + '/build-argand-now', word[0], *(['2'] if word[1] else []), '--help'], stdin=subprocess.DEVNULL, capture_output=True, text=True)
        expect(done.returncode == 0 and done.stdout == out, f'the script knows {word[0]}')

    folder = top + '/in lines'
    project(folder)
    code, out, error = lines('--root', folder)
    expect(code == 0 and out.count('done in') == 6 and 'Argand is built.' in out and '\x1b' not in out, f'without a terminal it writes plain lines: {code} {error[-200:]}')
    expect(os.path.exists(folder + '/install/lib/libsmall.a') and os.path.exists(folder + '/build-apps/app'), 'and the library is installed and the application built')
    expect('$ cmake --install' in open(folder + '/build/build-argand-now.log').read(), 'and the log has the commands')
    code, out, _ = lines('--root', folder, '--prefix', 'there', '--jobs', '1')
    expect(code == 0 and os.path.exists(folder + '/there/lib/libsmall.a'), '--prefix installs where it says')
    write(folder + '/small.c', 'int small(void) { return nothing_of_this_name; }\n')
    code, out, error = lines('--root', folder)
    expect(code == 1 and 'Build the SDK did not work' in error and 'nothing_of_this_name' in error and 'Install' not in out, f'a mistake ends it and is shown: {code}')

    # The source and its release.
    folder = top + '/released'
    project(folder)
    write(folder + '/long.txt', ''.join(f'line {n} of a long file\n' for n in range(1, 301)))
    write(folder + '/gone.txt', 'only the release has this\n')
    write(folder + '/odd name \u00e9.txt', 'the same\n')
    with open(folder + '/picture.bin', 'wb') as file:
        file.write(bytes(range(256)) * 600)
    Releases.latest = None
    code, out, _ = lines('--root', folder)
    expect(code == 0 and 'There is no published release to compare with yet' in out, 'without a release it says so and builds')
    expect('$ ' in open(folder + '/build/build-argand-now.log').read(), 'and the check is in the log')
    sha = release(folder, '7.0.0')
    system = subprocess.run(['shasum' if shutil.which('shasum') else 'sha256sum', *(['-a', '256'] if shutil.which('shasum') else []), '-c', 'build/source/yours.sha256'],
                            cwd=folder, capture_output=True, text=True)
    expect(system.returncode == 0 and system.stdout.count(': OK') == len(source(folder)), f"the system's own tool agrees with every SHA-256: {system.stderr[-200:]}")
    code, out, _ = lines('--root', folder)
    expect(code == 0 and out.count(sha) == 2 and 'this source is release 7.0.0, unchanged' in out, 'a source as it was released is known by its SHA-256')
    subprocess.run(['git', 'init', '-q'], cwd=folder, check=True)
    write(folder + '/.gitignore', '/build*/\n/install/\n')
    write(folder + '/long.txt', ''.join(f'line {n} of a {"changed" if n in (7, 200) else "long"} file\n' for n in range(1, 301) if n != 150))
    write(folder + '/new.txt', 'a word\x1b]0;that is none\x07\n')
    os.remove(folder + '/gone.txt')
    with open(folder + '/picture.bin', 'ab') as file:
        file.write(b'more')
    code, out, _ = lines('--root', folder)
    expect(code == 0 and 'They differ: 2 changed, 2 added, 1 missing.' in out and '--diff shows what differs' in out and 'Argand is built.' in out, 'one that differs is told apart, file by file, and built')
    code, out, _ = lines('--root', folder)
    expect(code == 0 and '--diff shows' in out, 'in lines it is said each time')
    code, out, _ = lines('--root', folder, '--diff')
    expect(code == 0 and all(f'\n{line}\n' in out for line in ('M long.txt', 'D gone.txt', 'A new.txt', 'M picture.bin', '-line 7 of a long file', '+line 7 of a changed file', '-line 150 of a long file',
                                                              '-only the release has this', '@@ 136 lines the same @@', 'It is not text, and not the same.')), '--diff writes the files and the lines')
    expect('\x1b' not in out and '\x07' not in out and '+a word?]0;that is none?' in out, 'and nothing in a file can tell the terminal what to do')
    code, out, error = lines('--root', folder, '--no-check')
    expect(code == 0 and out.count('done in') == 5 and 'sha256' not in out, '--no-check leaves it out')

    for columns, rows in ((150, 40), (80, 24), (40, 14)):
        at = Terminal(columns, rows, '--root', folder)
        asks = 'Waiting for you' if columns > 40 else 'D differences'
        expect(at.until(asks), f'{columns}x{rows}: it asks before it builds')
        at.press('d')
        expect(at.until('line 7 of a changed file'[:8 if columns == 40 else None]), f'{columns}x{rows}: D shows the first file that differs')
        at.press('v')
        at.press('n')
        at.press('\x1b[B')
        expect(at.until('It is not text'), f'{columns}x{rows}: and the next')
        at.press('q')
        expect(at.until(asks), f'{columns}x{rows}: Q goes back to the question')
        at.press('q')
        code, said = at.left()
        expect(code == 130 and '\x1b[?1049l' in said, f'{columns}x{rows}: where Q leaves: {code}')
    at = Terminal(120, 36, '--root', folder)
    at.until('Waiting for you')
    at.press('\r')
    expect(at.until('S  open Argand Stage'), 'Enter builds it as it is')
    at.press('q')
    at.left()
    at = Terminal(120, 36, '--root', folder)
    expect(at.until('S  open Argand Stage'), 'the same two are not asked about again')
    at.press('q')
    at.left()

    # A release that is not what its list says is not shown as one.
    shutil.rmtree(folder + '/build/source')
    archive = '/download/Argand-v7.0.0/argand-sdk-7.0.0-source.tar.gz'
    kept = Releases.files[archive]
    other = top + '/other'
    shutil.copytree(folder, other, ignore=shutil.ignore_patterns(*MADE))
    listed = Releases.files['/download/Argand-v7.0.0/argand-source.sha256']
    release(other, '7.0.0')
    Releases.files['/download/Argand-v7.0.0/argand-source.sha256'] = listed
    code, out, _ = lines('--root', folder, '--diff')
    expect(code == 1 and "is not as the release's list has it" in out and '@@' not in out, 'an archive that is not what the list says is refused')
    Releases.files[archive] = kept
    # A later release beside one that is as it was.
    plain = top + '/plain'
    project(plain)
    release(plain, '7.0.0')
    later = top + '/later'
    project(later)
    write(later + '/small.c', 'int small(void);\nint small(void) { return 1; }  /* later */\n')
    release(later, '7.0.1')
    code, out, _ = lines('--root', plain)
    expect(code == 0 and 'This source is release 7.0.0, unchanged. Release 7.0.1 is newer.' in out, 'an earlier release is told from a changed one')
    Releases.files['/download/Argand-v7.0.1/argand-source.sha256'] = (('0' * 64) + '  ../../outside\n').encode()
    code, out, _ = lines('--root', plain)
    expect(code == 0 and 'no list of its files that can be read' in out, 'a list that names files outside is not used')
    Releases.latest = None

    for columns, rows in ((120, 36), (80, 24), (36, 12)):
        folder = f'{top}/at {columns}'
        project(folder)
        write(folder + '/apps/app.c', 'int main(void) { return nothing_of_this_name; }\n')
        at = Terminal(columns, rows, '--root', folder)
        expect(at.until('try again'), f'{columns}x{rows}: it stops where something is wrong')
        write(folder + '/apps/app.c', 'int main(void) { return 0; }\n')
        at.press('r')
        expect(at.until('S  open Argand Stage' if columns >= 90 else 'S Argand Stage'), f'{columns}x{rows}: put right, R goes on from there')
        at.press('q')
        code, said = at.left()
        expect(code == 0 and 'Argand is built.' in said and '\x1b[?1049l' in said and '\x1b[?25h' in said, f'{columns}x{rows}: Q leaves the terminal as it was: {code}')

    # A terminal that takes nothing for a while: its window is held, the connection stands still, the computer is busy.
    folder = top + '/held'
    project(folder)
    at = Terminal(150, 40, '--root', folder)
    expect(at.until('stop'), 'a build has begun')
    time.sleep(3)
    expect(at.until('S  open Argand Stage'), 'a terminal that takes nothing for three seconds does not end it')
    at.press('q')
    code, said = at.left()
    expect(code == 0 and 'Argand is built.' in said, f'and it ends as any other: {code}')

    # The script, on a computer that has none of the tools: it says what it would download and from where, and does not.
    folder, system, machine = top + '/bare', os.uname().sysname, os.uname().machine
    os.makedirs(folder + '/tools/build-argand-now')
    os.makedirs(folder + '/bin')
    shutil.copy(repository + '/build-argand-now', folder)
    shutil.copy(repository + '/tools/build-argand-now/needs.txt', folder + '/tools/build-argand-now/')
    for tool in ('sh', 'uname', 'sed', 'awk', 'mkdir', 'rm', 'cat', 'tee', 'dirname', 'getconf', 'env'):
        os.symlink(shutil.which(tool), f'{folder}/bin/{tool}')
    with open(repository + '/tools/build-argand-now/needs.txt') as file:
        rows = [line.split() for line in file if not line.startswith('#')]
    expect(all(len(row) == 7 and re.fullmatch('[0-9a-f]{64}', row[5]) and row[6].startswith('https://') and row[1] in row[6] for row in rows), 'every download has a version, a SHA-256 and an address')
    done = subprocess.run(['/bin/sh', folder + '/build-argand-now'], env={'PATH': folder + '/bin'}, stdin=subprocess.DEVNULL, capture_output=True, text=True)
    wanted = [row for row in rows if row[2:4] == [system, machine]]
    expect(done.returncode == 1 and not os.path.exists(folder + '/build/tools'), f'without the tools the script downloads nothing that nobody agreed to: {done.returncode}')
    expect(all(row[5] in done.stdout and row[6] in done.stdout for row in wanted) and ('--yes' in done.stderr or not wanted), 'and it says what they are, from where, and their SHA-256')

    folder = top + '/stopped'
    project(folder)
    write(folder + '/CMakeLists.txt', 'cmake_minimum_required(VERSION 3.20)\nproject(Small C)\nexecute_process(COMMAND ${CMAKE_COMMAND} -E sleep 60)\n')
    at = Terminal(100, 30, '--root', folder)
    expect(at.until('stop'), 'a long step is shown')
    # The time is counted from the key: how long the step took to begin is the machine's load, not the key's.
    began = time.monotonic()
    at.press('q')
    code, said = at.left()
    took = time.monotonic() - began
    expect(code == 130 and 'Stopped.' in said and took < 30, f'Q ends it at once: {code}, {took:.1f} s, stopped said: {"Stopped." in said}')
    at = Terminal(100, 30, '--root', folder)
    at.until('stop')
    os.kill(at.child, signal.SIGTERM)
    code, said = at.left()
    expect(code == 143 and '\x1b[?1049l' in said, f'so does a signal, and the terminal is put back: {code}')

sys.exit(failed != 0)
