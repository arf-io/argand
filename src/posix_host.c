#define _XOPEN_SOURCE 700

#include <argand/posix_host.h>

#include "allocator.h"
#include "present_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

#define BYTES(s) ((ArgandByteView){s, sizeof(s) - 1})

static const int signals[] = {SIGINT, SIGTERM, SIGHUP, SIGQUIT};
#define SIGNAL_COUNT (sizeof(signals) / sizeof(signals[0]))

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
};
#define MODE_COUNT (sizeof(modes) / sizeof(modes[0]))
/* Button tracking and any-motion tracking share one place in the order. */
enum { MODE_BUTTONS = 4, MODE_MOTION = 5 };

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
    unsigned enabled_modes;
    int prior_output_flags;
    bool open, busy, restoring, terminal_changed, flags_changed;
    bool sized, presentation_started, bracket_open;
    ArgandTimeUs drawn;         /* when the latest frame went out */
};
enum { SETTLE_US = 250000 };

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

static ArgandResult restore(ArgandPosixHost *host)
{
    host->restoring = true;
    ArgandResult result = ARGAND_RESULT_OK;
    /* A frame write that failed part way can leave the terminal holding updates. */
    if (host->bracket_open && write_terminal(host, BYTES("\x1b[?2026l")) != ARGAND_RESULT_OK)
        result = ARGAND_RESULT_TRANSPORT_FAILED;
    host->bracket_open = false;
    if (host->presentation_started && write_terminal(host, BYTES("\x1b[0m")) != ARGAND_RESULT_OK)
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
                                    o->capabilities.pointer};
    for (size_t i = 0; i < MODE_COUNT; ++i) {
        if (!enable[i]) continue;
        host->enabled_modes |= 1u << i;
        const ArgandResult result = write_terminal(host, modes[i].enable);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return pending_signal(host) ? ARGAND_RESULT_TRANSPORT_FAILED : ARGAND_RESULT_OK;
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
    const char *no_color = getenv("NO_COLOR");
    return (ArgandPosixTerminalHints){.term = getenv("TERM"), .color_term = getenv("COLORTERM"), .locale = locale, .no_color = no_color && *no_color};
}

ArgandResult argand_posix_terminal_probe(int input_fd, int output_fd, const ArgandPosixTerminalHints *hints,
                                         ArgandPosixTerminalReport *out)
{
    if (!out || input_fd < -1 || output_fd < 0) return ARGAND_RESULT_INVALID_ARGUMENT;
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
    static const char *const basic[] = {"ansi", "vt100", "vt102", "vt220", "linux", "cygwin"};
    const bool extensions = family_list(term, enhanced, sizeof(enhanced) / sizeof(*enhanced));
    const bool ansi = extensions || family_list(term, basic, sizeof(basic) / sizeof(*basic));
    const bool interactive = ansi && output.tty && (output.flags & O_ACCMODE) != O_RDONLY;
    const bool can_host = interactive && (input.flags & O_ACCMODE) != O_WRONLY && same_terminal(input, output);
    const bool utf8 = utf8_locale(selected.locale);
    ArgandColorMode color = ARGAND_COLOR_MONO;
    if (interactive && !selected.no_color) {
        const char *hint = selected.color_term ? selected.color_term : "";
        const size_t length = strlen(hint);
        if (ascii_equals(hint, length, "truecolor") || ascii_equals(hint, length, "24bit") ||
            ends_with(term, "-direct") || ends_with(term, "-truecolor")) color = ARGAND_COLOR_TRUECOLOR;
        else if (ends_with(term, "-256color")) color = ARGAND_COLOR_INDEXED;
    }
    *out = (ArgandPosixTerminalReport){
        .capabilities = {
            .color = color, .interactive = interactive, .utf8 = utf8,
            .glyphs = utf8 && (!interactive || extensions) ? ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE : 0,
            .pointer = can_host && extensions, .bracketed_paste = can_host && extensions,
            .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO},
        },
        .input_tty = input.tty, .output_tty = output.tty, .host_available = can_host,
    };
    return ARGAND_RESULT_OK;
}

ArgandResult argand_posix_host_open(ArgandTree *tree, ArgandTimeUs now, const ArgandAllocator *provided,
                                    const ArgandPosixHostOptions *options, ArgandPosixHost **out)
{
    ArgandAllocator allocator;
    if (!tree || !options || !out || !argand_allocator_get(provided, &allocator) ||
        options->input_fd < 0 || options->output_fd < 0 || options->output_timeout_ms < 0 ||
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
        received_signal = 0;
        owner = host;
        result = start_terminal(host);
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

static ArgandResult close_host(ArgandPosixHost *host)
{
    host->open = false;
    const ArgandResult restored = restore(host);
    ArgandEvent cancel;
    ArgandResult result = argand_input_cancel(host->decoder, host->time, ARGAND_CANCEL_HOST, &cancel);
    if (result == ARGAND_RESULT_OK) {
        ArgandDispatchResult discarded;
        result = argand_tree_dispatch(host->tree, &cancel, (ArgandByteView){0}, NULL, &discarded);
    }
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
    if (host->sized && size.columns == host->size.columns && size.rows == host->size.rows)
        return ARGAND_RESULT_OK;
    ArgandResult result = argand_tree_publish(host->tree, size);
    if (result != ARGAND_RESULT_OK) return result;
    /* The terminal may have reflowed or cleared what it showed. */
    argand_ansi_diff_invalidate(host->diff);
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

static ArgandResult read_terminal(ArgandPosixHost *host, const ArgandDispatchPolicy *policy, ArgandPosixStep *step)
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

    size_t offset = 0;
    while (!pending_signal(host)) {
        ArgandInputRead readout;
        ArgandResult result = argand_input_read(host->decoder,
            (ArgandByteView){buffer + offset, (size_t)count - offset}, host->time, &readout);
        if (result != ARGAND_RESULT_OK) return result;
        offset += readout.consumed;
        if (readout.status == ARGAND_INPUT_PENDING && offset == (size_t)count) break;
        if (readout.status != ARGAND_INPUT_READY) continue;
        const ArgandEvent *event = &readout.event;
        const ArgandEventKind kind = event->kind;
        /* Input of a mode this host did not ask the terminal for is ignored,
         * including a focus-out report when focus reports are off. */
        if (kind == ARGAND_EVENT_RESIZE || (kind == ARGAND_EVENT_PASTE && !host->options.capabilities.bracketed_paste) ||
            (!host->options.capabilities.pointer && kind >= ARGAND_EVENT_POINTER_DOWN && kind <= ARGAND_EVENT_WHEEL) ||
            (kind == ARGAND_EVENT_HOST_CANCEL && event->data.reason == ARGAND_CANCEL_FOCUS_LOSS && !host->options.report_focus))
            continue;
        ArgandDispatchResult dispatch;
        result = argand_tree_dispatch(host->tree, event, readout.key_text, policy, &dispatch);
        if (result != ARGAND_RESULT_OK) return result;
        ++step->input_events;
        if (dispatch.reserved && host->options.reserved_key) {
            result = host->options.reserved_key(host->options.reserved_context, event, readout.key_text);
            if (result != ARGAND_RESULT_OK) return result;
        }
        if (host->options.after_input) {
            result = host->options.after_input(host->options.input_context, &dispatch);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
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

    const bool dirty = argand_tree_pending(host->tree) != ARGAND_INVALIDATE_NONE;
    if (dirty) {
        result = argand_tree_publish(host->tree, host->size);
        if (result != ARGAND_RESULT_OK || pending_signal(host)) return result;
    }
    const bool settle = !dirty && !step->resized;
    if (settle && (!argand_ansi_diff_held(host->diff) || host->time - host->drawn < SETTLE_US)) return ARGAND_RESULT_OK;
    (void)argand_ansi_diff_set_tolerance(host->diff, settle ? 0 : host->tuning.color_tolerance);
    host->presentation_started = true;
    const bool synchronized = !host->tuning.unsynchronized;
    host->bracket_open = synchronized;
    /* The tree's damage lets the differ leave the rows that did not change. */
    ArgandDamageView damage;
    const bool known = argand_tree_damage(host->tree, &damage) == ARGAND_RESULT_OK;
    result = host->tuning.present == ARGAND_POSIX_PRESENT_FULL
        ? argand_ansi_diff_present_full(host->diff, &host->presenter, argand_tree_frame(host->tree), synchronized)
        : argand_ansi_diff_present(host->diff, &host->presenter, argand_tree_frame(host->tree), known ? &damage : NULL, synchronized);
    if (result == ARGAND_RESULT_OK) host->bracket_open = false;
    host->drawn = host->time;
    step->presented = result == ARGAND_RESULT_OK;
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
    return host && host->open && argand_input_deadline(host->decoder, out);
}

ArgandResult argand_posix_host_tune(ArgandPosixHost *host, const ArgandPosixHostTuning *tuning)
{
    if (!host || !tuning ||
        (tuning->present != ARGAND_POSIX_PRESENT_DIFFERENTIAL && tuning->present != ARGAND_POSIX_PRESENT_FULL) ||
        tuning->color_tolerance > ARGAND_ANSI_TOLERANCE_LIMIT)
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
    host->tuning = *tuning;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_posix_host_present_stats(const ArgandPosixHost *host, ArgandAnsiDiffStats *out)
{
    if (!host || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = argand_ansi_diff_stats(host->diff);
    return ARGAND_RESULT_OK;
}
