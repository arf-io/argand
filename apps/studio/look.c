/* How something comes and goes: the controls of a transition and its settings, the same for a move between screens and for a
 * part that shows and hides (several.h). */
#include "several.h"
#include "sj.h"

#include <argand/window_transition.h>

#include <stdlib.h>
#include <string.h>

void look_options(Panel *p)
{
    panel_option(p, "at once", "");
    for (size_t i = 0; i < argand_window_transition_count(); ++i) {
        ArgandWindowTransitionInfo info;
        if (argand_window_transition_info(i, &info) == ARGAND_RESULT_OK) panel_option(p, info.name, info.name);
    }
}

static bool among(const char *name, const char *names)
{
    const size_t n = strlen(name);
    for (const char *at = names; (at = strstr(at, name)); at += n) if ((at == names || at[-1] == ' ') && (at[n] == ' ' || !at[n])) return true;
    return false;
}

/* Which settings a transition reads (src/window_transition.c); the others would be there and do nothing. */
int look_panel(Panel *p, int id, int x, int line, int w, const char *look, const char *naming)
{
    char name[64], shape[24];
    sj_text_at(look, naming, name, sizeof name);
    if (!name[0]) return line;
    const int value = x + 14, room = w - 14 < 44 ? w - 14 : 44;
    panel_say(p, x, line, 13, PANEL_QUIET, "Takes");
    panel_number(p, id + LOOK_TAKES, 0, value, line++, room, sj_number_at(look, "durationUs", 400000) / 1e6, 0.05, 5, false, "s");
    if (among(name, "elastic-pop spring-pop")) {
        panel_say(p, x, line, 13, PANEL_QUIET, "Bounce");
        panel_number(p, id + LOOK_BOUNCE, 0, value, line++, room, sj_number_at(look, "overshoot", 0.18), 0, 3, false, "");
    }
    if (strstr(name, "genie")) {
        panel_say(p, x, line, 13, PANEL_QUIET, "Bend");
        panel_number(p, id + LOOK_BEND, 0, value, line++, room, sj_number_at(look, "bend", 9), -100, 100, false, "");
    }
    if (!strcmp(name, "lamp-genie")) {
        panel_say(p, x, line, 13, PANEL_QUIET, "Lamp across");
        panel_number(p, id + LOOK_ANCHOR_X, 0, value, line++, room, sj_number_at(look, "anchorX", 0.5), -10, 10, false, "");
        panel_say(p, x, line, 13, PANEL_QUIET, "Lamp down");
        panel_number(p, id + LOOK_ANCHOR_Y, 0, value, line++, room, sj_number_at(look, "anchorY", 1.15), -10, 10, false, "");
    }
    if (among(name, "shard-burst fragment-scatter")) {
        panel_say(p, x, line, 13, PANEL_QUIET, "Scatter");
        panel_number(p, id + LOOK_SCATTER, 0, value, line++, room, sj_number_at(look, "scatter", 32), 0, 500, false, "");
        panel_say(p, x, line, 13, PANEL_QUIET, "Seed");
        panel_number(p, id + LOOK_SEED, 0, value, line++, room, sj_number_at(look, "seed", 2030), 0, 9999, true, "");
    }
    if (among(name, "concertina venetian")) {
        const double folds = sj_number_at(look, "folds", 0);
        panel_say(p, x, line, 13, PANEL_QUIET, "Folds");
        panel_number(p, id + LOOK_FOLDS, 0, value, line++, room, folds > 0 ? folds : 6, 1, 64, true, "");
    }
    sj_text_at(look, "shape", shape, sizeof shape);
    panel_say(p, x, line, 13, PANEL_QUIET, "Its outline");
    panel_choice(p, id + LOOK_SHAPE, 0, value, line++, room, shape[0] ? shape : "rectangle");
    static const char *const shapes[] = {"rectangle", "rounded", "ellipse", "hexagon", "diamond", "capsule", "ticket", "squircle", "petal", "wave"};
    for (size_t i = 0; i < sizeof shapes / sizeof *shapes; ++i) panel_option(p, shapes[i], shapes[i]);
    sj_text_at(look, "geometry", shape, sizeof shape);
    panel_say(p, x, line, 13, PANEL_QUIET, "Drawn with");
    panel_choice(p, id + LOOK_DRAWN, 0, value, line++, room, strcmp(shape, "source") ? "its own cells" : "finer pieces");
    panel_option(p, "its own cells", "native");
    panel_option(p, "finer pieces", "source");
    return line;
}

/* The look a name begins with: how long it takes stays, the settings of another are not carried over. */
char *look_new(const char *name, const char *was, const char *naming)
{
    if (!name[0]) return sj_dup("null");
    char *look = sj_dup("{}");
    sj_change_text(&look, naming, name);
    sj_change_number(&look, "durationUs", sj_number_at(was, "durationUs", 400000));
    char *geometry = was ? sj_get(was, "geometry") : NULL;
    if (geometry) sj_change(&look, "geometry", geometry);
    free(geometry);
    return look;
}

bool look_take(const PanelDone *done, int id, char **look)
{
    static const struct { int id; const char *member; } numbers[] = {
        {LOOK_BOUNCE, "overshoot"}, {LOOK_BEND, "bend"}, {LOOK_SCATTER, "scatter"}, {LOOK_FOLDS, "folds"}, {LOOK_ANCHOR_X, "anchorX"},
        {LOOK_ANCHOR_Y, "anchorY"}, {LOOK_SEED, "seed"}};
    const int which = done->id - id;
    if (which == LOOK_TAKES) { sj_change_number(look, "durationUs", (double)(long long)(done->number * 1e6 + .5)); return true; }
    if (which == LOOK_SHAPE) { sj_change(look, "shape", NULL); if (strcmp(done->value, "rectangle")) sj_change_text(look, "shape", done->value); return true; }
    if (which == LOOK_DRAWN) { sj_change(look, "geometry", NULL); if (!strcmp(done->value, "source")) sj_change_text(look, "geometry", "source"); return true; }
    for (size_t i = 0; i < sizeof numbers / sizeof *numbers; ++i)
        if (which == numbers[i].id) { sj_change_number(look, numbers[i].member, done->number); return true; }
    return false;
}
