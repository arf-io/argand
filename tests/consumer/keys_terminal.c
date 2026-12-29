/* Keys that a terminal tells the release of. This program is the terminal: it holds the other end of a pseudo-terminal,
 * answers as one with the kitty keyboard protocol does, or as one without, and sends what keys send there. */
#define _XOPEN_SOURCE 700
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#include <argand/posix_host.h>

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define CHECK(ok) do { if (!(ok)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #ok); exit(1); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

#define PUSH "\x1b[>31u\x1b[?u"
#define POP "\x1b[<u"

static char heard[1024];

static void say(const char *what)
{
    CHECK(strlen(heard) + strlen(what) + 2 < sizeof heard);
    strcat(strcat(heard, what), " ");
}

static const char *name_of(uint32_t key, char *room)
{
    static const char *const names[] = {"esc", "tab", "enter", "backspace"};
    if (key == ARGAND_KEY_ESCAPE) return names[0];
    if (key == ARGAND_KEY_TAB) return names[1];
    if (key == ARGAND_KEY_ENTER) return names[2];
    if (key == ARGAND_KEY_BACKSPACE) return names[3];
    if (key > 0x20 && key < 0x7f) snprintf(room, 16, "%c", (char)key);
    else snprintf(room, 16, "#%x", (unsigned)key);
    return room;
}

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *preferred)
{
    (void)state;
    (void)context;
    *preferred = (ArgandCellSize){limits.columns.max, limits.rows.max};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)state;
    (void)paint;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

/* "+C^!|x" is a press of ! with Control, at the place of x. */
static ArgandResult event(void *state, ArgandEventContext *context, const ArgandEvent *e, ArgandEventReply *reply)
{
    (void)state;
    char line[96], a[16], b[16];
    if (e->kind == ARGAND_EVENT_TEXT) {
        snprintf(line, sizeof line, "'%.*s'", (int)e->data.text.count, e->data.text.data);
        say(line);
    }
    if (e->kind == ARGAND_EVENT_HOST_CANCEL) say("cancel");
    if (e->kind == ARGAND_EVENT_FOCUS_LOSS) say("lost");
    if (e->kind != ARGAND_EVENT_KEY || argand_event_phase(context) == ARGAND_EVENT_PREVIEW) return ARGAND_RESULT_OK;
    const ArgandKeyInput *key = &e->data.key;
    snprintf(line, sizeof line, "%c%s%s%s%s%s%s%s", "+*-"[key->state], key->modifiers & ARGAND_MOD_CONTROL ? "C^" : "",
             key->modifiers & ARGAND_MOD_ALT ? "A^" : "", key->modifiers & ARGAND_MOD_SHIFT ? "S^" : "",
             key->modifiers & ~7u ? "?^" : "", name_of(key->key, a), key->place && key->place != key->key ? "|" : "",
             key->place && key->place != key->key ? name_of(key->place, b) : "");
    say(line);
    reply->consume = false;
    return ARGAND_RESULT_OK;
}

typedef struct Terminal {
    int master, slave;
    struct termios before;
    char out[65536];
    size_t count;
    ArgandTree *tree;
    ArgandPosixHost *host;
    ArgandNodeId part;
    ArgandTimeUs now;
    ArgandPosixStep step;
} Terminal;

static Terminal t;

static void open_terminal(void)
{
    static const ArgandComponentOps ops = {.measure = measure, .layout = layout, .paint = paint, .event = event};
    t = (Terminal){.now = 1000};
    heard[0] = 0;
    t.master = posix_openpt(O_RDWR | O_NOCTTY);
    CHECK(t.master >= 0 && !grantpt(t.master) && !unlockpt(t.master));
    const char *name = ptsname(t.master);
    CHECK(name);
    t.slave = open(name, O_RDWR | O_NOCTTY);
    CHECK(t.slave >= 0);
    CHECK(!fcntl(t.master, F_SETFL, fcntl(t.master, F_GETFL) | O_NONBLOCK));
    CHECK(!ioctl(t.slave, TIOCSWINSZ, &(struct winsize){.ws_row = 4, .ws_col = 20}));
    CHECK(!tcgetattr(t.slave, &t.before));
    OK(argand_tree_create(NULL, &t.tree));
    OK(argand_tree_mount(t.tree, (ArgandNodeId){0}, &ops, NULL, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &t.part));
}

static ArgandPosixHostOptions stock(void)
{
    return (ArgandPosixHostOptions){.input_fd = t.slave, .output_fd = t.slave, .output_timeout_ms = 1000, .alternate_screen = true,
        .capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = true, .utf8 = true, .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}}};
}

static void step(void)
{
    OK(argand_posix_host_step(t.host, ++t.now, NULL, &t.step));
    if (t.step.resized) OK(argand_tree_set_focus(t.tree, t.part));
}

static bool in(const char *bytes, size_t count, const char *what, size_t *at)
{
    const size_t size = strlen(what);
    for (size_t i = *at; i + size <= count; ++i)
        if (!memcmp(bytes + i, what, size)) { *at = i + size; return true; }
    return false;
}

/* What the program has written since, until all of it is there or two seconds are over. */
static bool wrote(const char *what)
{
    for (int tries = 0; tries < 200; ++tries) {
        const ssize_t got = read(t.master, t.out + t.count, sizeof t.out - t.count);
        if (got > 0) t.count += (size_t)got;
        size_t at = 0;
        if (in(t.out, t.count, what, &at)) return true;
        struct pollfd p = {.fd = t.master, .events = POLLIN};
        (void)poll(&p, 1, 10);
    }
    return false;
}

static bool wrote_already(const char *what)
{
    size_t at = 0;
    (void)wrote("\x1b[never");
    return in(t.out, t.count, what, &at);
}

static void type(const char *bytes, size_t count)
{
    CHECK(write(t.master, bytes, count) == (ssize_t)count);
    for (int tries = 0, there = 0; there < (int)count; ++tries) {
        CHECK(tries < 2000 && !ioctl(t.slave, FIONREAD, &there));
        if (there < (int)count) nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
    }
    step();
}

static void expect(const char *what, int line)
{
    if (strcmp(heard, what)) {
        fprintf(stderr, "keys_terminal.c:%d: heard \"%s\", not \"%s\"\n", line, heard, what);
        exit(1);
    }
    heard[0] = 0;
}
#define EXPECT(what) expect(what, __LINE__)

/* The same bytes at once, and cut at every byte. */
static void keys(const char *bytes, const char *what, int line)
{
    type(bytes, strlen(bytes));
    if (strcmp(heard, what)) fprintf(stderr, "at once: ");
    expect(what, line);
    for (size_t i = 0; bytes[i]; ++i) type(bytes + i, 1);
    if (strcmp(heard, what)) fprintf(stderr, "cut: ");
    expect(what, line);
}
#define KEYS(bytes, what) keys(bytes, what, __LINE__)

static void close_terminal(void)
{
    if (t.host) argand_posix_host_destroy(t.host);
    argand_tree_destroy(t.tree);
    close(t.slave);
    close(t.master);
}

static void answered(ArgandPosixHostOptions options)
{
    open_terminal();
    options.input_fd = options.output_fd = t.slave;
    options.key_release = true;
    OK(argand_posix_host_open(t.tree, t.now, NULL, &options, &t.host));
    step();
    CHECK(t.step.key_releases == ARGAND_KEY_RELEASES_ASKED && !argand_tree_key_releases(t.tree));
    ArgandTimeUs due;
    CHECK(argand_posix_host_input_deadline(t.host, &due) && due <= 1000 + 1000000);
    CHECK(wrote("\x1b[?1049h") && wrote(PUSH) && wrote("\x1b[?1004h") && wrote("\x1b[c"));
    /* The answer comes a byte at a time, and the first key right behind it. */
    const char *answer = "\x1b[?31u\x1b[?62;4c";
    for (size_t i = 0; answer[i]; ++i) type(answer + i, 1);
    CHECK(t.step.key_releases == ARGAND_KEY_RELEASES_COME && argand_tree_key_releases(t.tree));
    CHECK(!argand_posix_host_input_deadline(t.host, &due));
    EXPECT("");
}

/* A plain terminal and one that tells everything give keys the same names. */
static void names(void)
{
    answered(stock());
    KEYS("\x1b[97;;97u\x1b[97;1:3u", "+a 'a' -a ");
    KEYS("\x1b[97;1:1;97u\x1b[97;1:2;97u\x1b[97;1:3u", "+a 'a' *a 'a' -a ");
    /* Shift and A; and let go after Shift was. */
    KEYS("\x1b[97:65;2;65u\x1b[97;1:3u", "+S^a 'A' -a ");
    /* Shift and 1 on a US keyboard, and the 1 that is typed with Shift on a French one. */
    KEYS("\x1b[49:33;2;33u\x1b[49:33;2:3u", "+!|1 '!' -!|1 ");
    KEYS("\x1b[38:49:49;2;49u\x1b[38:49:49;2:3u", "+1 '1' -1 ");
    /* W A S D is where it is on any of them. */
    KEYS("\x1b[122::119;;122u\x1b[122::119;1:3u", "+z|w 'z' -z|w ");
    /* Caps Lock and Num Lock are no modifiers of a key. */
    KEYS("\x1b[97;65;65u\x1b[97;193:3u", "+S^a 'A' -S^a ");
    KEYS("\x1b[97:65;66;97u\x1b[97:65;66:3u", "+a 'a' -a ");
    KEYS("\x1b[1;129A\x1b[1;129:3A", "+#11000a -#11000a ");
    /* Chords: with Control the Latin letter, with Alt what Shift makes of the key. */
    KEYS("\x1b[99;5u\x1b[99;5:3u", "+C^c -C^c ");
    KEYS("\x1b[122:90;6u\x1b[122:90;6:3u", "+C^S^z -C^S^z ");
    KEYS("\x1b[1089::99;5u\x1b[1089::99;5:3u", "+C^c -C^c ");
    KEYS("\x1b[1089:1057:99;6u\x1b[1089:1057:99;6:3u", "+C^S^c -C^S^c ");
    KEYS("\x1b[49:33;4u\x1b[49:33;4:3u", "+A^!|1 -A^!|1 ");
    /* What Alt was used up for is the character. */
    KEYS("\x1b[97;3;229u\x1b[97;1:3u", "+#e5|a '\xc3\xa5' -#e5|a ");
    KEYS("\x1b[27u\x1b[27;1:3u\x1b[13u\x1b[13;1:3u\x1b[9;2u\x1b[9;2:3u\x1b[127u\x1b[127;1:3u", "+esc -esc +enter -enter +S^tab -S^tab +backspace -backspace ");
    /* Some say that Enter types a return. */
    KEYS("\x1b[13;1;13u\x1b[13;1:3;13u", "+enter -enter ");
    /* The number pad types what it types, and its place is none of the others'. */
    KEYS("\x1b[57400;129;49u\x1b[57400;129:3u\x1b[57417u\x1b[57417;1:3u\x1b[57414u\x1b[57414;1:3u", "+1 '1' -1 +#11000c -#11000c +enter -enter ");
    KEYS("\x1b[3~\x1b[3;1:3~\x1b[P\x1b[1;1:3P", "+#110005 -#110005 +#11000e -#11000e ");
    /* A key that types two characters, and an input method, that has no key. */
    KEYS("\x1b[97;;97:98u\x1b[97;1:3u\x1b[0;;20320u", "+a 'ab' -a '\xe4\xbd\xa0' ");
    /* Shift alone, one out of range, and one that is no key: nothing. */
    KEYS("\x1b[57441;2u\x1b[57441;1:3u\x1b[57450u\x1b[99999999;1u\x1b[97;1:4u\x1b[;u", "");
    CHECK(!argand_tree_keys_down(t.tree).count);
    /* Bytes without a key, from a program between, say: no key stays down of them. */
    KEYS("q", "+q 'q' -q ");
    ArgandTimeUs due;
    type("\x1b", 1);
    CHECK(argand_posix_host_input_deadline(t.host, &due));
    t.now += 30000;
    step();
    EXPECT("+esc -esc ");
    CHECK(!argand_tree_keys_down(t.tree).count);
    close_terminal();
}

static void several_at_once(void)
{
    answered(stock());
    type("\x1b[119;;119u\x1b[97;;97u\x1b[C", strlen("\x1b[119;;119u\x1b[97;;97u\x1b[C"));
    ArgandKeysView down = argand_tree_keys_down(t.tree);
    CHECK(down.count == 3 && argand_keys_have_place(down, 'w') && argand_keys_have(down, 'a') && argand_keys_have(down, ARGAND_KEY_RIGHT));
    EXPECT("+w 'w' +a 'a' +#11000d ");
    /* The keyboard goes to another window. The program did not ask about that, so its focus stays. */
    type("\x1b[O", 3);
    EXPECT("-w -a -#11000d ");
    CHECK(!argand_tree_keys_down(t.tree).count && argand_tree_focus(t.tree).slot == t.part.slot);
    type("\x1b[119;1:3u", 10);
    EXPECT("");

    /* Off while a key is down, and on again. */
    type("\x1b[119;;119u", 11);
    OK(argand_posix_host_set_key_release(t.host, false));
    EXPECT("+w 'w' -w ");
    CHECK(wrote(POP) && wrote("\x1b[?1004l"));
    step();
    CHECK(t.step.key_releases == ARGAND_KEY_RELEASES_OFF && !argand_tree_key_releases(t.tree));
    type("w", 1);
    EXPECT("+w 'w' ");
    t.count = 0;
    OK(argand_posix_host_set_key_release(t.host, true));
    OK(argand_posix_host_set_key_release(t.host, true));
    CHECK(wrote(PUSH));
    type("\x1b[?31u\x1b[97;;97u", 17);
    CHECK(t.step.key_releases == ARGAND_KEY_RELEASES_COME && argand_tree_keys_down(t.tree).count == 1);
    heard[0] = 0;
    t.count = 0;

    /* The end puts back what was, before the other screen is left. */
    OK(argand_posix_host_close(t.host));
    EXPECT("-a lost ");
    CHECK(wrote("\x1b[?1049l"));
    size_t at = 0;
    CHECK(in(t.out, t.count, POP, &at) && in(t.out, t.count, "\x1b[?1049l", &at));
    CHECK(argand_posix_host_set_key_release(t.host, true) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_posix_host_set_key_release(NULL, true) == ARGAND_RESULT_INVALID_ARGUMENT);
    close_terminal();
}

/* With the focus asked for, its loss is the program's too. */
static void focus_reported(void)
{
    ArgandPosixHostOptions options = stock();
    options.report_focus = true;
    answered(options);
    type("\x1b[119;;119u\x1b[O", 14);
    EXPECT("+w 'w' -w lost ");
    OK(argand_posix_host_set_key_release(t.host, false));
    CHECK(wrote(POP) && !wrote_already("\x1b[?1004l"));
    close_terminal();
}

static void no_answer(const char *said, ArgandTimeUs later)
{
    open_terminal();
    ArgandPosixHostOptions options = stock();
    options.key_release = true;
    options.input_fd = options.output_fd = t.slave;
    OK(argand_posix_host_open(t.tree, t.now, NULL, &options, &t.host));
    step();
    /* Keys go on meanwhile. */
    type("a", 1);
    EXPECT("+a 'a' ");
    if (*said) type(said, strlen(said));
    t.now += later;
    step();
    CHECK(t.step.key_releases == ARGAND_KEY_RELEASES_NONE && !argand_tree_key_releases(t.tree) && wrote(POP));
    type("A\x1b[A", 4);
    EXPECT("+S^a 'A' +#11000a ");
    /* It is known now; an answer nobody waits for changes nothing. */
    type("\x1b[?31u", 6);
    CHECK(t.step.key_releases == ARGAND_KEY_RELEASES_NONE);
    EXPECT("");
    /* A browser on the same tree has releases. No key of this terminal stays down for it, and closing leaves that alone. */
    OK(argand_tree_set_key_releases(t.tree, true));
    type("w", 1);
    EXPECT("+w 'w' -w ");
    CHECK(!argand_tree_keys_down(t.tree).count);
    argand_posix_host_destroy(t.host);
    t.host = NULL;
    CHECK(argand_tree_key_releases(t.tree));
    close_terminal();
}

/* The questions about pictures end with the same one, and get their own answers. */
static void with_pictures(void)
{
    open_terminal();
    ArgandPosixHostOptions options = stock();
    options.key_release = true;
    options.input_fd = options.output_fd = t.slave;
    options.capabilities.pictures.way = ARGAND_PICTURES_ASK;
    OK(argand_posix_host_open(t.tree, t.now, NULL, &options, &t.host));
    step();
    CHECK(wrote(PUSH) && wrote("\x1b[c"));
    size_t at = 0;
    CHECK(in(t.out, t.count, PUSH, &at) && in(t.out, t.count, "\x1b[>q", &at) && in(t.out, t.count, "\x1b[c", &at) && !in(t.out, t.count, "\x1b[c", &at));
    const char *answers = "\x1b[?31u\x1bP>|kitty(0.40.0)\x1b\\\x1b[6;20;10t\x1b[?62c";
    type(answers, strlen(answers));
    CHECK(t.step.key_releases == ARGAND_KEY_RELEASES_COME && t.step.pictures == ARGAND_PICTURES_ASK && wrote("a=q"));
    close_terminal();
}

/* An address where nothing is. */
static volatile uintptr_t nowhere = 64;
static bool really;
static volatile sig_atomic_t own_calls;
static void own_handler(int signal_number)
{
    (void)signal_number;
    ++own_calls;
    _exit(77);
}

/* The program dies of a signal: how it ends is as it would have been, and the terminal is as it was. */
static void crashes(ArgandPosixCrash how, bool with_keys, int signal_number, bool own, bool restored)
{
    open_terminal();
    const pid_t child = fork();
    CHECK(child >= 0);
    if (!child) {
        if (own) CHECK(signal(signal_number, own_handler) != SIG_ERR);
        ArgandPosixHostOptions options = stock();
        options.key_release = with_keys;
        options.crash = how;
        OK(argand_posix_host_open(t.tree, t.now, NULL, &options, &t.host));
        step();
        if (signal_number == SIGABRT) abort();
        if (really) *(volatile int *)nowhere = 1;
        raise(signal_number);
        _exit(9);
    }
    int status;
    /* Read on, so that it never waits for the terminal. */
    pid_t ended = 0;
    for (int tries = 0; !ended && tries < 3000; ++tries) {
        const ssize_t got = read(t.master, t.out + t.count, sizeof t.out - t.count);
        if (got > 0) t.count += (size_t)got;
        ended = waitpid(child, &status, WNOHANG);
        if (!ended) nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
    }
    CHECK(ended == child);
    if (own) CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 77);
    else CHECK(WIFSIGNALED(status) && WTERMSIG(status) == signal_number);
    struct termios after;
    CHECK(!tcgetattr(t.slave, &after));
#ifdef PENDIN
    /* Not a setting: macOS says with it that what was typed is read anew, line by line. */
    after.c_lflag &= ~(tcflag_t)PENDIN;
    t.before.c_lflag &= ~(tcflag_t)PENDIN;
#endif
    CHECK((after.c_lflag == t.before.c_lflag) == restored);
    CHECK(wrote_already("\x1b[?1049l") == restored);
    CHECK(wrote_already(POP) == (restored && with_keys));
    close_terminal();
}

static void refusals(void)
{
    open_terminal();
    ArgandPosixHostOptions options = stock();
    options.crash = (ArgandPosixCrash)3;
    CHECK(argand_posix_host_open(t.tree, t.now, NULL, &options, &t.host) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.crash = ARGAND_POSIX_CRASH_LEAVE;
    /* A handler of the program's that came later stays. */
    options.crash = ARGAND_POSIX_CRASH_RESTORE;
    OK(argand_posix_host_open(t.tree, t.now, NULL, &options, &t.host));
    CHECK(signal(SIGFPE, own_handler) != SIG_ERR);
    OK(argand_posix_host_close(t.host));
    CHECK(signal(SIGFPE, SIG_DFL) == own_handler && signal(SIGSEGV, SIG_DFL) == SIG_DFL && !own_calls);
    close_terminal();
}

int main(void)
{
    names();
    several_at_once();
    focus_reported();
    no_answer("\x1b[?62;4c", 0);
    no_answer("\x1b[?1u", 0);
    no_answer("", 1000000);
    with_pictures();
    crashes(ARGAND_POSIX_CRASH_WITH_KEYS, true, SIGSEGV, false, true);
    crashes(ARGAND_POSIX_CRASH_WITH_KEYS, true, SIGABRT, false, true);
    crashes(ARGAND_POSIX_CRASH_WITH_KEYS, true, SIGBUS, true, true);
    crashes(ARGAND_POSIX_CRASH_WITH_KEYS, false, SIGSEGV, false, false);
    crashes(ARGAND_POSIX_CRASH_RESTORE, false, SIGILL, false, true);
    crashes(ARGAND_POSIX_CRASH_LEAVE, true, SIGFPE, false, false);
    /* Not sent, but a real one: the program's own handler hears of it, and without one it ends the program. */
    really = true;
    crashes(ARGAND_POSIX_CRASH_WITH_KEYS, true, SIGSEGV, true, true);
    crashes(ARGAND_POSIX_CRASH_WITH_KEYS, true, SIGSEGV, false, true);
    refusals();
    puts("keys of a terminal ok");
    return 0;
}
