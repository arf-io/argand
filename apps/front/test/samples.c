/* The lines that the front prints under its stops are ones that run. Each document in JSON is given to the scene it
 * belongs to: at the stop of an exhibit the exhibit itself, opened and running, and at any other a scene with nothing in
 * it, where it has to draw something. Each in C is compiled here and compared with what the front prints. */
#include "exhibit.h"
#include "../story.h"

#include <argand/window_transition.h>

#include <stdio.h>
#include <string.h>

static int failures;
static void check(bool ok, const char *of, const char *what)
{
    if (ok) return;
    ++failures;
    fprintf(stderr, "%.*s: %s\n", (int)strcspn(of, "\n"), of, what);
}

/* The lines of a sample as one text, with a single space for every run of them. */
static void joined(const Sample *sample, char *out, size_t size)
{
    size_t n = 0;
    for (int i = 0; i < SAMPLE_LINES && sample->lines[i]; ++i)
        for (const char *c = i ? " " : sample->lines[i], *next = i ? sample->lines[i] : NULL; c; c = next, next = NULL)
            for (; *c && n + 1 < size; ++c) if (*c != ' ' || (n && out[n - 1] != ' ')) out[n++] = *c;
    out[n] = 0;
}

static const Stop *stop_of(const Sample *sample)
{
    for (int i = 0; i < STOPS; ++i) if (!strcmp(stops[i].heading, sample->of)) return &stops[i];
    return NULL;
}
static const ExhibitSpec *exhibit_of(const Stop *stop)
{
    for (size_t i = 0; stop->piece && i < exhibit_count(); ++i) if (!strcmp(exhibit_spec(i)->id, stop->piece)) return exhibit_spec(i);
    return NULL;
}

/* A scene of its own has what the lines name and do not make: a small model. */
static const ExhibitSpec nothing = {.id = "nothing", .title = "Nothing", .document =
    "{\"size\":[60,20],\"steps\":[{\"op\":\"mesh\",\"id\":\"knot\",\"obj\":\"v -1 -1 0\\nv 1 -1 0\\nv 0 1 0\\nv 0 0 1\\nf 1 2 3\\nf 1 2 4\\nf 2 3 4\\nf 3 1 4\\n\"}]}"};

/* How many cells the lines have changed. */
static int changed(const ArgandFrame *before, const ArgandFrame *after)
{
    const ArgandCellSize size = argand_frame_size(after);
    int n = 0;
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView a, b;
            if (argand_frame_cell(before, (ArgandCellPoint){x, y}, &a) != ARGAND_RESULT_OK || argand_frame_cell(after, (ArgandCellPoint){x, y}, &b) != ARGAND_RESULT_OK) continue;
            n += a.glyph.count != b.glyph.count || (a.glyph.count && memcmp(a.glyph.data, b.glyph.data, a.glyph.count)) || memcmp(&a.style, &b.style, sizeof a.style);
        }
    return n;
}

static void run_document(const Sample *sample, const Stop *stop, const char *text)
{
    const ExhibitSpec *of = exhibit_of(stop);
    Exhibit exhibit;
    const ArgandCellSize size = {60, 20};
    if (!exhibit_open(&exhibit, of ? of : &nothing)) { check(false, sample->of, "its scene does not open"); exhibit_close(&exhibit); return; }
    for (ArgandTimeUs now = 0; now <= 1000000; now += 100000) exhibit_advance(&exhibit, now, size);
    ArgandFrame *before = exhibit_picture(&exhibit);
    check(exhibit_command(&exhibit, "%s", text), sample->of, exhibit.error);
    for (ArgandTimeUs now = 1100000; now <= 3000000; now += 100000) exhibit_advance(&exhibit, now, size);
    check(!exhibit.failed && exhibit.frame, sample->of, exhibit.failed ? exhibit.error : "no frame");
    check(before && exhibit.frame && changed(before, exhibit.frame) > 0, sample->of, "its lines draw nothing");
    /* And they go on drawing: a thing that plays once and is gone would leave an empty screen. */
    for (ArgandTimeUs now = 3100000; now <= 20000000; now += 100000) exhibit_advance(&exhibit, now, size);
    check(before && !exhibit.failed && exhibit.frame && changed(before, exhibit.frame) > 0, sample->of, "after twenty seconds its lines draw nothing");
    argand_frame_destroy(before);
    exhibit_close(&exhibit);
}

/* What is compiled, and what it says. */
#define RUNS(...) static const char said[] = #__VA_ARGS__; __VA_ARGS__
static const char *glyph_style(void)
{
    Exhibit exhibit;
    if (!exhibit_open(&exhibit, &nothing)) { exhibit_close(&exhibit); return ""; }
    ArgandTree *tree = argand_scene_tree(exhibit.scene);
    RUNS(argand_tree_set_glyph_style(tree, ARGAND_GLYPHS_SHAPES);)
    const bool ok = argand_tree_glyph_style(tree) == ARGAND_GLYPHS_SHAPES;
    exhibit_close(&exhibit);
    return ok ? said : "";
}
static const char *window_transition(void)
{
    ArgandWindowTransitionOptions options = {0};
    ArgandWindowTransition *window = NULL;
    RUNS(argand_window_transition_create( NULL, "origami", 2030, &options, &window);)
    const bool ok = window != NULL;
    argand_window_transition_destroy(window);
    return ok ? said : "";
}

int main(void)
{
    const int count = sizeof samples / sizeof samples[0];
    int documents = 0, calls = 0;
    for (int i = 0; i < count; ++i) {
        const Sample *sample = &samples[i];
        const Stop *stop = stop_of(sample);
        check(stop != NULL, sample->of, "no stop has this heading");
        check(sample->title[0] && sample->text[0], sample->of, "there is nothing more to say about it");
        for (int k = 0; k < i; ++k) check(strcmp(samples[k].of, sample->of) != 0, sample->of, "it has two samples");
        for (int k = 0; k < SAMPLE_LINES && sample->lines[k]; ++k) check(strlen(sample->lines[k]) <= SAMPLE_COLUMNS, sample->of, "a line is too long");
        check(!sample->made == !sample->lines[0], sample->of, "lines, and what they are written in, go together");
        if (!stop || !sample->made) continue;
        char text[SAMPLE_LINES * (SAMPLE_COLUMNS + 2)];
        joined(sample, text, sizeof text);
        if (!strcmp(sample->made, "JSON")) { ++documents; run_document(sample, stop, text); }
        if (!strcmp(sample->made, "C")) {
            ++calls;
            check(!strcmp(text, stop->piece ? window_transition() : glyph_style()), sample->of, "the call is not the one that is compiled here");
        }
    }
    check(documents >= 10 && calls == 2, "the front", "its samples were not read");
    /* And what does not run is refused. */
    Exhibit exhibit;
    if (exhibit_open(&exhibit, &nothing)) check(!exhibit_command(&exhibit, "%s", "{\"op\":\"plot\",\"id\":\"p\",\"kind\":\"pancake\"}"), "a chart that there is not", "it was taken");
    exhibit_close(&exhibit);
    printf("%d samples: %d documents run, %d calls compiled, %d failures\n", count, documents, calls, failures);
    return failures != 0;
}
