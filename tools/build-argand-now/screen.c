/* What build-argand-now shows: a scene of the SDK's stock components, and the name above it. The website plays a build
 * that was recorded on the same screen (apps/front/building.c). */
#include "show.h"
#include "source.h"

#include <argand/json.h>

#include <math.h>
#include <string.h>

enum { MOST_BARS = 36 };

/* ---- the screen ------------------------------------------------------ */

static const char made[] =
    "[{\"op\": \"panel\", \"id\": \"screen\", \"fill\": \"#120a13\"},"
    " {\"op\": \"box\", \"id\": \"page\", \"parent\": \"screen\", \"kind\": \"column\"},"
    " {\"op\": \"panel\", \"id\": \"word\", \"parent\": \"page\", \"paintHook\": \"word\"},"
    " {\"op\": \"box\", \"id\": \"body\", \"parent\": \"page\", \"kind\": \"row\"},"
    " {\"op\": \"box\", \"id\": \"left\", \"parent\": \"body\", \"kind\": \"column\"},"
    " {\"op\": \"panel\", \"id\": \"steps-panel\", \"parent\": \"left\", \"framed\": true, \"glyphs\": {\"style\": \"rounded\"}, \"border\": {\"foreground\": \"#452742\"},"
    "  \"fill\": \"#1b0f1c\", \"title\": {\"text\": \" BUILD \", \"style\": {\"foreground\": \"#9d6d90\"}}, \"padding\": {\"left\": 1, \"top\": 0, \"right\": 1, \"bottom\": 0}},"
    " {\"op\": \"box\", \"id\": \"steps\", \"parent\": \"steps-panel\", \"kind\": \"column\", \"item\": {\"growColumns\": true, \"rows\": {\"min\": 1, \"max\": 1, \"bounded\": true}}},"
    " {\"op\": \"panel\", \"id\": \"pace-panel\", \"parent\": \"left\", \"framed\": true, \"glyphs\": {\"style\": \"rounded\"}, \"border\": {\"foreground\": \"#452742\"},"
    "  \"fill\": \"#1b0f1c\", \"title\": {\"text\": \" FILES A SECOND \", \"style\": {\"foreground\": \"#9d6d90\"}}, \"padding\": {\"left\": 1, \"top\": 0, \"right\": 1, \"bottom\": 0}},"
    " {\"op\": \"plot\", \"id\": \"pace\", \"parent\": \"pace-panel\", \"kind\": \"bars\", \"sampling\": \"half-block\", \"foreground\": \"#c465f5\", \"barGap\": 0, \"barFill\": 1,"
    "  \"domain\": {\"y\": {\"min\": 0, \"max\": 4}}, \"data\": [{\"y\": 0}]},"
    " {\"op\": \"panel\", \"id\": \"log-panel\", \"parent\": \"body\", \"framed\": true, \"glyphs\": {\"style\": \"rounded\"}, \"border\": {\"foreground\": \"#452742\"},"
    "  \"fill\": \"#1b0f1c\", \"title\": {\"text\": \" WHAT IT SAYS \", \"style\": {\"foreground\": \"#9d6d90\"}}, \"padding\": {\"left\": 1, \"top\": 0, \"right\": 1, \"bottom\": 0}},"
    " {\"op\": \"box\", \"id\": \"log\", \"parent\": \"log-panel\", \"kind\": \"column\", \"item\": {\"growColumns\": true, \"rows\": {\"min\": 1, \"max\": 1, \"bounded\": true}}},"
    " {\"op\": \"box\", \"id\": \"along\", \"parent\": \"page\", \"kind\": \"row\", \"gap\": 2, \"padding\": {\"left\": 2, \"right\": 2, \"top\": 0, \"bottom\": 0},"
    "  \"items\": [{\"growColumns\": true}, {\"columns\": {\"min\": 4, \"max\": 4, \"bounded\": true}}, {\"columns\": {\"min\": 7, \"max\": 7, \"bounded\": true}}]},"
    " {\"op\": \"progress\", \"id\": \"bar\", \"parent\": \"along\", \"value\": 0, \"maximum\": 1000, \"ramp\": {\"kind\": \"eighths-right\"},"
    "  \"filled\": {\"foreground\": \"#ff8b3d\", \"background\": \"#281629\"}, \"remaining\": {\"foreground\": \"#281629\", \"background\": \"#281629\"}},"
    " {\"op\": \"label\", \"id\": \"percent\", \"parent\": \"along\", \"align\": \"end\", \"foreground\": \"#fff1ea\", \"text\": \"\"},"
    " {\"op\": \"label\", \"id\": \"clock\", \"parent\": \"along\", \"align\": \"end\", \"foreground\": \"#9d6d90\", \"text\": \"\"},"
    " {\"op\": \"box\", \"id\": \"foot\", \"parent\": \"page\", \"kind\": \"row\", \"gap\": 2, \"padding\": {\"left\": 2, \"right\": 2, \"top\": 0, \"bottom\": 0},"
    "  \"items\": [{\"growColumns\": true}, {}]},"
    " {\"op\": \"label\", \"id\": \"state\", \"parent\": \"foot\", \"ellipsis\": true, \"foreground\": \"#e2c1d1\", \"text\": \"\"},"
    " {\"op\": \"label\", \"id\": \"keys\", \"parent\": \"foot\", \"align\": \"end\", \"foreground\": \"#9d6d90\", \"text\": \"\"}]";

static ArgandResult send(Screen *screen, const char *commands)
{
    const ArgandResult result = argand_scene_command(screen->scene, (ArgandByteView){commands, strlen(commands)});
    if (result != ARGAND_RESULT_OK) fprintf(screen->run->log ? screen->run->log : stderr, "the screen: %s\n", argand_scene_error(screen->scene));
    return result;
}

ArgandResult screen_make(Screen *screen)
{
    ArgandResult result = send(screen, made);
    for (int i = 0; result == ARGAND_RESULT_OK && i < screen->run->count; ++i) {
        char text[900];
        snprintf(text, sizeof text,
                 "[{\"op\": \"box\", \"id\": \"step%d\", \"parent\": \"steps\", \"kind\": \"row\", \"gap\": 1, \"items\": [{\"columns\": {\"min\": 1, \"max\": 1, \"bounded\": true}},"
                 " {\"growColumns\": true}, {\"columns\": {\"min\": 8, \"max\": 8, \"bounded\": true}}]},"
                 " {\"op\": \"label\", \"id\": \"mark%d\", \"parent\": \"step%d\", \"text\": \"·\", \"foreground\": \"#633b5d\"},"
                 " {\"op\": \"label\", \"id\": \"name%d\", \"parent\": \"step%d\", \"text\": \"%s\", \"ellipsis\": true, \"foreground\": \"#9d6d90\"},"
                 " {\"op\": \"label\", \"id\": \"took%d\", \"parent\": \"step%d\", \"text\": \"\", \"align\": \"end\", \"foreground\": \"#9d6d90\"}]",
                 i, i, i, i, i, screen->run->step[i].title, i, i);
        result = send(screen, text);
    }
    for (int i = 0; result == ARGAND_RESULT_OK && i < LINES_SHOWN; ++i) {
        char text[200];
        snprintf(text, sizeof text, "{\"op\": \"label\", \"id\": \"log%d\", \"parent\": \"log\", \"text\": \"\", \"ellipsis\": true, \"foreground\": \"#9d6d90\"}", i);
        result = send(screen, text);
    }
    return result;
}

ArgandResult screen_arrange(Screen *screen, ArgandCellSize size)
{
    const int w = (int)size.columns, h = (int)size.rows, steps = screen->run->count + 2;
    const int word = h < 16 || w < 40 ? 0 : h >= 34 ? h * 2 / 5 : h - steps - 4 < 8 ? h - steps - 4 > 4 ? h - steps - 4 : 5 : h * 2 / 5;
    const int body = h - word - 3;
    const bool beside = w >= 84;
    const int left = w >= 120 ? 40 : 34, pace = beside && body - steps >= 5 ? body - steps : 0;
    char text[1400], first[120];
    if (beside) snprintf(first, sizeof first, "{\"columns\": {\"min\": %d, \"max\": %d, \"bounded\": true}, \"growRows\": true}", left, left);
    else snprintf(first, sizeof first, "{\"growColumns\": true, \"rows\": {\"min\": %d, \"max\": %d, \"bounded\": true}}", steps, steps);
    screen->size = size;
    screen->arranged = false;
    screen->bars = left - 4;
    screen->log_rows = (beside ? body : body - steps) - 2;
    if (screen->log_rows < 0) screen->log_rows = 0;
    if (screen->log_rows > LINES_SHOWN) screen->log_rows = LINES_SHOWN;
    snprintf(text, sizeof text,
             "[{\"op\": \"box\", \"id\": \"page\", \"parent\": \"screen\", \"kind\": \"column\", \"items\": [{\"growColumns\": true, \"rows\": {\"min\": %d, \"max\": %d, \"bounded\": true}},"
             " {\"growColumns\": true, \"growRows\": true}, {\"growColumns\": true, \"rows\": {\"min\": 2, \"max\": 2, \"bounded\": true}},"
             " {\"growColumns\": true, \"rows\": {\"min\": 1, \"max\": 1, \"bounded\": true}}]},"
             " {\"op\": \"box\", \"id\": \"body\", \"parent\": \"page\", \"kind\": \"%s\", \"gap\": %d, \"padding\": {\"left\": 1, \"right\": 1, \"top\": 0, \"bottom\": 0},"
             "  \"items\": [%s, {\"growColumns\": true, \"growRows\": true}]},"
             " {\"op\": \"box\", \"id\": \"left\", \"parent\": \"body\", \"kind\": \"column\", \"items\": [{\"growColumns\": true, \"rows\": {\"min\": %d, \"max\": %d, \"bounded\": true}},"
             "  {\"growColumns\": true, \"rows\": {\"min\": %d, \"max\": %d, \"bounded\": true}}]}]",
             word, word, beside ? "row" : "column", beside ? 1 : 0,
             first,
             steps, steps, pace, pace);
    const ArgandResult result = send(screen, text);
    screen->arranged = result == ARGAND_RESULT_OK;
    return result;
}

/* ---- what changes ---------------------------------------------------- */

/* A label, if it says something else now. slot is its place among those that are remembered. */
static void say(Screen *screen, int slot, const char *id, int number, const char *text, const char *color)
{
    char now[sizeof screen->said[0]], name[32];
    snprintf(now, sizeof now, "%s%s", color, text);
    if (!strcmp(now, screen->said[slot])) return;
    memcpy(screen->said[slot], now, sizeof now);
    if (number < 0) snprintf(name, sizeof name, "%s", id);
    else snprintf(name, sizeof name, "%s%d", id, number);
    ArgandJsonWriter *out = screen->writer;
    (void)argand_json_write_begin(out, '{');
    (void)argand_json_write_key(out, "op"); (void)argand_json_write_text(out, "label");
    (void)argand_json_write_key(out, "id"); (void)argand_json_write_text(out, name);
    (void)argand_json_write_key(out, "text"); (void)argand_json_write_text(out, text);
    (void)argand_json_write_key(out, "foreground"); (void)argand_json_write_text(out, color);
    (void)argand_json_write_end(out);
}

void time_text(char *to, size_t room, double seconds)
{
    const int whole = (int)seconds;
    if (whole < 60) snprintf(to, room, "%.1f s", seconds);
    else snprintf(to, room, "%d:%02d", whole / 60, whole % 60);
}

ArgandResult screen_refresh(Screen *screen, double now)
{
    const Run *run = screen->run;
    const double goal = run_share(run, now);
    const bool still = screen->still;
    screen->filled = still || goal < screen->filled || goal - screen->filled < 0.001 ? goal : screen->filled + (goal - screen->filled) * 0.2;
    const float filled = (float)screen->filled, failed = run->failed ? 1.0f : 0.0f;
    ArgandResult result = argand_shader_set(screen->shader, (ArgandByteView){"iFilled", 7}, &filled, 1);
    if (result == ARGAND_RESULT_OK) result = argand_shader_set(screen->shader, (ArgandByteView){"iFailed", 7}, &failed, 1);
    if (result != ARGAND_RESULT_OK) return result;

    argand_json_writer_reset(screen->writer);
    (void)argand_json_write_begin(screen->writer, '[');
    const size_t empty = argand_json_writer_view(screen->writer).count;
    char text[LINE_BYTES + 64];
    int slot = 0;
    for (int i = 0; i < run->count; ++i) {
        static const char *const turn[] = {"⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"};
        const Step *step = &run->step[i];
        const bool runs = step->state == STEP_RUNS;
        say(screen, slot++, "mark", i, step->state == STEP_DONE ? "✓" : step->state == STEP_FAILED ? "✗" : !runs ? "·" : still ? "▸" : turn[(int)(now * 12.0) % 10],
            step->state == STEP_DONE ? "#8fd8a4" : step->state == STEP_FAILED ? "#ff7468" : runs ? "#ff8b3d" : "#633b5d");
        say(screen, slot++, "name", i, step->title, step->state == STEP_WAITS ? "#9d6d90" : step->state == STEP_DONE ? "#e2c1d1" : "#fff1ea");
        *text = 0;
        if (runs && step->total == 100) snprintf(text, sizeof text, "%d%%", step->done);
        else if (runs && step->total) snprintf(text, sizeof text, "%d/%d", step->done, step->total);
        else if (step->state != STEP_WAITS) time_text(text, sizeof text, runs ? floor(now - step->began) : step->took);
        say(screen, slot++, "took", i, text, runs ? "#f7c65f" : "#9d6d90");
    }
    /* A question takes the place of the lines. */
    char ask[12][LINE_BYTES] = {{0}};
    if (screen->asks) {
        const Source *s = screen->asks;
        const int most = screen->size.columns >= 120 ? 64 : 16;
        snprintf(ask[0], sizeof ask[0], s->published ? "Release %s of Argand is newer than this source." : "This source is not as Argand %s was released.", s->release);
        snprintf(ask[2], sizeof ask[2], "Release  %-8s sha256 %.*s", s->release, most, s->theirs);
        snprintf(ask[3], sizeof ask[3], "Yours    %-8s sha256 %.*s", s->version, most, s->yours);
        snprintf(ask[5], sizeof ask[5], "%d file%s changed, %d added, %d missing.", s->changed, s->changed == 1 ? "" : "s", s->added, s->missing);
        snprintf(ask[7], sizeof ask[7], "Do you want to see what differs?");
        snprintf(ask[9], sizeof ask[9], "D      show the files and their lines");
        snprintf(ask[10], sizeof ask[10], "Enter  build this source as it is");
        snprintf(ask[11], sizeof ask[11], "Q      leave");
    }
    /* The newest line is the brightest; those before it fade into the panel. What went wrong does not fade. */
    const unsigned long kept = run->lines < LINES_KEPT ? run->lines : LINES_KEPT, shown = kept < (unsigned long)screen->log_rows ? kept : (unsigned long)screen->log_rows;
    for (int i = 0; i < LINES_SHOWN; ++i) {
        if (screen->asks) {
            /* With few rows there are no empty ones, and what matters most comes first. */
            static const int few[12] = {0, 5, 2, 3, 7, 9, 10, 11, 1, 1, 1, 1};
            const int row = i >= 12 ? 1 : screen->log_rows < 12 ? few[i] : i;
            say(screen, slot++, "log", i, i < screen->log_rows ? ask[row] : "", !row ? "#ff8b3d" : row == 3 ? "#8fd8a4" : row == 7 ? "#fff1ea" : row > 7 ? "#f7c65f" : "#e2c1d1");
            continue;
        }
        if ((unsigned long)i >= shown) { say(screen, slot++, "log", i, "", "#9d6d90"); continue; }
        const unsigned long age = shown - 1 - (unsigned long)i;
        const Line *line = &run->line[(run->lines - 1 - age) % LINES_KEPT];
        const double part = run->failed ? 0.85 : exp(-(double)age / (screen->log_rows * 0.45 + 1.0)) * 0.9 + 0.1;
        char color[8];
        snprintf(color, sizeof color, "#%02x%02x%02x", (unsigned)(0x45 + (0xff - 0x45) * part), (unsigned)(0x27 + (0xe0 - 0x27) * part), (unsigned)(0x42 + (0xe4 - 0x42) * part));
        say(screen, slot++, "log", i, line->text, line->bad ? "#ff7468" : color);
    }
    snprintf(text, sizeof text, "%d%%", (int)(screen->filled * 100.0 + 0.0001));
    say(screen, slot++, "percent", -1, text, "#fff1ea");
    time_text(text, sizeof text, floor((screen->over > 0.0 ? screen->over : now) - screen->began));
    say(screen, slot++, "clock", -1, text, "#9d6d90");
    const bool narrow = screen->size.columns < 90;
    const char *keys = screen->stays ? "" : screen->asks ? narrow ? "D differences  Enter build  Q leave" : "D  show what differs    Enter  build it as it is    Q  leave" : screen->finished ? narrow ? "Enter Gallery  S Argand Stage  Q leave" : "Enter  open the Gallery    S  open Argand Stage    Q  leave" :
                       run->failed ? narrow ? "R try again  Q leave" : "R  try again    Q  leave" : narrow ? "Q stop" : "Q  stop";
    if (screen->finished) say(screen, slot++, "state", -1, "Argand is built.", "#8fd8a4");
    else if (run->failed) {
        snprintf(text, sizeof text, "%s: this did not work. All it said is in build/build-argand-now.log", run->step[run->at].title);
        say(screen, slot++, "state", -1, text, "#ff7468");
    } else if (screen->asks) say(screen, slot++, "state", -1, "Waiting for you.", "#e2c1d1");
    else say(screen, slot++, "state", -1, run->step[run->at < run->count ? run->at : run->count - 1].doing, "#e2c1d1");
    say(screen, slot++, "keys", -1, keys, screen->finished || run->failed || screen->asks ? "#f7c65f" : "#9d6d90");
    if (argand_json_writer_view(screen->writer).count > empty) {
        (void)argand_json_write_end(screen->writer);
        result = argand_json_writer_status(screen->writer);
        if (result == ARGAND_RESULT_OK) result = argand_scene_command(screen->scene, argand_json_writer_view(screen->writer));
        if (result != ARGAND_RESULT_OK) return result;
    }

    const int room = (int)strlen(keys), wide = (int)screen->size.columns;
    if (screen->sent.room != room || screen->sent.wide != wide) {
        screen->sent.room = room;             /* what is said gives way to the keys */
        screen->sent.wide = wide;
        const int rest = wide - room - 6 > 0 ? wide - room - 6 : 0;
        snprintf(text, sizeof text, "{\"op\": \"box\", \"id\": \"foot\", \"kind\": \"row\", \"gap\": 2, \"padding\": {\"left\": 2, \"right\": 2, \"top\": 0, \"bottom\": 0},"
                 " \"items\": [{\"columns\": {\"min\": %d, \"max\": %d, \"bounded\": true}}, {\"columns\": {\"min\": %d, \"max\": %d, \"bounded\": true}}]}", rest, rest, room, room);
        result = send(screen, text);
        if (result != ARGAND_RESULT_OK) return result;
    }
    const int fine = (int)(screen->filled * 1000.0), count = run->second;
    if (fine != screen->sent.bar) {
        screen->sent.bar = fine;
        snprintf(text, sizeof text, "{\"op\": \"progress\", \"id\": \"bar\", \"value\": %d, \"maximum\": 1000, \"filled\": {\"foreground\": \"%s\", \"background\": \"#281629\"}}", fine, screen->finished ? "#8fd8a4" : "#ff8b3d");
        result = send(screen, text);
    }
    if (result == ARGAND_RESULT_OK && !screen->finished && (screen->sent.second != (int)(now - screen->began) || screen->sent.bars != screen->bars)) {
        const int bars = screen->sent.bars = screen->bars;
        screen->sent.second = (int)(now - screen->began);
        char data[MOST_BARS * 24 + 200];
        double most = 4.0;
        const int from = count + 1 > bars ? count + 1 - bars : 0;
        for (int i = from; i <= count; ++i) most = fmax(most, run->each_second[i]);
        int n = snprintf(data, sizeof data, "{\"op\": \"plot\", \"id\": \"pace\", \"domain\": {\"y\": {\"min\": 0, \"max\": %g}}, \"data\": [", most);
        for (int i = 0; i < bars; ++i)
            n += snprintf(data + n, sizeof data - (size_t)n, "%s{\"y\": %g}", i ? ", " : "", from + i <= count ? (double)run->each_second[from + i] : 0.0);
        snprintf(data + n, sizeof data - (size_t)n, "]}");
        result = send(screen, data);
    }
    return result;
}

ArgandResult screen_word(void *user, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Screen *screen = user;
    if (!assigned.columns || !assigned.rows) return ARGAND_RESULT_OK;
    return argand_paint_shade(paint, (ArgandCellRect){{0, 0}, assigned}, argand_shader_shade, screen->shader);
}
