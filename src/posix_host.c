#define _XOPEN_SOURCE 700

#include <argand/picture_ask.h>
#include <argand/posix_host.h>

#include "allocator.h"
#include "component_internal.h"
#include "input_internal.h"
#include "present_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define BYTES(s) ((ArgandByteView){s, sizeof(s) - 1})

static const int signals[] = {SIGINT, SIGTERM, SIGHUP, SIGQUIT};
#define SIGNAL_COUNT (sizeof(signals) / sizeof(signals[0]))

static const int crashes[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
#define CRASH_COUNT (sizeof(crashes) / sizeof(crashes[0]))

typedef struct TerminalMode { ArgandByteView enable, disable; } TerminalMode;
#define MODE(on, off) {{on, sizeof(on) - 1}, {off, sizeof(off) - 1}}
static const TerminalMode modes[] = {
    MODE("\x1b[?1049h", "\x1b[?1049l"),
    MODE("\x1b[?25l", "\x1b[?25h"),
    MODE("\x1b[?1004h", "\x1b[?1004l"),
    MODE("\x1b[?2004h", "\x1b[?2004l"),
    MODE("\x1b[?1002h", "\x1b[?1002l"),
    MODE("\x1b[?1003h", "\x1b[?1003l"),
    MODE("\x1b[?1006h", "\x1b[?1006l"),
    /* All that there is to say of keys, and what of it the terminal does. Taken back first of all, for each of its two
     * screens has its own. */
    MODE("\x1b[>31u\x1b[?u", "\x1b[<u"),
};
#define MODE_COUNT (sizeof(modes) / sizeof(modes[0]))
/* Button tracking and any-motion tracking share one place in the order. */
enum { MODE_FOCUS = 2, MODE_BUTTONS = 4, MODE_MOTION = 5, MODE_KEYS = 7 };

/* What is on its way to the terminal, each picture with a question behind it; and what the answers tell of the line. */
enum { AHEAD = 32 };
typedef struct Sent { ArgandTimeUs at; uint64_t bytes; } Sent;
typedef struct Line {
    Sent sent[AHEAD];           /* the oldest first */
    size_t count, owed;         /* and the answers still to come to questions that are no longer waited for */
    uint64_t under_way, room;   /* bytes: those of what is sent, and as many as the line takes without a queue */
    ArgandTimeUs quick, trip;   /* the shortest way there and back, and the last */
    uint32_t heard;             /* the decoder's count of answers */
    bool answers, silent;       /* it has answered at some time; it has not in time, and is sent everything */
    bool spoke;                 /* it has answered since it was last given up on */
} Line;

struct ArgandPosixHost {
    ArgandAllocator allocator;
    ArgandTree *tree;
    ArgandInputDecoder *decoder;
    ArgandPosixHostOptions options;
    ArgandPosixAfterResize after_resize;
    void *resize_context;
    ArgandAnsiPresenter presenter;
    ArgandAnsiDiff *diff;
    ArgandPosixHostTuning tuning;
    ArgandTimeUs time;
    ArgandCellSize size;
    struct termios prior_terminal;
    struct sigaction prior_signals[SIGNAL_COUNT];
    size_t handlers;
    struct sigaction prior_crashes[CRASH_COUNT];
    size_t crash_handlers;
    unsigned enabled_modes;
    int prior_output_flags;
    bool open, busy, restoring, terminal_changed, flags_changed;
    bool sized, presentation_started, bracket_open;
    ArgandTimeUs drawn;         /* when the latest frame went out */
    Line line;
    bool held;                  /* there is something to show, and the terminal is behind */
    bool copy_open;             /* text was sent, and the terminal has not yet said whether it takes it */
    bool asking;                /* how it shows pictures */
    bool late;                  /* it has not answered in time, and may still do so */
    bool switched;              /* it answered, and the frame it shows is still the one from before */
    bool again;                 /* and its cells have changed since it was asked */
    ArgandCellSize pixels;      /* of the whole terminal, as it reports them */
    uint32_t told;              /* the turn of the tree's colors that this host set; another is the program's own */
    ArgandColorReason color_reason;
    ArgandTimeUs color_asked;
    ArgandCellSize measured;    /* the pixels of a cell by that, rounded down; */
    bool exact;                 /* and nothing had to be rounded */
    ArgandKeyReleases keys;
    ArgandTimeUs keys_due;      /* When a terminal that says nothing of keys counts as one that cannot. */
    bool keys_checked;          /* A question that every terminal answers went after that of the keys. */
};
/* How long a terminal has to answer what it can do; and how long closing waits for that, in milliseconds. */
enum { SETTLE_US = 250000, ANSWER_US = 1000000, LEAVE_MS = 200, FRAME_US = 16000 };
enum { ATTRIBUTE_CLIPBOARD = 52 };
/* A line that has answered may stand still for longer. An answer within PROMPT_US of the quickest one says that nothing
 * is queued, and one later than BEHIND_US that there is a queue. */
enum { STALL_US = 10000000, PROMPT_US = 40000, BEHIND_US = 80000, FIRST_ROOM = 16384, MOST_ROOM = 1 << 20, DRAIN_MS = 2000 };

ARGAND_DECLARE_ALIGNMENT(ArgandPosixHost);

static ArgandPosixHost *owner;
static volatile sig_atomic_t received_signal;

static void remember_signal(int signal_number)
{
    received_signal = signal_number;
}

static int pending_signal(const ArgandPosixHost *host)
{
    return host->handlers && !host->restoring ? (int)received_signal : 0;
}

static ArgandResult write_terminal(void *context, ArgandByteView bytes)
{
    const ArgandPosixHost *host = context;
    const int fd = host->options.output_fd;
    size_t offset = 0;
    while (offset < bytes.count && !pending_signal(host)) {
        const ssize_t count = write(fd, bytes.data + offset, bytes.count - offset);
        if (count > 0) {
            offset += (size_t)count;
        } else if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd output = {.fd = fd, .events = POLLOUT};
            int ready;
            do {
                ready = poll(&output, 1, host->options.output_timeout_ms);
            } while (ready < 0 && errno == EINTR && !pending_signal(host));
            if (ready <= 0 || !(output.revents & POLLOUT) ||
                (output.revents & (POLLERR | POLLHUP | POLLNVAL)))
                return ARGAND_RESULT_TRANSPORT_FAILED;
        } else if (count == 0 || errno != EINTR) {
            return ARGAND_RESULT_TRANSPORT_FAILED;
        }
    }
    return offset == bytes.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

static int set_terminal(int fd, const struct termios *settings)
{
    int result;
    do {
        result = tcsetattr(fd, TCSANOW, settings);
    } while (result < 0 && errno == EINTR);
    return result;
}

/* What a crash still allows: writes, and the settings of the terminal. A terminal that takes nothing is not waited for
 * long. */
static void say_at_crash(int fd, ArgandByteView bytes)
{
    for (int tries = 0; bytes.count && tries < 20;) {
        const ssize_t count = write(fd, bytes.data, bytes.count);
        if (count > 0) {
            bytes.data += count;
            bytes.count -= (size_t)count;
            continue;
        }
        struct pollfd output = {.fd = fd, .events = POLLOUT};
        ++tries;
        if (count < 0 && errno != EINTR && ((errno != EAGAIN && errno != EWOULDBLOCK) || poll(&output, 1, 10) < 0)) return;
    }
}

/* A fault happens again when the handler returns, and one that was sent has to be sent again. */
static bool sent(int signal_number, const siginfo_t *info)
{
    if (!info || info->si_code <= 0 || signal_number == SIGABRT) return true;
#ifdef __APPLE__
    /* A signal that was sent has the code of a fault here, with no address. The other two have the place in the
     * program either way, so that sending them again loses nothing. */
    return !info->si_addr || signal_number == SIGILL || signal_number == SIGFPE;
#else
    return false;
#endif
}

static void crash(int signal_number, siginfo_t *info, void *context)
{
    (void)context;
    ArgandPosixHost *host = owner;
    const int error = errno;
    /* No host any more: somebody put this back who had kept it. */
    if (!host) (void)signal(signal_number, SIG_DFL);
    for (size_t i = 0; host && i < host->crash_handlers; ++i) (void)sigaction(crashes[i], &host->prior_crashes[i], NULL);
    if (host && !host->restoring) {
        host->restoring = true;
        const int fd = host->options.output_fd;
        /* Out of whatever the write was in: a string, a picture, a frame that is held. */
        say_at_crash(fd, BYTES("\x1b\\\x1b[?2026l\x1b[0m"));
        for (size_t i = MODE_COUNT; i > 0; --i)
            if (host->enabled_modes & (1u << (i - 1))) say_at_crash(fd, modes[i - 1].disable);
        if (host->terminal_changed) (void)tcsetattr(host->options.input_fd, TCSANOW, &host->prior_terminal);
        if (host->flags_changed) (void)fcntl(fd, F_SETFL, host->prior_output_flags);
    }
    errno = error;
    if (sent(signal_number, info)) (void)raise(signal_number);
}

static ArgandResult catch_crashes(ArgandPosixHost *host)
{
    struct sigaction action = {0};
    action.sa_sigaction = crash;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&action.sa_mask);
    while (host->crash_handlers < CRASH_COUNT) {
        const size_t i = host->crash_handlers;
        if (sigaction(crashes[i], &action, &host->prior_crashes[i]) < 0) return ARGAND_RESULT_TRANSPORT_FAILED;
        ++host->crash_handlers;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult leave_crashes(ArgandPosixHost *host)
{
    ArgandResult result = ARGAND_RESULT_OK;
    while (host->crash_handlers) {
        const size_t i = --host->crash_handlers;
        struct sigaction now;
        if (sigaction(crashes[i], NULL, &now) < 0) result = ARGAND_RESULT_TRANSPORT_FAILED;
        /* One that the program set since is the program's. */
        else if ((now.sa_flags & SA_SIGINFO) && now.sa_sigaction == crash && sigaction(crashes[i], &host->prior_crashes[i], NULL) < 0)
            result = ARGAND_RESULT_TRANSPORT_FAILED;
    }
    return result;
}

static ArgandResult restore(ArgandPosixHost *host)
{
    host->restoring = true;
    ArgandResult result = ARGAND_RESULT_OK;
    /* First, for a write that failed can have ended in the middle of a picture, and all else would be read as part of it. */
    if (host->presentation_started && argand_ansi_diff_drop_pictures(host->diff, &host->presenter) != ARGAND_RESULT_OK)
        result = ARGAND_RESULT_TRANSPORT_FAILED;
    /* A frame write that failed part way can leave the terminal holding updates. */
    if (host->bracket_open && write_terminal(host, BYTES("\x1b[?2026l")) != ARGAND_RESULT_OK)
        result = ARGAND_RESULT_TRANSPORT_FAILED;
    host->bracket_open = false;
    if (host->presentation_started && write_terminal(host, BYTES("\x1b[0m")) != ARGAND_RESULT_OK)
        result = ARGAND_RESULT_TRANSPORT_FAILED;
    /* The same write can leave a link open, and everything the shell prints then belongs to it. */
    if (host->presentation_started && host->options.capabilities.links && write_terminal(host, BYTES(ARGAND_ANSI_LINK_END)) != ARGAND_RESULT_OK)
        result = ARGAND_RESULT_TRANSPORT_FAILED;
    for (size_t i = MODE_COUNT; i > 0; --i) {
        if ((host->enabled_modes & (1u << (i - 1))) &&
            write_terminal(host, modes[i - 1].disable) != ARGAND_RESULT_OK)
            result = ARGAND_RESULT_TRANSPORT_FAILED;
    }
    if (host->terminal_changed && set_terminal(host->options.input_fd, &host->prior_terminal) < 0)
        result = ARGAND_RESULT_TRANSPORT_FAILED;
    if (host->flags_changed &&
        fcntl(host->options.output_fd, F_SETFL, host->prior_output_flags) < 0)
        result = ARGAND_RESULT_TRANSPORT_FAILED;
    while (host->handlers) {
        const size_t i = --host->handlers;
        if (sigaction(signals[i], &host->prior_signals[i], NULL) < 0)
            result = ARGAND_RESULT_TRANSPORT_FAILED;
    }
    if (leave_crashes(host) != ARGAND_RESULT_OK) result = ARGAND_RESULT_TRANSPORT_FAILED;
    owner = NULL;
    return result;
}

static ArgandResult start_terminal(ArgandPosixHost *host)
{
    const ArgandPosixHostOptions *o = &host->options;
    if (tcgetattr(o->input_fd, &host->prior_terminal) < 0) return ARGAND_RESULT_TRANSPORT_FAILED;
    if (o->catch_signals) {
        struct sigaction action = {0};
        action.sa_handler = remember_signal;
        sigemptyset(&action.sa_mask);
        for (size_t i = 0; i < SIGNAL_COUNT; ++i) sigaddset(&action.sa_mask, signals[i]);
        while (host->handlers < SIGNAL_COUNT) {
            const size_t i = host->handlers;
            if (sigaction(signals[i], &action, &host->prior_signals[i]) < 0)
                return ARGAND_RESULT_TRANSPORT_FAILED;
            ++host->handlers;
        }
    }

    if (o->crash == ARGAND_POSIX_CRASH_RESTORE && catch_crashes(host) != ARGAND_RESULT_OK) return ARGAND_RESULT_TRANSPORT_FAILED;

    if (!(host->prior_output_flags & O_NONBLOCK)) {
        host->flags_changed = true;
        if (fcntl(o->output_fd, F_SETFL, host->prior_output_flags | O_NONBLOCK) < 0)
            return ARGAND_RESULT_TRANSPORT_FAILED;
    }
    struct termios raw = host->prior_terminal;
    raw.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON | IXOFF | INPCK);
    raw.c_oflag &= ~OPOST;
    raw.c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
    raw.c_cflag = (raw.c_cflag & ~(CSIZE | PARENB)) | CS8;
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    host->terminal_changed = true;
    if (set_terminal(o->input_fd, &raw) < 0) return ARGAND_RESULT_TRANSPORT_FAILED;

    const bool enable[MODE_COUNT] = {o->alternate_screen, o->hide_cursor, o->report_focus,
                                    o->capabilities.bracketed_paste, o->capabilities.pointer, false,
                                    o->capabilities.pointer, false};
    for (size_t i = 0; i < MODE_COUNT; ++i) {
        if (!enable[i]) continue;
        host->enabled_modes |= 1u << i;
        const ArgandResult result = write_terminal(host, modes[i].enable);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return pending_signal(host) ? ARGAND_RESULT_TRANSPORT_FAILED : ARGAND_RESULT_OK;
}

/* The colors that are sent from now on, by what the person chose, what the terminal said and how the host was opened. The
 * tree is told, unless the program told it something of its own since. */
static ArgandResult use_colors(ArgandPosixHost *host)
{
    const ArgandColorChoice choice = host->tuning.colors;
    const bool fewer = host->decoder->colors.fewer && host->options.capabilities.color == ARGAND_COLOR_TRUECOLOR;
    const ArgandColorMode color = argand_color_choice_mode(choice, fewer ? ARGAND_COLOR_INDEXED : host->options.capabilities.color);
    ArgandAnsiPresenter *presenter = &host->presenter;
    host->color_reason = choice != ARGAND_COLORS_AUTO ? ARGAND_COLOR_BY_CHOICE : fewer ? ARGAND_COLOR_BY_ANSWER : host->options.color_reason;
    const bool first = !host->open;
    if (!first && color == presenter->capabilities.color) return ARGAND_RESULT_OK;
    presenter->capabilities.color = color;
    /* A palette that was not looked at when the host opened, for it was not needed. */
    presenter->palette = argand_ansi_capabilities_valid(presenter->capabilities, host->options.palette) ? host->options.palette : (ArgandPaletteView){0};
    argand_ansi_diff_invalidate(host->diff);
    host->held = !first;
    if (!first && host->tree->terminal_turn != host->told) return ARGAND_RESULT_OK;
    const ArgandTerminalColors colors = argand_presenter_colors(presenter);
    const ArgandResult result = argand_tree_set_terminal_colors(host->tree, &colors);
    host->told = host->tree->terminal_turn;
    return result;
}

static ArgandResult ask_colors(ArgandPosixHost *host)
{
    const ArgandPosixHostOptions *o = &host->options;
    if (!o->ask_color || !o->alternate_screen || o->capabilities.color != ARGAND_COLOR_TRUECOLOR) return ARGAND_RESULT_OK;
    host->decoder->colors = (ArgandColorAnswers){.asked = true};
    host->color_asked = host->time;
    host->presentation_started = true;
    return write_terminal(host, BYTES(ARGAND_COLOR_QUESTION));
}

static bool colors_awaited(const ArgandPosixHost *host)
{
    const ArgandColorAnswers *colors = &host->decoder->colors;
    return colors->asked && !colors->ended && host->time - host->color_asked < ANSWER_US;
}

static ArgandTimeUs answer_due(const ArgandPosixHost *host)
{
    return host->time > UINT64_MAX - ANSWER_US ? UINT64_MAX : host->time + ANSWER_US;
}

static ArgandResult set_mode(ArgandPosixHost *host, size_t mode, bool on)
{
    /* On before it is written and off after, so that a write that fails is made good on close. */
    if (on) host->enabled_modes |= 1u << mode;
    const ArgandResult result = write_terminal(host, on ? modes[mode].enable : modes[mode].disable);
    if (!on && result == ARGAND_RESULT_OK) host->enabled_modes &= ~(1u << mode);
    return result;
}

static ArgandResult ask_keys(ArgandPosixHost *host)
{
    if (host->options.crash == ARGAND_POSIX_CRASH_WITH_KEYS && catch_crashes(host) != ARGAND_RESULT_OK) return ARGAND_RESULT_TRANSPORT_FAILED;
    argand_input_expect_keys(host->decoder, true);
    host->keys = ARGAND_KEY_RELEASES_ASKED;
    host->keys_due = answer_due(host);
    ArgandResult result = set_mode(host, MODE_KEYS, true);
    if (result == ARGAND_RESULT_OK && !host->options.report_focus) result = set_mode(host, MODE_FOCUS, true);
    /* The questions about pictures end with one of these too, and must not get this one's answer for their own. */
    const ArgandPictureWay way = host->options.capabilities.pictures.way;
    host->keys_checked = way != ARGAND_PICTURES_ASK && way != ARGAND_PICTURES_SIXEL &&
        argand_input_attribute(host->decoder, 0, NULL) != ARGAND_TERMINAL_WAITING;
    if (result != ARGAND_RESULT_OK || !host->keys_checked) return result;
    result = write_terminal(host, BYTES("\x1b[c"));
    return result == ARGAND_RESULT_OK ? argand_input_expect_attributes(host->decoder, host->keys_due) : result;
}

static ArgandResult leave_keys(ArgandPosixHost *host, ArgandKeyReleases now)
{
    argand_input_expect_keys(host->decoder, false);
    /* Another host of this tree may have set it. */
    ArgandResult result = host->keys == ARGAND_KEY_RELEASES_COME ? argand_tree_set_key_releases(host->tree, false) : ARGAND_RESULT_OK;
    host->keys = now;
    if (result == ARGAND_RESULT_OK) result = set_mode(host, MODE_KEYS, false);
    if (result == ARGAND_RESULT_OK && !host->options.report_focus) result = set_mode(host, MODE_FOCUS, false);
    return result;
}

/* What the terminal says about keys, once it says it. */
static ArgandResult settle_keys(ArgandPosixHost *host)
{
    if (host->keys != ARGAND_KEY_RELEASES_ASKED) return ARGAND_RESULT_OK;
    if (host->decoder->keys == ARGAND_INPUT_KEYS_COME) {
        host->keys = ARGAND_KEY_RELEASES_COME;
        return argand_tree_set_key_releases(host->tree, true);
    }
    const bool passed = host->keys_checked && argand_input_attribute(host->decoder, 0, NULL) != ARGAND_TERMINAL_WAITING;
    return host->decoder->keys == ARGAND_INPUT_KEYS_REFUSED || passed || host->time >= host->keys_due
        ? leave_keys(host, ARGAND_KEY_RELEASES_NONE) : ARGAND_RESULT_OK;
}

ArgandResult argand_posix_host_set_key_release(ArgandPosixHost *host, bool on)
{
    if (!host) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!host->open || host->busy) return ARGAND_RESULT_WRONG_PHASE;
    const bool asked = host->keys == ARGAND_KEY_RELEASES_ASKED || host->keys == ARGAND_KEY_RELEASES_COME;
    if (on == asked) return ARGAND_RESULT_OK;
    if (on) return ask_keys(host);
    host->busy = true;
    const ArgandResult result = leave_keys(host, ARGAND_KEY_RELEASES_OFF);
    host->busy = false;
    return result;
}

/* Pictures in a terminal have numbers that all its programs share: begin somewhere of our own. */
static uint32_t first_picture(void)
{
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    const uint32_t mixed = ((uint32_t)getpid() ^ (uint32_t)now.tv_sec << 8 ^ (uint32_t)now.tv_nsec) * UINT32_C(0x9e3779b1);
    return mixed >> 8 | 1;
}

/* A picture keeps its shape by the pixels of a cell. */
static ArgandResult use_cell(ArgandPosixHost *host, ArgandCellSize cell)
{
    ArgandCellSize *known = &host->presenter.capabilities.pictures.cell;
    if (!cell.columns || !cell.rows || (cell.columns == known->columns && cell.rows == known->rows)) return ARGAND_RESULT_OK;
    *known = cell;
    return argand_tree_set_cell_pixels(host->tree, cell);
}

/* The terminal's own answer is exact. The size it reports may have a border in it, which only sixels cannot do with. */
static ArgandResult know_cell(ArgandPosixHost *host, ArgandCellSize answered)
{
    if (host->options.capabilities.pictures.cell.columns) return ARGAND_RESULT_OK;
    ArgandTerminalPictures *pictures = &host->presenter.capabilities.pictures;
    const ArgandResult result = use_cell(host, answered.columns ? answered : host->measured);
    if (pictures->way == ARGAND_PICTURES_SIXEL && !answered.columns && !host->exact) pictures->cell = (ArgandCellSize){0};
    return result;
}

static ArgandResult ask_pictures(ArgandPosixHost *host)
{
    host->asking = true;
    host->again = host->late = false;
    return argand_pictures_ask_terminal(host->decoder, host->time, write_terminal, host);
}

/* The pixels of the terminal, of which its cells are made. */
static ArgandResult measure_cell(ArgandPosixHost *host, ArgandCellSize pixels, ArgandCellSize size)
{
    const ArgandTerminalPictures *given = &host->options.capabilities.pictures;
    if (given->way == ARGAND_PICTURES_CHARACTERS || given->cell.columns || !size.columns || !size.rows) return ARGAND_RESULT_OK;
    const ArgandCellSize measured = {pixels.columns / size.columns, pixels.rows / size.rows};
    const bool first = !host->sized;
    host->exact = measured.columns && measured.rows && pixels.columns % size.columns == 0 && pixels.rows % size.rows == 0;
    if (!first && measured.columns == host->measured.columns && measured.rows == host->measured.rows) return ARGAND_RESULT_OK;
    host->measured = measured;
    const ArgandResult result = know_cell(host, (ArgandCellSize){0});
    if (result != ARGAND_RESULT_OK) return result;
    if (host->asking) host->again = !first;
    else if (given->way == ARGAND_PICTURES_ASK || given->way == ARGAND_PICTURES_SIXEL) return ask_pictures(host);
    return ARGAND_RESULT_OK;
}

typedef struct TerminalEndpoint {
    int fd, flags;
    dev_t device;
    bool tty;
} TerminalEndpoint;

static ArgandResult terminal_endpoint(int fd, TerminalEndpoint *out)
{
    const int flags = fcntl(fd, F_GETFL);
    struct stat status;
    if (flags < 0 || fstat(fd, &status) < 0) return ARGAND_RESULT_TRANSPORT_FAILED;
    *out = (TerminalEndpoint){fd, flags, status.st_rdev, isatty(fd) && !ptsname(fd)};
    return ARGAND_RESULT_OK;
}

static bool same_terminal(TerminalEndpoint input, TerminalEndpoint output)
{
    if (!input.tty || !output.tty) return false;
    if (input.device == output.device) return true;
    /* /dev/tty and its concrete device can name the same controlling tty. */
    const pid_t session = getsid(0);
    return session >= 0 && tcgetsid(input.fd) == session && tcgetsid(output.fd) == session;
}

static bool family_list(const char *term, const char *const *families, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        const size_t length = strlen(families[i]);
        if (strncmp(term, families[i], length) == 0 && (!term[length] || term[length] == '-')) return true;
    }
    return false;
}

static bool ends_with(const char *value, const char *suffix)
{
    const size_t length = strlen(value), tail = strlen(suffix);
    return length >= tail && strcmp(value + length - tail, suffix) == 0;
}

static bool ascii_equals(const char *value, size_t length, const char *lower)
{
    if (length != strlen(lower)) return false;
    for (size_t i = 0; i < length; ++i) {
        const char c = value[i];
        if ((c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c) != lower[i]) return false;
    }
    return true;
}

static bool utf8_locale(const char *locale)
{
    if (!locale) return false;
    const char *end = locale + strcspn(locale, "@");
    const char *period = memchr(locale, '.', (size_t)(end - locale));
    const char *encoding = period ? period + 1 : locale;
    const size_t length = (size_t)(end - encoding);
    return ascii_equals(encoding, length, "utf-8") || ascii_equals(encoding, length, "utf8");
}

static ArgandPosixTerminalHints terminal_environment(void)
{
    const char *locale = getenv("LC_ALL");
    if (!locale || !*locale) locale = getenv("LC_CTYPE");
    if (!locale || !*locale) locale = getenv("LANG");
    const char *no_color = getenv("NO_COLOR"), *colors = getenv("ARGAND_COLORS");
    ArgandColorChoice choice = ARGAND_COLORS_AUTO;
    if (colors) (void)argand_color_choice_parse(colors, &choice);
    return (ArgandPosixTerminalHints){.term = getenv("TERM"), .color_term = getenv("COLORTERM"), .locale = locale, .no_color = no_color && *no_color,
                                      .colors = choice, .term_program = getenv("TERM_PROGRAM"), .term_program_version = getenv("TERM_PROGRAM_VERSION")};
}

/* Apple's Terminal reads a color in full as so many separate numbers, up to version 466; 470 is known to show it. */
static bool old_apple_terminal(const ArgandPosixTerminalHints *hints)
{
    enum { WITHOUT = 466 };
    unsigned version = 0;
    if (!hints->term_program || !hints->term_program_version || strcmp(hints->term_program, "Apple_Terminal")) return false;
    const char *c = hints->term_program_version;
    if (*c < '0' || *c > '9') return false;
    for (; *c >= '0' && *c <= '9' && version <= WITHOUT; ++c) version = version * 10 + (unsigned)(*c - '0');
    return version <= WITHOUT;
}

/* Every color, unless the person, the environment or the kind of terminal says otherwise. */
static ArgandColorMode terminal_color(const ArgandPosixTerminalHints *hints, const char *term, ArgandColorReason *reason)
{
    /* The consoles take a color in full and show the nearest of their sixteen, which is better said by its number. */
    static const char *const sixteen[] = {"linux", "ansi", "cygwin", "pcansi", "cons25", "wsvt25", "pccon"};
    static const char *const every[] = {"xterm-kitty", "xterm-ghostty", "alacritty", "foot", "kitty", "wezterm"};
    const char *hint = hints->color_term ? hints->color_term : "";
    const size_t length = strlen(hint);
    if (hints->colors != ARGAND_COLORS_AUTO) {
        *reason = ARGAND_COLOR_BY_CHOICE;
        return argand_color_choice_mode(hints->colors, ARGAND_COLOR_TRUECOLOR);
    }
    if (hints->no_color) {
        *reason = ARGAND_COLOR_BY_NO_COLOR;
        return ARGAND_COLOR_MONO;
    }
    if (ascii_equals(hint, length, "truecolor") || ascii_equals(hint, length, "24bit")) {
        *reason = ARGAND_COLOR_BY_COLORTERM;
        return ARGAND_COLOR_TRUECOLOR;
    }
    *reason = ARGAND_COLOR_BY_TERM;
    if (ends_with(term, "-mono") || ends_with(term, "-m") || (term[0] == 'v' && term[1] == 't' && term[2] >= '0' && term[2] <= '9')) return ARGAND_COLOR_MONO;
    if (ends_with(term, "-16color") || family_list(term, sixteen, sizeof(sixteen) / sizeof(*sixteen))) return ARGAND_COLOR_SIXTEEN;
    if (ends_with(term, "-direct") || ends_with(term, "-truecolor") || family_list(term, every, sizeof(every) / sizeof(*every))) return ARGAND_COLOR_TRUECOLOR;
    /* What is between this program and that Terminal has a name of its own, and does with colors what it does. */
    if (strncmp(term, "tmux", 4) && strncmp(term, "screen", 6) && old_apple_terminal(hints)) {
        *reason = ARGAND_COLOR_BY_TERM_PROGRAM;
        return ARGAND_COLOR_INDEXED;
    }
    *reason = ARGAND_COLOR_BY_DEFAULT;
    return ARGAND_COLOR_TRUECOLOR;
}

ArgandResult argand_posix_terminal_probe(int input_fd, int output_fd, const ArgandPosixTerminalHints *hints,
                                         ArgandPosixTerminalReport *out)
{
    if (!out || input_fd < -1 || output_fd < 0 || (hints && (unsigned)hints->colors > ARGAND_COLORS_NONE)) return ARGAND_RESULT_INVALID_ARGUMENT;
    TerminalEndpoint input = {0}, output;
    ArgandResult result = terminal_endpoint(output_fd, &output);
    if (result != ARGAND_RESULT_OK) return result;
    if (input_fd != -1) {
        result = terminal_endpoint(input_fd, &input);
        if (result != ARGAND_RESULT_OK) return result;
    }
    const ArgandPosixTerminalHints selected = hints ? *hints : terminal_environment();
    const char *term = selected.term ? selected.term : "";
    static const char *const enhanced[] = {
        "xterm", "screen", "tmux", "rxvt", "alacritty", "foot", "kitty", "wezterm", "konsole", "st", "putty",
    };
    /* Those of them that are known to show slanted and struck letters as such. The others, and names not known, get
     * bold letters and the line under them, and the Linux console bold alone: it shows a line as a colour. */
    static const char *const lettered[] = {"xterm", "tmux", "alacritty", "foot", "kitty", "wezterm", "konsole", "st"};
    static const char *const bold_only[] = {"linux"};
    /* These know no ANSI controls, or say nothing of what they are. Any other name is one nobody told this program of. */
    static const char *const without[] = {"dumb", "unknown", "network", "emacs", "vt52", "h19", "adm3a", "wy50", "wy60", "hp", "ibm3151", "tty33"};
    const bool extensions = family_list(term, enhanced, sizeof(enhanced) / sizeof(*enhanced));
    const bool ansi = *term && !family_list(term, without, sizeof(without) / sizeof(*without));
    const bool interactive = ansi && output.tty && (output.flags & O_ACCMODE) != O_RDONLY;
    const bool can_host = interactive && (input.flags & O_ACCMODE) != O_WRONLY && same_terminal(input, output);
    const bool utf8 = utf8_locale(selected.locale);
    ArgandColorReason reason = ARGAND_COLOR_BY_OUTPUT;
    const ArgandColorMode color = interactive ? terminal_color(&selected, term, &reason) : ARGAND_COLOR_MONO;
    *out = (ArgandPosixTerminalReport){
        .capabilities = {
            .color = color, .interactive = interactive, .utf8 = utf8,
            .glyphs = utf8 && (!interactive || extensions) ? ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE : 0,
            .pointer = can_host && extensions, .bracketed_paste = can_host && extensions,
            .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO},
            .letters = !interactive ? 0u : family_list(term, lettered, sizeof(lettered) / sizeof(*lettered)) ? (uint32_t)ARGAND_LETTERS_ALL :
                       family_list(term, bold_only, sizeof(bold_only) / sizeof(*bold_only)) ? (uint32_t)ARGAND_LETTERS_BOLD :
                       (uint32_t)(ARGAND_LETTERS_BOLD | ARGAND_LETTERS_UNDERLINE),
        },
        .input_tty = input.tty, .output_tty = output.tty, .host_available = can_host, .extensions = interactive && extensions,
        .color_reason = reason, .ask_color = can_host && color == ARGAND_COLOR_TRUECOLOR && (reason == ARGAND_COLOR_BY_DEFAULT || reason == ARGAND_COLOR_BY_COLORTERM),
    };
    return ARGAND_RESULT_OK;
}

ArgandResult argand_posix_host_open(ArgandTree *tree, ArgandTimeUs now, const ArgandAllocator *provided,
                                    const ArgandPosixHostOptions *options, ArgandPosixHost **out)
{
    ArgandAllocator allocator;
    if (!tree || !options || !out || !argand_allocator_get(provided, &allocator) ||
        options->input_fd < 0 || options->output_fd < 0 || options->output_timeout_ms < 0 ||
        options->crash < ARGAND_POSIX_CRASH_WITH_KEYS || options->crash > ARGAND_POSIX_CRASH_LEAVE ||
        (options->motion != ARGAND_MOTION_FULL && options->motion != ARGAND_MOTION_REDUCED) ||
        !argand_ansi_capabilities_valid(options->capabilities, options->palette))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (owner) return ARGAND_RESULT_WRONG_PHASE;
    if (!options->capabilities.interactive) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;

    TerminalEndpoint input, output;
    ArgandResult result = terminal_endpoint(options->input_fd, &input);
    if (result != ARGAND_RESULT_OK) return result;
    result = terminal_endpoint(options->output_fd, &output);
    if (result != ARGAND_RESULT_OK) return result;
    if (!same_terminal(input, output)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if ((input.flags & O_ACCMODE) == O_WRONLY || (output.flags & O_ACCMODE) == O_RDONLY)
        return ARGAND_RESULT_INVALID_ARGUMENT;

    ArgandPosixHost *host = argand_allocate(&allocator, sizeof(*host), ARGAND_ALIGNMENT(ArgandPosixHost));
    if (!host) return ARGAND_RESULT_ALLOCATION_FAILED;
    *host = (ArgandPosixHost){.allocator = allocator, .tree = tree, .options = *options,
                              .time = now, .prior_output_flags = output.flags};
    host->options.input = NULL;
    host->presenter = (ArgandAnsiPresenter){.capabilities = options->capabilities, .matte = options->matte, .palette = options->palette,
                                       .write = write_terminal, .write_context = host};
    result = argand_input_create(provided, options->input, &host->decoder);
    if (result == ARGAND_RESULT_OK) result = argand_ansi_diff_create(provided, &host->diff);
    if (result == ARGAND_RESULT_OK) {
        result = use_colors(host);
    }
    if (result == ARGAND_RESULT_OK) {
        received_signal = 0;
        owner = host;
        result = start_terminal(host);
        if (result == ARGAND_RESULT_OK) result = ask_colors(host);
        /* Before the pictures, whose questions wait for an answer that then comes after this one's. */
        if (result == ARGAND_RESULT_OK && options->key_release) result = ask_keys(host);
        ArgandTerminalPictures *pictures = &host->presenter.capabilities.pictures;
        if (result == ARGAND_RESULT_OK && pictures->way != ARGAND_PICTURES_CHARACTERS) {
            const ArgandCellSize cell = pictures->cell;
            if (!pictures->first_id) pictures->first_id = first_picture();
            pictures->cell = (ArgandCellSize){0};
            result = use_cell(host, cell);
            if (result == ARGAND_RESULT_OK && pictures->way == ARGAND_PICTURES_ASK) result = ask_pictures(host);
        }
        if (result != ARGAND_RESULT_OK && restore(host) != ARGAND_RESULT_OK)
            result = ARGAND_RESULT_TRANSPORT_FAILED;
    }
    if (result != ARGAND_RESULT_OK) {
        argand_ansi_diff_destroy(host->diff);
        argand_input_destroy(host->decoder);
        argand_release(&allocator, host, sizeof(*host), ARGAND_ALIGNMENT(ArgandPosixHost));
        return result;
    }
    host->open = true;
    *out = host;
    return ARGAND_RESULT_OK;
}

/* An answer that comes after the program is gone is typed into the shell: wait for it while it can still be read. */
static void await_answer(ArgandPosixHost *host)
{
    char bytes[256];
    const size_t open = host->line.answers ? host->line.owed + host->line.count : host->line.count;
    const uint32_t due = host->line.heard + (uint32_t)open;
    const bool keys = host->keys == ARGAND_KEY_RELEASES_ASKED && !host->keys_checked;
    for (int left = open && host->line.answers ? DRAIN_MS : LEAVE_MS; left > 0 &&
         (argand_input_attribute(host->decoder, 0, NULL) == ARGAND_TERMINAL_WAITING || colors_awaited(host) ||
          (keys && host->decoder->keys == ARGAND_INPUT_KEYS_ASKED) ||
          (open && argand_input_status_reports(host->decoder) != due));) {
        struct timespec before, after;
        struct pollfd input = {.fd = host->options.input_fd, .events = POLLIN};
        clock_gettime(CLOCK_MONOTONIC, &before);
        const int ready = poll(&input, 1, left);
        clock_gettime(CLOCK_MONOTONIC, &after);
        left -= (int)((after.tv_sec - before.tv_sec) * 1000 + (after.tv_nsec - before.tv_nsec) / 1000000);
        if (ready < 0 && errno == EINTR) continue;
        if (ready <= 0 || !(input.revents & POLLIN)) return;
        const ssize_t count = read(input.fd, bytes, sizeof bytes);
        if (count <= 0) return;
        for (size_t at = 0; at < (size_t)count;) {
            ArgandInputRead readout;
            if (argand_input_read(host->decoder, (ArgandByteView){bytes + at, (size_t)count - at}, host->time, &readout) != ARGAND_RESULT_OK ||
                !readout.consumed) return;
            at += readout.consumed;
        }
    }
}

static ArgandResult close_host(ArgandPosixHost *host)
{
    host->open = false;
    if (host->terminal_changed) await_answer(host);
    const ArgandResult restored = restore(host);
    ArgandEvent cancel;
    ArgandResult result = argand_input_cancel(host->decoder, host->time, ARGAND_CANCEL_HOST, &cancel);
    if (result == ARGAND_RESULT_OK) {
        ArgandDispatchResult discarded;
        result = argand_tree_dispatch(host->tree, &cancel, (ArgandByteView){0}, NULL, &discarded);
    }
    if (result == ARGAND_RESULT_OK && host->keys == ARGAND_KEY_RELEASES_COME) result = argand_tree_set_key_releases(host->tree, false);
    host->keys = ARGAND_KEY_RELEASES_OFF;
    return restored != ARGAND_RESULT_OK ? restored : result;
}

ArgandResult argand_posix_host_close(ArgandPosixHost *host)
{
    if (!host) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (host->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (!host->open) return ARGAND_RESULT_OK;
    host->busy = true;
    const ArgandResult result = close_host(host);
    host->busy = false;
    return result;
}

void argand_posix_host_destroy(ArgandPosixHost *host)
{
    if (!host || host->busy) return;
    (void)argand_posix_host_close(host);
    argand_input_destroy(host->decoder);
    argand_ansi_diff_destroy(host->diff);
    const ArgandAllocator allocator = host->allocator;
    argand_release(&allocator, host, sizeof(*host), ARGAND_ALIGNMENT(ArgandPosixHost));
}

ArgandResult argand_posix_host_set_after_resize(ArgandPosixHost *host, ArgandPosixAfterResize callback, void *context)
{
    if (!host) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!host->open || host->busy) return ARGAND_RESULT_WRONG_PHASE;
    host->after_resize = callback;
    host->resize_context = callback ? context : NULL;
    return ARGAND_RESULT_OK;
}

static ArgandResult resize_terminal(ArgandPosixHost *host, ArgandPosixStep *step)
{
    struct winsize terminal_size;
    int status;
    do {
        status = ioctl(host->options.input_fd, TIOCGWINSZ, &terminal_size);
    } while (status < 0 && errno == EINTR && !pending_signal(host));
    if (status < 0) return ARGAND_RESULT_TRANSPORT_FAILED;

    const ArgandCellSize size = {terminal_size.ws_col, terminal_size.ws_row};
    const ArgandCellSize pixels = {terminal_size.ws_xpixel, terminal_size.ws_ypixel};
    const bool same_pixels = host->sized && pixels.columns == host->pixels.columns && pixels.rows == host->pixels.rows;
    if (host->sized && size.columns == host->size.columns && size.rows == host->size.rows) {
        if (same_pixels) return ARGAND_RESULT_OK;
        host->pixels = pixels;
        return measure_cell(host, pixels, size);
    }
    ArgandResult result = argand_tree_publish(host->tree, size);
    if (result != ARGAND_RESULT_OK) return result;
    /* The terminal may have reflowed or cleared what it showed. */
    argand_ansi_diff_invalidate(host->diff);
    host->pixels = pixels;
    result = measure_cell(host, pixels, size);
    if (result != ARGAND_RESULT_OK) return result;
    host->sized = true;
    host->size = step->size = size;
    step->resized = true;
    const ArgandEvent event = {.kind = ARGAND_EVENT_RESIZE, .at = host->time, .data.resize = size};
    ArgandDispatchResult discarded;
    result = argand_tree_dispatch(host->tree, &event, (ArgandByteView){0}, NULL, &discarded);
    if (result == ARGAND_RESULT_OK && host->after_resize && !pending_signal(host))
        result = host->after_resize(host->resize_context, size);
    return result;
}

/* ---- a line that is slower than the pictures ---- */

static ArgandResult ask_line(ArgandPosixHost *host, uint64_t bytes)
{
    Line *line = &host->line;
    line->sent[line->count++] = (Sent){host->time, bytes};
    line->under_way += bytes;
    return write_terminal(host, BYTES("\x1b[5n"));
}

static ArgandTimeUs line_due(const Line *line)
{
    const ArgandTimeUs wait = line->answers ? STALL_US : ANSWER_US, at = line->sent[0].at;
    return at > UINT64_MAX - wait ? UINT64_MAX : at + wait;
}

/* Take what the terminal has answered. As long as answers are prompt, more may be under way, up to what the line holds;
 * when they are late, less. */
static void settle_line(ArgandPosixHost *host)
{
    Line *line = &host->line;
    const uint32_t heard = argand_input_status_reports(host->decoder);
    while (line->heard != heard) {
        ++line->heard;
        line->answers = line->spoke = true;
        line->silent = false;
        if (line->owed) { --line->owed; continue; }         /* answers come in the order of the questions */
        if (!line->count) continue;
        const Sent sent = line->sent[0];
        memmove(line->sent, line->sent + 1, --line->count * sizeof(Sent));
        line->under_way -= sent.bytes;
        line->trip = host->time - sent.at;
        if (!line->quick || line->trip < line->quick) line->quick = line->trip ? line->trip : 1;
        if (line->trip <= line->quick + PROMPT_US) line->room = line->room + sent.bytes < MOST_ROOM ? line->room + sent.bytes : MOST_ROOM;
        else if (line->trip > line->quick + BEHIND_US) line->room /= 2;
    }
    if (line->count && host->time >= line_due(line)) {
        /* Where it did answer and then stopped, an answer has got lost on the way: begin anew. */
        line->silent = !line->answers;
        line->owed = line->spoke ? 0 : line->owed + line->count;
        line->spoke = false;
        line->count = 0;
        line->under_way = 0;
    }
}

/* Whether another picture may go. One is always let go when nothing is under way, however large it is. */
static bool line_is_free(const ArgandPosixHost *host)
{
    const Line *line = &host->line;
    return !host->tuning.keep_up || !line->count || (line->count < AHEAD && line->under_way < line->room);
}

/* Send the tree's copied text to the terminal. The first time, ask the terminal what it can do. */
static ArgandResult share_copied(ArgandPosixHost *host, ArgandPosixStep *step)
{
    ArgandCopyStatus status;
    if (!host->options.capabilities.clipboard) return ARGAND_RESULT_OK;
    ArgandResult result = argand_clipboard_to_terminal(argand_tree_copied(host->tree), host->tuning.clipboard_bytes,
                                                       write_terminal, host, &status);
    if (result == ARGAND_RESULT_OK && status == ARGAND_COPY_SENT &&
        argand_input_attribute(host->decoder, ATTRIBUTE_CLIPBOARD, NULL) == ARGAND_TERMINAL_UNASKED) {
        result = write_terminal(host, BYTES("\x1b[c"));
        if (result == ARGAND_RESULT_OK)
            result = argand_input_expect_attributes(host->decoder, answer_due(host));
    }
    if (result == ARGAND_RESULT_OK) {
        step->copied = status;
        host->copy_open = status == ARGAND_COPY_SENT;
    }
    return result;
}

/* What the terminal says about text it was sent, once it says it. */
static void settle_copied(ArgandPosixHost *host, ArgandPosixStep *step)
{
    bool takes;
    if (!host->copy_open || argand_input_attribute(host->decoder, ATTRIBUTE_CLIPBOARD, &takes) == ARGAND_TERMINAL_WAITING) return;
    host->copy_open = false;
    step->copied = takes ? ARGAND_COPY_TAKEN : ARGAND_COPY_UNSURE;
}

/* What the terminal says about pictures, once it says it. */
static ArgandResult settle_pictures(ArgandPosixHost *host)
{
    ArgandTerminalAnswer answer;
    ArgandTerminalPictures *pictures = &host->presenter.capabilities.pictures, how = *pictures;
    if (!host->asking && !host->late) return ARGAND_RESULT_OK;
    const ArgandResult result = argand_pictures_answered(host->decoder, host->time, write_terminal, host, &answer, &how);
    if (result != ARGAND_RESULT_OK || (host->late && answer == ARGAND_TERMINAL_SILENT)) return result;
    host->asking = answer == ARGAND_TERMINAL_WAITING;
    host->late = answer == ARGAND_TERMINAL_SILENT;
    if (host->asking) return result;
    if (host->again) return ask_pictures(host);
    const ArgandTerminalPictures *given = &host->options.capabilities.pictures;
    /* A terminal that once said how, and is too busy to say it again, still shows them that way. */
    const bool unknown = pictures->way == ARGAND_PICTURES_ASK || pictures->way == ARGAND_PICTURES_CHARACTERS;
    if (given->way == ARGAND_PICTURES_ASK && (unknown || answer == ARGAND_TERMINAL_ANSWERED)) pictures->way = how.way;
    if (!given->colors) pictures->colors = how.colors;
    if (!given->image_pixels.columns) pictures->image_pixels = how.image_pixels;
    host->switched = pictures->way != ARGAND_PICTURES_CHARACTERS;
    return know_cell(host, how.cell);
}

/* One event through the tree and the application's callbacks. */
static ArgandResult dispatch_one(ArgandPosixHost *host, const ArgandEvent *event, ArgandByteView key_text,
                                   const ArgandDispatchPolicy *policy, ArgandPosixStep *step, ArgandDispatchResult *dispatch)
{
    ArgandResult result = argand_tree_dispatch(host->tree, event, key_text, policy, dispatch);
    if (result != ARGAND_RESULT_OK) return result;
    ++step->input_events;
    if (dispatch->copied && (result = share_copied(host, step)) != ARGAND_RESULT_OK) return result;
    if (dispatch->reserved && host->options.reserved_key) {
        result = host->options.reserved_key(host->options.reserved_context, event, key_text);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return host->options.after_input ? host->options.after_input(host->options.input_context, dispatch) : ARGAND_RESULT_OK;
}

/* The same, and what comes of it: a paste key nothing used pastes what this program copied, and a key that the event
 * pressed on the screen comes as if it had been typed. */
static ArgandResult dispatch_event(ArgandPosixHost *host, const ArgandEvent *event, ArgandByteView key_text,
                                   const ArgandDispatchPolicy *policy, ArgandPosixStep *step)
{
    ArgandDispatchResult dispatch;
    ArgandResult result = dispatch_one(host, event, key_text, policy, step, &dispatch);
    ArgandEventKind wanted;
    const ArgandEvent paste = {.kind = ARGAND_EVENT_PASTE, .at = event->at, .data.text = argand_tree_copied(host->tree)};
    if (result == ARGAND_RESULT_OK && policy && policy->clipboard && event->kind == ARGAND_EVENT_KEY && !dispatch.consumed &&
        !dispatch.reserved && paste.data.text.count && argand_clipboard_key(&event->data.key, &wanted) && wanted == ARGAND_EVENT_PASTE)
        result = dispatch_one(host, &paste, (ArgandByteView){0}, policy, step, &dispatch);
    ArgandEvent key = {.kind = ARGAND_EVENT_KEY, .at = event->at};
    if (result != ARGAND_RESULT_OK || !argand_tree_take_pressed_key(host->tree, &key.data.key, &key_text)) return result;
    return dispatch_event(host, &key, key_text, policy, step);
}

static ArgandResult read_terminal(ArgandPosixHost *host, const ArgandDispatchPolicy *given, ArgandPosixStep *step)
{
    char buffer[4096];
    struct pollfd input = {.fd = host->options.input_fd, .events = POLLIN};
    int ready;
    do {
        ready = poll(&input, 1, 0);
    } while (ready < 0 && errno == EINTR && !pending_signal(host));
    if (ready < 0 || (input.revents & (POLLERR | POLLHUP)))
        return ARGAND_RESULT_TRANSPORT_FAILED;

    ssize_t count = 0;
    /* Some controlling tty aliases cannot be polled. The raw read uses VMIN=0. */
    if (input.revents & (POLLIN | POLLNVAL)) {
        do {
            count = read(input.fd, buffer, sizeof(buffer));
        } while (count < 0 && errno == EINTR && !pending_signal(host));
        if (count < 0) {
            if (errno != EAGAIN && errno != EWOULDBLOCK) return ARGAND_RESULT_TRANSPORT_FAILED;
            count = 0;
        }
    }

    ArgandDispatchPolicy own = given ? *given : (ArgandDispatchPolicy){0};
    own.clipboard = own.clipboard || host->options.capabilities.clipboard;
    const ArgandDispatchPolicy *policy = given || own.clipboard ? &own : NULL;
    size_t offset = 0;
    while (!pending_signal(host)) {
        ArgandInputRead readout;
        ArgandResult result = argand_input_read(host->decoder,
            (ArgandByteView){buffer + offset, (size_t)count - offset}, host->time, &readout);
        if (result != ARGAND_RESULT_OK) return result;
        offset += readout.consumed;
        result = settle_keys(host);
        if (result != ARGAND_RESULT_OK) return result;
        if (readout.status == ARGAND_INPUT_PENDING && offset == (size_t)count) break;
        if (readout.status != ARGAND_INPUT_READY) continue;
        const ArgandEvent *event = &readout.event;
        const ArgandEventKind kind = event->kind;
        /* Input of a mode this host did not ask the terminal for is ignored,
         * including a focus-out report when focus reports are off. */
        if (kind == ARGAND_EVENT_RESIZE || (kind == ARGAND_EVENT_PASTE && !host->options.capabilities.bracketed_paste) ||
            (!host->options.capabilities.pointer && kind >= ARGAND_EVENT_POINTER_DOWN && kind <= ARGAND_EVENT_WHEEL) ||
            (kind == ARGAND_EVENT_HOST_CANCEL && event->data.reason == ARGAND_CANCEL_FOCUS_LOSS && !host->options.report_focus)) {
            /* The keys are let go somewhere else. */
            if (kind == ARGAND_EVENT_HOST_CANCEL && host->keys == ARGAND_KEY_RELEASES_COME) {
                result = argand_tree_let_go_keys(host->tree, event->at);
                if (result != ARGAND_RESULT_OK) return result;
            }
            continue;
        }
        result = dispatch_event(host, event, readout.key_text, policy, step);
        if (result != ARGAND_RESULT_OK) return result;
        /* Another host of this tree has releases and this terminal does not: its key would stay down. */
        if (kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE && host->keys != ARGAND_KEY_RELEASES_COME &&
            argand_tree_key_releases(host->tree)) {
            ArgandEvent up = *event;
            up.data.key.state = ARGAND_KEY_RELEASE;
            result = dispatch_event(host, &up, (ArgandByteView){0}, policy, step);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    /* Copied by the program, outside a dispatch. */
    const ArgandResult result = argand_tree_take_copied(host->tree) ? share_copied(host, step) : ARGAND_RESULT_OK;
    settle_copied(host, step);
    return result;
}

static ArgandResult drive(ArgandPosixHost *host, const ArgandDispatchPolicy *policy, ArgandPosixStep *step)
{
    if (pending_signal(host)) return ARGAND_RESULT_OK;
    ArgandResult result = argand_tree_tick(host->tree, host->time, host->options.motion);
    if (result != ARGAND_RESULT_OK || pending_signal(host)) return result;
    result = resize_terminal(host, step);
    if (result != ARGAND_RESULT_OK || pending_signal(host)) return result;
    result = read_terminal(host, policy, step);
    if (result != ARGAND_RESULT_OK || pending_signal(host)) return result;

    result = use_colors(host);
    if (result != ARGAND_RESULT_OK || pending_signal(host)) return result;
    result = settle_pictures(host);
    if (result != ARGAND_RESULT_OK || pending_signal(host)) return result;

    settle_line(host);
    const bool pending = argand_tree_pending(host->tree) != ARGAND_INVALIDATE_NONE;
    if (!line_is_free(host)) {
        host->held = host->held || pending || step->resized;
        return ARGAND_RESULT_OK;
    }
    const bool dirty = pending || host->held;
    host->held = false;
    if (dirty) {
        result = argand_tree_publish(host->tree, host->size);
        if (result != ARGAND_RESULT_OK || pending_signal(host)) return result;
    }
    const bool still = !dirty && !step->resized;
    const bool settle = still && argand_ansi_diff_held(host->diff) && host->time - host->drawn >= SETTLE_US;
    if (still && !settle && !argand_ansi_diff_pending(host->diff) && !host->switched) return ARGAND_RESULT_OK;
    host->switched = false;
    (void)argand_ansi_diff_set_tolerance(host->diff, settle ? 0 : host->tuning.color_tolerance);
    host->presentation_started = true;
    const bool synchronized = !host->tuning.unsynchronized;
    host->bracket_open = synchronized;
    /* The tree's damage lets the differ leave the rows that did not change. */
    ArgandDamageView damage;
    const bool known = argand_tree_damage(host->tree, &damage) == ARGAND_RESULT_OK;
    const uint64_t before = argand_ansi_diff_stats(host->diff).bytes;
    result = host->tuning.present == ARGAND_POSIX_PRESENT_FULL
        ? argand_ansi_diff_present_full(host->diff, &host->presenter, argand_tree_frame(host->tree), synchronized)
        : argand_ansi_diff_present(host->diff, &host->presenter, argand_tree_frame(host->tree), known ? &damage : NULL, synchronized);
    if (result == ARGAND_RESULT_OK) host->bracket_open = false;
    host->drawn = host->time;
    step->presented = result == ARGAND_RESULT_OK;
    const uint64_t bytes = argand_ansi_diff_stats(host->diff).bytes - before;
    if (result == ARGAND_RESULT_OK && host->tuning.keep_up && !host->line.silent && bytes) result = ask_line(host, bytes);
    return result;
}

ArgandResult argand_posix_host_step(ArgandPosixHost *host, ArgandTimeUs now, const ArgandDispatchPolicy *policy,
                                    ArgandPosixStep *out)
{
    if (!host || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!host->open || host->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (now < host->time) return ARGAND_RESULT_OUT_OF_RANGE;

    host->busy = true;
    host->time = now;
    ArgandPosixStep step = {.size = host->size};
    ArgandResult result = drive(host, policy, &step);
    const ArgandPictureWay way = host->presenter.capabilities.pictures.way;
    step.pictures = way == ARGAND_PICTURES_ASK ? way : argand_ansi_diff_stats(host->diff).picture_way;
    step.color = host->presenter.capabilities.color;
    step.color_reason = host->color_reason;
    step.key_releases = host->keys;
    step.signal_number = pending_signal(host);
    if (result != ARGAND_RESULT_OK || step.signal_number) {
        step.cleanup_result = close_host(host);
        if (step.signal_number) result = step.cleanup_result;
    }
    host->busy = false;
    *out = step;
    return result;
}

bool argand_posix_host_input_deadline(const ArgandPosixHost *host, ArgandTimeUs *out)
{
    if (!host || !host->open || !out) return false;
    bool waits = argand_input_deadline(host->decoder, out);
    if (host->keys == ARGAND_KEY_RELEASES_ASKED && (!waits || host->keys_due < *out)) {
        *out = host->keys_due;
        waits = true;
    }
    if (!line_is_free(host)) {
        const ArgandTimeUs due = line_due(&host->line);
        if (host->held && (!waits || due < *out)) { *out = due; waits = true; }
        return waits;
    }
    if (!argand_ansi_diff_pending(host->diff)) return waits;
    const ArgandTimeUs next = host->drawn > UINT64_MAX - FRAME_US ? UINT64_MAX : host->drawn + FRAME_US;
    if (!waits || next < *out) *out = next;
    return true;
}

ArgandResult argand_posix_host_tune(ArgandPosixHost *host, const ArgandPosixHostTuning *tuning)
{
    if (!host || !tuning ||
        (tuning->present != ARGAND_POSIX_PRESENT_DIFFERENTIAL && tuning->present != ARGAND_POSIX_PRESENT_FULL) ||
        tuning->color_tolerance > ARGAND_ANSI_TOLERANCE_LIMIT || (unsigned)tuning->colors > ARGAND_COLORS_NONE)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!host->open) return ARGAND_RESULT_WRONG_PHASE;
    argand_ansi_diff_invalidate(host->diff);
    if (host->options.capabilities.pointer && tuning->hover != host->tuning.hover) {
        const size_t from = tuning->hover ? MODE_BUTTONS : MODE_MOTION;
        const size_t to = tuning->hover ? MODE_MOTION : MODE_BUTTONS;
        /* Record both before writing, so a partial write still gets both disabled on close. */
        host->enabled_modes |= 1u << to;
        ArgandResult result = write_terminal(host, modes[from].disable);
        if (result == ARGAND_RESULT_OK) {
            host->enabled_modes &= ~(1u << from);
            result = write_terminal(host, modes[to].enable);
        }
        if (result != ARGAND_RESULT_OK) {
            host->enabled_modes |= 1u << from | 1u << to;
            return result;
        }
    }
    const bool begins = tuning->keep_up && !host->tuning.keep_up;
    host->tuning = *tuning;
    if (!begins) return ARGAND_RESULT_OK;
    /* Ask before the next picture: how far behind it is by now, or how long the way is with nothing on it. What is known
     * of this terminal stays known: one that has answered is waited for, however long the queue is that it has by now. */
    settle_line(host);
    const Line known = host->line;
    host->line = (Line){.room = FIRST_ROOM, .heard = known.heard, .answers = known.answers, .owed = known.owed + known.count};
    return ask_line(host, 0);
}

ArgandResult argand_posix_host_present_stats(const ArgandPosixHost *host, ArgandAnsiDiffStats *out)
{
    if (!host || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = argand_ansi_diff_stats(host->diff);
    return ARGAND_RESULT_OK;
}
