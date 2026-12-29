/* The timeline: every number that moves is a lane of keys over the loop. */
#include "studio.h"

#include <argand/animation.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HIT_TIME = 200, HIT_KEY, HIT_PLAY, HIT_LOOP, HIT_LANE, HIT_NATURAL, HIT_LENGTH };

static const char *const easings[] = {"linear", "ease-in", "ease-out", "ease-in-out", "smooth", "smoother", "sine",
                                      "step-start", "step-end", "cubic-in-out", "bounce-out", "spring"};

static bool number_lane(const char *json, Lane *lane);

/* A colour whose channels (and alpha) are tracks: one key per time of the
 * first keyed channel, each channel sampled there. */
static bool color_lane(const char *json, Lane *lane)
{
    if (!json || json[0] != '{' || !strstr(json, "\"track\"")) return false;
    char *space = sj_get(json, "space"), name[24] = "";
    const int index = space && sj_string(space, name, sizeof name) ? color_space_index(name) : -1;
    free(space);
    if (index < 0) return false;
    const int count = color_channel_count(index);
    Lane parts[5];
    bool keyed[5] = {false};
    double fixed[5] = {0, 0, 0, 0, 1};
    int first = -1;
    for (int k = 0; k < 5; ++k) {
        if (k >= count && k < 4) continue;
        char path[24];
        if (k < 4) snprintf(path, sizeof path, "channels.%d", k);
        else snprintf(path, sizeof path, "alpha");
        char *value = sj_get(json, path);
        if (value && number_lane(value, &parts[k])) { keyed[k] = true; if (first < 0) first = k; }
        else if (value) sj_number(value, &fixed[k]);
        free(value);
    }
    if (first < 0) return false;
    memset(lane, 0, sizeof *lane);
    lane->color = true;
    lane->space = index;
    lane->gamut = 0;
    char *gamut = sj_get(json, "gamut");
    if (gamut && strstr(gamut, "reduce-chroma")) lane->gamut = 1;
    free(gamut);
    lane->count = parts[first].count;
    for (int i = 0; i < lane->count; ++i) {
        lane->keys[i] = parts[first].keys[i];
        const double at = (double)lane->keys[i].at_us / 1e6;
        for (int k = 0; k < 5; ++k) lane->keys[i].c[k] = keyed[k] ? lane_sample(&parts[k], at) : fixed[k];
    }
    return true;
}

/* Read the keys out of a value: {"track": ...}, the expression that wraps one, or a colour of tracks. */
bool lane_read(const char *json, Lane *lane)
{
    if (number_lane(json, lane)) { lane->color = false; return true; }
    return color_lane(json, lane);
}

static bool number_lane(const char *json, Lane *lane)
{
    static const char *const routes[] = {"track.keys", "expression.track.keys", "expression.round.track.keys"};
    char *keys = NULL;
    for (size_t i = 0; i < 3 && !keys; ++i) keys = sj_get(json, routes[i]);
    if (!keys) return false;
    lane->count = 0;
    for (int i = 0; i < KEYS_MAX; ++i) {
        char path[32], name[24];
        double value, at = 0.0;
        snprintf(path, sizeof path, "%d.value", i);
        char *text = sj_get(keys, path);
        if (!text || !sj_number(text, &value)) { free(text); break; }
        free(text);
        snprintf(path, sizeof path, "%d.atUs", i);
        text = sj_get(keys, path);
        if (text) sj_number(text, &at);
        free(text);
        int easing = 0;
        snprintf(path, sizeof path, "%d.easing", i);
        text = sj_get(keys, path);
        if (text && sj_string(text, name, sizeof name))
            for (int k = 0; k < 11; ++k)
                if (!strcmp(name, easings[k])) easing = k;
        free(text);
        lane->keys[lane->count++] = (Key){.at_us = (uint64_t)at, .value = value, .easing = easing};
    }
    free(keys);
    return lane->count > 0;
}

char *lane_write(const Lane *lane, bool integer)
{
    SjBuffer out = {0};
    sj_puts(&out, integer ? "{\"round\":{\"track\":{\"keys\":[" : "{\"track\":{\"keys\":[");
    for (int i = 0; i < lane->count; ++i) {
        char value[48];
        sj_number_text(lane->keys[i].value, value, sizeof value);
        sj_printf(&out, "%s{\"atUs\":%llu,\"value\":%s", i ? "," : "", (unsigned long long)lane->keys[i].at_us, value);
        if (lane->keys[i].easing) sj_printf(&out, ",\"easing\":\"%s\"", easings[lane->keys[i].easing]);
        sj_puts(&out, "}");
    }
    sj_puts(&out, integer ? "]}}}" : "]}}");
    return sj_take(&out);
}

/* One channel of a colour lane as a number lane. */
static Lane channel_of(const Lane *lane, int k)
{
    Lane one = *lane;
    one.color = false;
    for (int i = 0; i < one.count; ++i) one.keys[i].value = lane->keys[i].c[k];
    return one;
}

ArgandColor lane_sample_color(const Lane *lane, double seconds)
{
    ArgandColor color = {.space = (ArgandColorSpace)lane->space, .channel = {0, 0, 0, 0}, .alpha = 1};
    for (int k = 0; k < color_channel_count(lane->space); ++k) { const Lane one = channel_of(lane, k); color.channel[k] = lane_sample(&one, seconds); }
    const Lane alpha = channel_of(lane, 4);
    color.alpha = lane_sample(&alpha, seconds);
    return color;
}

char *lane_write_color(const Lane *lane)
{
    SjBuffer out = {0};
    sj_printf(&out, "{\"space\":\"%s\",\"channels\":[", color_space_name(lane->space));
    bool fades = false;
    for (int i = 0; i < lane->count; ++i) fades = fades || lane->keys[i].c[4] != lane->keys[0].c[4];
    for (int k = 0; k < 5; ++k) {
        if (k >= color_channel_count(lane->space) && k < 4) continue;
        if (k == 4) {
            sj_puts(&out, "],\"alpha\":");
            if (!fades) { char a[40]; sj_number_text(lane->keys[0].c[4], a, sizeof a); sj_puts(&out, a); continue; }
        } else if (k) sj_puts(&out, ",");
        const Lane one = channel_of(lane, k);
        char *track = lane_write(&one, false);
        sj_printf(&out, "{\"expression\":%s}", track ? track : "0");
        free(track);
    }
    /* A keyed colour is clipped into gamut: one that left it between keys would otherwise be refused at that time. */
    sj_printf(&out, ",\"gamut\":\"%s\"}", lane->gamut == 1 ? "reduce-chroma" : "clip");
    return sj_take(&out);
}

double lane_sample(const Lane *lane, double seconds)
{
    if (!lane->count) return 0.0;
    ArgandKeyframe keys[KEYS_MAX];
    const uint64_t first = lane->keys[0].at_us;
    for (int i = 0; i < lane->count; ++i)
        keys[i] = (ArgandKeyframe){lane->keys[i].at_us - first, lane->keys[i].value, (ArgandEasing)lane->keys[i].easing};
    const ArgandKeyframeTrack track = {keys, (size_t)lane->count, first, ARGAND_ONCE};
    ArgandAnimationSample sample;
    if (argand_keyframes_sample(&track, (uint64_t)(seconds * 1e6 + 0.5), &sample) != ARGAND_OK) return lane->keys[0].value;
    return sample.value;
}

static const Row *find_row(const Studio *studio, const char *path, bool geometry)
{
    for (int i = 0; i < studio->lane_count; ++i)
        if (studio->lanes[i].geometry == geometry && !strcmp(studio->lanes[i].path, path)) return &studio->lanes[i].row;
    return NULL;
}

static void add_lane(Studio *studio, const char *value, const char *path, const char *label, const Field *field, bool geometry)
{
    if (studio->lane_count >= LANES_MAX) return;
    Lane *lane = &studio->lanes[studio->lane_count];
    if (!value || !lane_read(value, lane)) return;
    snprintf(lane->path, sizeof lane->path, "%s", path);
    lane->geometry = geometry;
    memset(&lane->row, 0, sizeof lane->row);
    lane->row.kind = ROW_VALUE;
    lane->row.geometry = geometry;
    lane->row.keyed = true;
    lane->row.field = field;
    lane->row.value_kind = field ? field->kind : FIELD_INTEGER;
    snprintf(lane->row.path, sizeof lane->row.path, "%s", path);
    snprintf(lane->row.label, sizeof lane->row.label, "%s", label);
    ++studio->lane_count;
}

static void add_wave(Studio *studio, const char *value, const char *path)
{
    if (studio->wave_count >= LANES_MAX) return;
    Wave *wave = &studio->waves[studio->wave_count++];
    snprintf(wave->path, sizeof wave->path, "%s", path);
    double us = 0.0;
    char *period = sj_get(value, "expression.wave.periodUs");
    if (!period) period = sj_get(value, "expression.round.wave.periodUs");
    if (period) sj_number(period, &us);
    free(period);
    wave->seconds = us / 1e6;
}

/* Keyed numbers and waves anywhere under fields: members, tuple positions, list rows. */
static void collect(Studio *studio, const char *target, const Field *fields, int count, const char *prefix, bool tuple, int depth)
{
    for (int i = 0; i < count && studio->lane_count < LANES_MAX; ++i) {
        const Field *field = &fields[i];
        char path[112];
        if (tuple) snprintf(path, sizeof path, "%s.%d", prefix, i);
        else snprintf(path, sizeof path, "%s%s%s", prefix, *prefix ? "." : "", field->name);
        char *value = sj_get(target, path);
        if (!value) continue;
        if (field->list) {
            for (int k = 0; k < 256 && depth < 6; ++k) {
                char item[112], at[16];
                snprintf(at, sizeof at, "%d", k);
                char *entry = sj_get(value, at);
                if (!entry) break;
                free(entry);
                snprintf(item, sizeof item, "%s.%d", path, k);
                if (field->kind == FIELD_OBJECT || field->kind == FIELD_TUPLE)
                    collect(studio, target, field->fields, field->field_count, item, field->kind == FIELD_TUPLE, depth + 1);
            }
        } else if ((field->kind == FIELD_NUMBER || field->kind == FIELD_INTEGER || field->kind == FIELD_COLOR) && strstr(value, "\"track\""))
        {
            char words[sizeof studio->lanes[0].row.label];
            path_words(path, words, sizeof words);
            add_lane(studio, value, path, words, field, false);
        }
        else if ((field->kind == FIELD_NUMBER || field->kind == FIELD_INTEGER) && strstr(value, "\"wave\""))
            add_wave(studio, value, path);
        else if ((field->kind == FIELD_OBJECT || field->kind == FIELD_TUPLE) && depth < 6)
            collect(studio, target, field->fields, field->field_count, path, field->kind == FIELD_TUPLE, depth + 1);
        free(value);
    }
}

void lanes_build(Studio *studio)
{
    studio->lane_count = studio->wave_count = 0;
    if (studio->selected < 0 || studio->selected >= studio->project.count) return;
    const Piece *piece = &studio->project.pieces[studio->selected];
    static const char *const names[4] = {"x", "y", "width", "height"};
    if (studio->part < 0)
        for (int i = 0; i < 4 && piece->motion; ++i) {
            char *track = sj_get(piece->motion, names[i]);
            add_lane(studio, track, names[i], names[i], NULL, true);
            free(track);
        }
    const Op *op;
    char **target = desk_target(studio, &op);
    if (op) collect(studio, *target, op->fields, op->field_count, "", false, 0);
}

void lanes_collect(Studio *studio) { lanes_build(studio); }

/* ---- editing keys ---------------------------------------------------- */

typedef struct LaneChange { const Row *row; Lane lane; bool constant; double value; ArgandColor color; } LaneChange;

static void apply_lane(Studio *studio, void *context)
{
    const LaneChange *change = context;
    Piece *piece = &studio->project.pieces[studio->selected];
    const bool integer = change->row->value_kind == FIELD_INTEGER;
    char number[48];
    sj_number_text(integer ? floor(change->value + 0.5) : change->value, number, sizeof number);
    if (change->row->geometry) {
        char *track = change->constant ? NULL : lane_write(&change->lane, false);
        char *motion = sj_set(piece->motion ? piece->motion : "{}", change->row->path, track);
        piece_set_motion(piece, motion ? motion : "{}");
        free(motion);
        free(track);
        if (change->constant || change->lane.count) {
            const double v = change->constant ? change->value : change->lane.keys[0].value;
            const int cells = (int)floor(v + 0.5);
            if (!strcmp(change->row->path, "x")) piece->x = cells;
            else if (!strcmp(change->row->path, "y")) piece->y = cells;
            else if (!strcmp(change->row->path, "width")) piece->w = cells < 1 ? 1 : cells;
            else piece->h = cells < 1 ? 1 : cells;
        }
        return;
    }
    char *value;
    if (change->row->value_kind == FIELD_COLOR) value = change->constant ? color_write(change->color, change->color.space, -1) : lane_write_color(&change->lane);
    else if (change->constant) value = sj_dup(number);
    else {
        char *track = lane_write(&change->lane, integer);
        SjBuffer out = {0};
        sj_printf(&out, "{\"expression\":%s}", track ? track : "0");
        free(track);
        value = sj_take(&out);
    }
    char **target = desk_target(studio, NULL);
    char *fields = value ? sj_set(*target, change->row->path, value) : NULL;
    if (fields) { free(*target); *target = fields; }
    free(value);
}

static bool current_lane(const Studio *studio, const Row *row, Lane *lane)
{
    const Piece *piece = &studio->project.pieces[studio->selected];
    char *value = row->geometry ? (piece->motion ? sj_get(piece->motion, row->path) : NULL) : sj_get(*desk_target((Studio *)studio, NULL), row->path);
    const bool ok = value && lane_read(value, lane);
    free(value);
    return ok;
}

static int key_near(const Lane *lane, uint64_t at)
{
    for (int i = 0; i < lane->count; ++i) {
        const uint64_t k = lane->keys[i].at_us;
        if ((k > at ? k - at : at - k) <= 20000) return i;
    }
    return -1;
}

static int insert_key(Lane *lane, uint64_t at, double value)
{
    const int near = key_near(lane, at);
    if (near >= 0) { lane->keys[near].value = value; return near; }
    if (lane->count >= KEYS_MAX) return -1;
    int index = 0;
    while (index < lane->count && lane->keys[index].at_us < at) ++index;
    memmove(&lane->keys[index + 1], &lane->keys[index], (size_t)(lane->count - index) * sizeof(Key));
    lane->keys[index] = (Key){.at_us = at, .value = value, .easing = index > 0 ? lane->keys[index - 1].easing : 2};
    ++lane->count;
    return index;
}

/* Whether a lane has no room for a key at a time it has none at; then the line at the bottom says so. A track takes
 * KEYS_MAX keys, and the screen's loop may add one at each end. */
static bool lane_full(Studio *studio, const Row *row, const Lane *lane, uint64_t at)
{
    if (lane->count < KEYS_MAX - 2 || key_near(lane, at) >= 0) return false;
    studio_status(studio, true, "%s has %d keys, the most it can have. K with the playhead on a key removes that key.", row->label, lane->count);
    return true;
}

/* A colour key: the colour in the lane's space. */
static void insert_color(Lane *lane, uint64_t at, ArgandColor color)
{
    ArgandColor in = color;
    if ((int)color.space != lane->space) argand_color_convert(color, (ArgandColorSpace)lane->space, ARGAND_GAMUT_CLIP, &in);
    const int index = insert_key(lane, at, 0.0);
    if (index < 0) return;
    for (int k = 0; k < 4; ++k) lane->keys[index].c[k] = in.channel[k];
    lane->keys[index].c[4] = in.alpha;
}

void key_set_color(Studio *studio, const Row *row, const char *value)
{
    LaneChange change = {.row = row};
    ArgandColor color;
    if (!color_read(value, &color, NULL, NULL)) { studio_status(studio, true, "%s: not a colour.", row->label); return; }
    if (!current_lane(studio, row, &change.lane) || !change.lane.color) { change.constant = true; change.color = color; }
    else if (lane_full(studio, row, &change.lane, (uint64_t)(studio->playhead * 1e6 + 0.5))) return;
    else insert_color(&change.lane, (uint64_t)(studio->playhead * 1e6 + 0.5), color);
    stage_try(studio, apply_lane, &change, row->label);
}

void key_set(Studio *studio, const Row *row, double value)
{
    LaneChange change = {.row = row, .value = value};
    if (!current_lane(studio, row, &change.lane)) { change.constant = true; }
    else if (lane_full(studio, row, &change.lane, (uint64_t)(studio->playhead * 1e6 + 0.5))) return;
    else insert_key(&change.lane, (uint64_t)(studio->playhead * 1e6 + 0.5), value);
    stage_try(studio, apply_lane, &change, row->label);
}

/* Say what became of a key: added or removed, at a time, of the lane as it now is. */
static void key_says(Studio *studio, const char *label, const Lane *lane, double seconds, bool added)
{
    char at[24];
    sj_number_text(floor(seconds * 100.0 + 0.5) / 100.0, at, sizeof at);
    if (added && lane->count == 1) studio_status(studio, false, "%s is keyed at %s s. Move the playhead, change %s, and it moves there.", label, at, label);
    else if (added) studio_status(studio, false, "%s has a key at %s s, %d in all.", label, at, lane->count);
    else if (lane->count) studio_status(studio, false, "The key of %s at %s s is removed, %d left.", label, at, lane->count);
    else studio_status(studio, false, "The only key of %s is removed: it holds still.", label);
}

void key_toggle(Studio *studio, const Row *row)
{
    if (studio->selected < 0 || row->kind != ROW_VALUE || row->special || row->resource) return;
    bool added = true;
    const uint64_t at = (uint64_t)(studio->playhead * 1e6 + 0.5);
    LaneChange change = {.row = row};
    if (row->value_kind == FIELD_COLOR) {
        if (row->moving) { studio_status(studio, true, "%s moves with an expression of its own.", row->label); return; }
        char *shown = form_value(studio, row);
        ArgandColor color = {.space = ARGAND_COLOR_SRGB, .channel = {1, 1, 1, 0}, .alpha = 1};
        bool hex = true;
        if (!shown && row->field && row->field->fallback[0]) shown = sj_dup(row->field->fallback);
        if (shown) color_read(shown, &color, NULL, &hex);
        free(shown);
        if (!current_lane(studio, row, &change.lane) || !change.lane.color) {
            /* The first key: the colour as it stands, keyed in its own space (OKLCH for a hex colour, where hues travel evenly). */
            memset(&change.lane, 0, sizeof change.lane);
            change.lane.color = true;
            change.lane.space = hex ? ARGAND_COLOR_OKLCH : (int)color.space;
            insert_color(&change.lane, at, color);
        } else {
            if (lane_full(studio, row, &change.lane, at)) return;
            const int near = key_near(&change.lane, at);
            if (near < 0) insert_color(&change.lane, at, lane_sample_color(&change.lane, studio->playhead));
            else {
                change.color = lane_sample_color(&change.lane, studio->playhead);
                memmove(&change.lane.keys[near], &change.lane.keys[near + 1], (size_t)(change.lane.count - near - 1) * sizeof(Key));
                if (--change.lane.count == 0) change.constant = true;
                added = false;
            }
        }
        if (stage_try(studio, apply_lane, &change, row->label)) key_says(studio, row->label, &change.lane, studio->playhead, added);
        return;
    }
    if (row->value_kind != FIELD_NUMBER && row->value_kind != FIELD_INTEGER) return;
    if (row->moving && !row->keyed) { studio_status(studio, true, "%s is a wave or an expression. W holds it still; then K keys it.", row->label); return; }
    char *shown = form_value(studio, row);
    double value = 0.0;
    if (shown) sj_number(shown, &value);
    free(shown);
    change.value = value;
    if (!current_lane(studio, row, &change.lane)) {
        /* The first key: the value as it stands, at the playhead. */
        change.lane.count = 0;
        insert_key(&change.lane, at, value);
    } else {
        if (lane_full(studio, row, &change.lane, at)) return;
        const int near = key_near(&change.lane, at);
        if (near < 0) insert_key(&change.lane, at, value);
        else {
            memmove(&change.lane.keys[near], &change.lane.keys[near + 1], (size_t)(change.lane.count - near - 1) * sizeof(Key));
            if (--change.lane.count == 0) change.constant = true;
            added = false;
        }
    }
    if (stage_try(studio, apply_lane, &change, row->label)) key_says(studio, row->label, &change.lane, studio->playhead, added);
}

/* The place of the piece, x and y together: one edit, one undo. */
static void apply_place_keys(Studio *studio, void *context)
{
    LaneChange *changes = context;
    apply_lane(studio, &changes[0]);
    apply_lane(studio, &changes[1]);
}

static void key_place(Studio *studio)
{
    static const Row rows[2] = {{.kind = ROW_VALUE, .path = "x", .label = "x", .value_kind = FIELD_INTEGER, .geometry = true},
                                {.kind = ROW_VALUE, .path = "y", .label = "y", .value_kind = FIELD_INTEGER, .geometry = true}};
    const Piece *piece = &studio->project.pieces[studio->selected];
    const uint64_t at = (uint64_t)(studio->playhead * 1e6 + 0.5);
    LaneChange changes[2];
    memset(changes, 0, sizeof changes);
    int box[4], here = 0;
    piece_box(studio, piece, box);
    for (int i = 0; i < 2; ++i) {
        changes[i].row = &rows[i];
        changes[i].value = box[i];
        if (!current_lane(studio, &rows[i], &changes[i].lane)) changes[i].lane.count = 0;
        if (lane_full(studio, &rows[i], &changes[i].lane, at)) return;
        here += key_near(&changes[i].lane, at) >= 0;
    }
    char said[80];
    snprintf(said, sizeof said, "The place of %s", piece->id);
    for (int i = 0; i < 2; ++i) {
        Lane *lane = &changes[i].lane;
        const int near = key_near(lane, at);
        if (here < 2) insert_key(lane, at, box[i]);
        else {
            memmove(&lane->keys[near], &lane->keys[near + 1], (size_t)(lane->count - near - 1) * sizeof(Key));
            changes[i].constant = --lane->count == 0;
        }
    }
    if (!stage_try(studio, apply_place_keys, changes, said)) return;
    char when[24];
    sj_number_text(floor(studio->playhead * 100.0 + 0.5) / 100.0, when, sizeof when);
    const int count = changes[0].lane.count;
    if (here < 2 && count == 1) studio_status(studio, false, "%s is keyed at %s s. Move the playhead, drag the piece, and it moves there.", said, when);
    else if (here < 2) studio_status(studio, false, "%s has a key at %s s, %d in all.", said, when, count);
    else if (count) studio_status(studio, false, "The key at %s s is removed, %d left.", when, count);
    else studio_status(studio, false, "%s has no key left: the piece stays where it is.", said);
}

void key_here(Studio *studio)
{
    if (studio->selected < 0 || studio->selected >= studio->project.count) {
        studio_status(studio, false, "Choose a piece first: K keys where it is, or the number in focus, at the playhead.");
        return;
    }
    if (studio->desk.focus < 0 || studio->desk.focus >= studio->desk.count) { key_place(studio); return; }
    const Row *row = &studio->desk.rows[studio->desk.focus];
    if (row->kind != ROW_VALUE || row->special || row->resource || row->screen || row->data ||
        (row->value_kind != FIELD_NUMBER && row->value_kind != FIELD_INTEGER && row->value_kind != FIELD_COLOR)) {
        studio_status(studio, false, "%s has no keys: K keys a row with \xe2\x97\x87, a number or a colour. With no row in focus it keys where the piece is.",
                      row->label[0] ? row->label : "This row");
        return;
    }
    key_toggle(studio, row);
}

void key_remove(Studio *studio, int lane_index, int key_index)
{
    if (lane_index < 0 || lane_index >= studio->lane_count) return;
    const Lane *source = &studio->lanes[lane_index];
    const Row *row = find_row(studio, source->path, source->geometry);
    if (!row || key_index < 0 || key_index >= source->count) return;
    LaneChange change = {.row = row, .lane = *source, .value = source->keys[key_index].value};
    if (source->color) {
        change.color = (ArgandColor){.space = (ArgandColorSpace)source->space, .alpha = source->keys[key_index].c[4]};
        for (int k = 0; k < 4; ++k) change.color.channel[k] = source->keys[key_index].c[k];
    }
    memmove(&change.lane.keys[key_index], &change.lane.keys[key_index + 1], (size_t)(source->count - key_index - 1) * sizeof(Key));
    change.constant = --change.lane.count == 0;
    const double seconds = (double)source->keys[key_index].at_us / 1e6;
    char label[sizeof row->label];
    snprintf(label, sizeof label, "%s", row->label);
    if (!stage_try(studio, apply_lane, &change, label)) return;
    studio->key_lane = studio->key_index = -1;
    key_says(studio, label, &change.lane, seconds, false);
}

/* Move a key in time (dragging on the timeline). */
void key_move(Studio *studio, int lane_index, int key_index, double seconds)
{
    if (lane_index < 0 || lane_index >= studio->lane_count) return;
    const Lane *source = &studio->lanes[lane_index];
    const Row *row = find_row(studio, source->path, source->geometry);
    if (!row || key_index < 0 || key_index >= source->count) return;
    LaneChange change = {.row = row, .lane = *source};
    uint64_t at = (uint64_t)(argand_kit_clamp(seconds, 0.0, studio->project.seconds) * 1e6 + 0.5);
    at = at / 50000 * 50000;
    const uint64_t low = key_index > 0 ? change.lane.keys[key_index - 1].at_us + 50000 : 0;
    if (at < low) at = low;
    if (key_index + 1 < change.lane.count && at + 50000 > change.lane.keys[key_index + 1].at_us)
        at = change.lane.keys[key_index + 1].at_us - 50000;
    if (at == change.lane.keys[key_index].at_us) return;
    change.lane.keys[key_index].at_us = at;
    change.value = change.lane.keys[0].value;
    stage_try(studio, apply_lane, &change, row->label);
}

void key_ease(Studio *studio, int lane_index, int key_index)
{
    if (lane_index < 0 || lane_index >= studio->lane_count) return;
    const Lane *source = &studio->lanes[lane_index];
    const Row *row = find_row(studio, source->path, source->geometry);
    if (!row || key_index < 0 || key_index >= source->count) return;
    LaneChange change = {.row = row, .lane = *source};
    change.lane.keys[key_index].easing = (change.lane.keys[key_index].easing + 1) % 11;
    change.value = change.lane.keys[0].value;
    if (stage_try(studio, apply_lane, &change, row->label))
        studio_status(studio, false, "From this key on %s moves %s. Click again for another way, drag the key to retime it, Delete removes it.", change.row->label,
                      easings[change.lane.keys[key_index].easing]);
}

/* ---- painting -------------------------------------------------------- */

/* The track of the timeline's length: 0.5 to 3600 s, too far apart for a cell to mean anything, so it goes on from
 * the length there is. An odd width has a middle. */
enum { LENGTH_TRACK_LEAST = 9, LENGTH_TRACK_MOST = 25, HINT_ROOM = 66 };
static Slide length_slide(double seconds) { return slide_of(false, true, 0.5, 3600.0, seconds); }
/* The transport and the ruler, then a row for each lane and each wave of the selected piece, as many as leave the
 * stage its room; the rest scroll. */
int timeline_height(const Studio *studio, int h)
{
    const int rows = studio->lane_count + studio->wave_count, most = h >= 40 ? 12 : h >= 30 ? 5 : 4;
    const int shown = rows < 2 ? 2 : rows > most ? most : rows;
    return 2 + shown + (h >= 40);
}

double timeline_time_at(const Studio *studio, int x)
{
    if (studio->lane_w < 1) return 0.0;
    const double loop = studio->project.seconds, cell = loop / studio->lane_w;
    const double t = argand_kit_clamp((double)(x - studio->lane_x) / studio->lane_w, 0.0, 1.0) * loop;
    /* A cell is most of a second wide on a long timeline: of the times in it, the one a person would say. */
    static const double steps[] = {60.0, 30.0, 10.0, 5.0, 1.0, 0.5, 0.1, 0.05};
    for (size_t i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
        const double round = floor(t / steps[i] + 0.5) * steps[i];
        if (fabs(round - t) <= cell / 2.0 && round <= loop) return round;
    }
    return t;
}

/* What to do next on the timeline, in the words of what is selected. */
static const char *next_step(const Studio *studio, char *out, size_t capacity)
{
    if (studio->length_focus) return "type it, or arrows: 1 s, shift 10 s, alt 0.1 s";
    if (studio->selected < 0 || studio->selected >= studio->project.count) return "choose a piece: K keys where it is at the playhead";
    const Row *row = studio->desk.focus >= 0 && studio->desk.focus < studio->desk.count ? &studio->desk.rows[studio->desk.focus] : NULL;
    if (row && row->kind == ROW_VALUE && !row->special && !row->data && (row->keyed || !row->moving) &&
        (row->value_kind == FIELD_NUMBER || row->value_kind == FIELD_INTEGER || row->value_kind == FIELD_COLOR)) {
        bool on_key = false;
        for (int i = 0; i < studio->lane_count; ++i)
            on_key |= !strcmp(studio->lanes[i].path, row->path) && key_near(&studio->lanes[i], (uint64_t)(studio->playhead * 1e6 + 0.5)) >= 0;
        snprintf(out, capacity, on_key ? "K removes the key of %s at %.2f s" : "K keys %s at %.2f s", row->label, studio->playhead);
        return out;
    }
    if (studio->lane_count) return "drag a key to retime it \xc2\xb7 click one to change its easing \xc2\xb7 delete removes it";
    snprintf(out, capacity, "K keys where %s is \xc2\xb7 click \xe2\x97\x87 to key a number", studio->project.pieces[studio->selected].id);
    return out;
}

/* Bring the lane of the desk's row in focus into view when the focus or the lanes have changed; keep the scroll within the rows. */
static void settle_lanes(Studio *studio, int rows)
{
    const int total = studio->lane_count + studio->wave_count, focus = studio->desk.focus, seen = focus + 1 + total * 10000;
    if (seen != studio->lane_seen && focus >= 0 && focus < studio->desk.count)
        for (int i = 0; i < total; ++i)
            if (!strcmp(i < studio->lane_count ? studio->lanes[i].path : studio->waves[i - studio->lane_count].path, studio->desk.rows[focus].path)) {
                if (i < studio->lane_scroll) studio->lane_scroll = i;
                if (i >= studio->lane_scroll + rows) studio->lane_scroll = i - rows + 1;
            }
    studio->lane_seen = seen;
    if (studio->lane_scroll > total - rows) studio->lane_scroll = total - rows;
    if (studio->lane_scroll < 0) studio->lane_scroll = 0;
}

static int column_at(const Studio *studio, double seconds) { return studio->lane_x + (int)(seconds / studio->project.seconds * studio->lane_w + 0.5); }

/* A lane's keys: a wide target each, the cell itself over its neighbours'; several in one cell read as their number. */
static void paint_keys(Studio *studio, const ArgandKitInk *ink, int l, int y)
{
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba none = {0, 0, 0, 0};
    const Lane *lane = &studio->lanes[l];
    const int end = studio->lane_x + studio->lane_w;
    int beyond = 0;
    for (int k = 0; k < lane->count; ++k) {
        const int x = column_at(studio, lane->keys[k].at_us / 1e6);
        if (x <= end) argand_kit_hits_add(&studio->hits, ink, x - 1, y, 3, 1, HIT_KEY, l * 100 + k);
    }
    for (int k = 0; k < lane->count; ++k) {
        const int x = column_at(studio, lane->keys[k].at_us / 1e6);
        if (x > end) { ++beyond; continue; }
        int together = 1;
        bool chosen = studio->key_lane == l && studio->key_index == k;
        while (k + together < lane->count && column_at(studio, lane->keys[k + together].at_us / 1e6) == x) {
            chosen |= studio->key_lane == l && studio->key_index == k + together;
            ++together;
        }
        ArgandRgba tint = chosen ? s->bright : s->d;
        if (lane->color && !chosen) {
            /* A colour key is drawn in its colour. */
            const ArgandColor c = {.space = (ArgandColorSpace)lane->space, .channel = {lane->keys[k].c[0], lane->keys[k].c[1], lane->keys[k].c[2], lane->keys[k].c[3]}, .alpha = 1};
            ArgandRgba rgba;
            if (argand_color_to_rgba(c, ARGAND_GAMUT_CLIP, &rgba) == ARGAND_RESULT_OK) tint = rgba;
        }
        if (together == 1) argand_kit_glyph(ink, x, y, "\xe2\x97\x86", tint, none);
        else if (together < 10) argand_kit_textf(ink, x, y, tint, "%d", together);
        else argand_kit_glyph(ink, x, y, "+", tint, none);
        argand_kit_hits_add(&studio->hits, ink, x, y, 1, 1, HIT_KEY, l * 100 + k);
        k += together - 1;
    }
    /* Keys past a shortened end are kept: they play again when the timeline grows. */
    if (beyond) argand_kit_textf(ink, end + 1, y, s->warn, "+%d\xe2\x80\xba", beyond);
}

void timeline_paint(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h)
{
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba none = {0, 0, 0, 0};
    argand_kit_glass(ink, x, y, w, h, s->deep, 0.80);
    const double loop = studio->project.seconds;
    /* Transport. */
    const char *play = studio->playing ? " \xe2\x96\xa0 pause " : " \xe2\x96\xb6 play  ";
    argand_kit_fill(ink, x + 2, y, argand_kit_measure(play, 0), 1, studio->playing ? argand_kit_alpha(s->c, 0.9) : s->raised);
    argand_kit_text(ink, x + 2, y, play, studio->playing ? s->ink : s->text);
    argand_kit_hits_add(&studio->hits, ink, x + 2, y, argand_kit_measure(play, 0), 1, HIT_PLAY, 0);
    int tx = x + 4 + argand_kit_measure(play, 0);
    tx += argand_kit_textf(ink, tx, y, s->bright, "%.2f", studio->playhead) + 1;
    const bool tight = w < 60;
    tx += argand_kit_text(ink, tx, y, tight ? "/" : "s  of", s->dim) + 1;
    /* The length: click to type it, arrows step it while focused. */
    char loop_text[32], number[24];
    sj_number_text(floor(loop * 100.0 + 0.5) / 100.0, number, sizeof number);
    if (studio->length_typing) snprintf(loop_text, sizeof loop_text, " %s\xe2\x96\x8f s ", studio->length_text);
    else snprintf(loop_text, sizeof loop_text, " %s s %s", number, studio->length_focus ? "\xe2\x87\x85 " : "");
    const int lw = argand_kit_measure(loop_text, 0);
    argand_kit_fill(ink, tx, y, lw, 1, studio->length_focus ? (studio->length_typing ? s->ink : argand_kit_alpha(s->c, 0.85)) : s->raised);
    argand_kit_text(ink, tx, y, loop_text, studio->length_focus && !studio->length_typing ? s->ink : s->text);
    argand_kit_hits_add(&studio->hits, ink, tx, y, lw, 1, HIT_LOOP, 0);
    /* What follows keeps its place while the length gains a figure or the focus. */
    const int held = tight ? 8 : 11;
    tx += (lw > held ? lw : held) + 1;
    /* The length's track, then the natural loop, offered when it differs, then what to do next. The track leaves
     * room for the other two where it can. Where there is not room for the track and the offer, the offer stands
     * while the length has no focus and the track while it has. A track being dragged stays where it is. */
    char offer[40] = "";
    if (studio->natural > 0.0) {
        sj_number_text(studio->natural, number, sizeof number);
        snprintf(offer, sizeof offer, " loop %s s ", number);
    }
    bool offered = offer[0] && fabs(studio->natural - loop) > 0.0005;
    const int end = x + w - 1 - tx;
    int room = end - (offer[0] ? argand_kit_measure(offer, 0) + 1 : 0);
    if (room < LENGTH_TRACK_LEAST && (studio->length_focus || !offered)) { room = end; offered = false; }
    else if (room - HINT_ROOM >= LENGTH_TRACK_LEAST) room -= HINT_ROOM;
    studio->length_w = room < LENGTH_TRACK_LEAST ? 0 : room < LENGTH_TRACK_MOST ? room - !(room & 1) : LENGTH_TRACK_MOST;
    if (studio->drag == DRAG_LENGTH) { studio->length_w = studio->slide_w; tx = studio->slide_x; }
    studio->length_x = tx;
    if (studio->length_w) {
        const Slide slide = length_slide(loop);
        const int knob = studio->drag == DRAG_LENGTH ? studio->slide_cell : slide_knob(&slide, loop, studio->length_w);
        slide_paint(ink, tx, y, studio->length_w, &slide, knob, studio->project.seconds_chosen, studio->length_focus);
        argand_kit_hits_area(&studio->hits, ink, tx, y, studio->length_w, 1, HIT_LENGTH, 0);      /* where on it matters: the length beside it is the same by key */
        tx += studio->length_w + 1;
    }
    if (offered) {
        argand_kit_fill(ink, tx, y, argand_kit_measure(offer, 0), 1, argand_kit_alpha(s->raised, 0.95));
        argand_kit_text(ink, tx, y, offer, s->c);
        argand_kit_hits_add(&studio->hits, ink, tx, y, argand_kit_measure(offer, 0), 1, HIT_NATURAL, 0);
        tx += argand_kit_measure(offer, 0) + 1;
    }
    char said[120];
    const char *hint = next_step(studio, said, sizeof said);
    const int hint_x = x + w - 2 - argand_kit_measure(hint, 0);
    if (hint_x > tx + 2) {
        argand_kit_text(ink, hint_x, y, hint, s->dim);
        argand_kit_key_hints(&studio->hits, ink, hint_x, y, hint);
    }

    /* The ruler and the lanes share one time axis. */
    const int label_w = w >= 70 ? 16 : 9, lane_x = x + 2 + label_w, lane_w = w - label_w - 5;
    studio->lane_x = lane_x;
    studio->lane_w = lane_w;
    if (lane_w < 8) return;
    const int px = column_at(studio, argand_kit_clamp(studio->playhead, 0.0, loop));
    for (int i = 0; i <= lane_w; ++i) argand_kit_glyph(ink, lane_x + i, y + 1, "\xe2\x94\x80", s->line, none);
    const double per_mark = loop > 600.0 ? 60.0 : loop > 120.0 ? 10.0 : loop > 40.0 ? 5.0 : loop > 12.0 ? 2.0 : loop > 6.0 ? 1.0 : 0.5;
    int words_end = lane_x;             /* a mark never stands in the words before it */
    for (double t = 0.0; t <= loop + 1e-9; t += per_mark) {
        const int at = lane_x + (int)(t / loop * lane_w + 0.5);
        const bool whole = t == floor(t);
        if (at >= words_end) argand_kit_glyph(ink, at, y + 1, whole ? "\xe2\x94\xac" : "\xe2\x95\xb7", whole ? s->dim : s->line, none);
        const double label_every = per_mark * (lane_w / loop * per_mark >= 6.0 ? 1.0 : lane_w / loop * per_mark >= 1.5 ? 5.0 : 10.0);
        if (whole && fmod(t, label_every) < 1e-9 && at + 4 < lane_x + lane_w) {
            /* Beside the playhead where they would meet. */
            char mark[16];
            snprintf(mark, sizeof mark, "%.0fs", t);
            const int from = px > at && px <= at + argand_kit_measure(mark, 0) ? px + 1 : at + 1;
            words_end = from + argand_kit_text(ink, from, y + 1, mark, s->faint);
        }
    }
    argand_kit_glyph(ink, px, y + 1, "\xe2\x96\xbc", s->c, none);
    argand_kit_hits_area(&studio->hits, ink, lane_x, y + 1, lane_w + 1, h - 1, HIT_TIME, 0);
    const int total = studio->lane_count + studio->wave_count, rows = h - 2 < total ? h - 2 : total;
    settle_lanes(studio, rows);
    if (rows < total) {
        /* More than fit: which these are, and the next ones a click or the wheel away. */
        char more[32];
        snprintf(more, sizeof more, "%d-%d of %d", studio->lane_scroll + 1, studio->lane_scroll + rows, total);
        argand_kit_text(ink, x + 2, y + 1, more, s->c);
        argand_kit_hits_add(&studio->hits, ink, x + 1, y + 1, label_w, 1, HIT_LANE, -1);
    }
    for (int l = 0; l < total; ++l) {
        const int ly = y + 2 + l - studio->lane_scroll;
        if (!argand_kit_hits_row(&studio->hits, ROWS_LANES, &studio->lane_scroll, ly, y + 2, rows)) continue;
        const bool waving = l >= studio->lane_count;
        const char *path = waving ? studio->waves[l - studio->lane_count].path : studio->lanes[l].path;
        const bool focus = studio->desk.focus >= 0 && studio->desk.focus < studio->desk.count && !strcmp(studio->desk.rows[studio->desk.focus].path, path);
        const ArgandKitType label = {.fg = focus ? s->bright : s->text, .max = label_w - 1};
        char words[64];
        path_words(path, words, sizeof words);
        argand_kit_type(ink, x + 2, ly, words, &label);
        argand_kit_hits_add(&studio->hits, ink, x + 1, ly, label_w, 1, HIT_LANE, l);
        for (int i = 0; i <= lane_w; ++i) argand_kit_glyph(ink, lane_x + i, ly, waving ? "\xe2\x88\xbf" : "\xc2\xb7", waving ? argand_kit_mix(s->line, s->d, 0.6) : s->line, none);
        if (waving) {
            /* It goes on all the time; how long one swing takes is under its row of the desk. */
            char number[24], swing[48];
            sj_number_text(floor(studio->waves[l - studio->lane_count].seconds * 100.0 + 0.5) / 100.0, number, sizeof number);
            snprintf(swing, sizeof swing, " a wave, every %s s ", number);
            argand_kit_glyph(ink, px, ly, "\xe2\x94\x82", s->c, none);
            const int n = argand_kit_measure(swing, 0), at = px > lane_x && px <= lane_x + n ? px + 1 : lane_x + 1;
            if (studio->waves[l - studio->lane_count].seconds > 0.0 && n + 2 < lane_w / 2) { argand_kit_clear(ink, at, ly, n, 1, s->deep); argand_kit_text(ink, at, ly, swing, s->text); }
            continue;
        }
        /* The span the keys cover reads as a bar. */
        const Lane *lane = &studio->lanes[l];
        if (lane->count > 1) {
            const int a = column_at(studio, lane->keys[0].at_us / 1e6), b = column_at(studio, lane->keys[lane->count - 1].at_us / 1e6);
            for (int i = a; i <= b && i <= lane_x + lane_w; ++i) argand_kit_glyph(ink, i, ly, "\xe2\x94\x80", argand_kit_mix(s->line, s->d, 0.6), none);
        }
        argand_kit_glyph(ink, px, ly, "\xe2\x94\x82", s->c, none);
        paint_keys(studio, ink, l, ly);
    }
    if (!total) {
        char quiet[96];
        if (studio->selected < 0 || studio->selected >= studio->project.count) snprintf(quiet, sizeof quiet, "Choose a piece to see its keys here.");
        else snprintf(quiet, sizeof quiet, "Nothing of %s is keyed yet.", studio->project.pieces[studio->selected].id);
        /* Under the ruler, or from the edge where that is too narrow for it. */
        const bool fits = argand_kit_measure(quiet, 0) <= lane_w;
        const ArgandKitType words = {.fg = s->dim, .max = fits ? lane_w : w - 4};
        argand_kit_type(ink, fits ? lane_x : x + 2, y + (h > 3 ? 3 : 2), quiet, &words);
    }
}

int timeline_hit_time(void) { return HIT_TIME; }
int timeline_hit_key(void) { return HIT_KEY; }
int timeline_hit_play(void) { return HIT_PLAY; }
int timeline_hit_loop(void) { return HIT_LOOP; }
int timeline_hit_natural(void) { return HIT_NATURAL; }
int timeline_hit_length(void) { return HIT_LENGTH; }

void timeline_length_press(Studio *studio, int x)
{
    studio->length_focus = true;
    studio->length_typing = false;
    studio->slide_from = studio->project.seconds;
    studio->slide = length_slide(studio->slide_from);
    studio->slide_x = studio->length_x;
    studio->slide_w = studio->length_w;
    studio->slide_cell = slide_knob(&studio->slide, studio->slide_from, studio->slide_w);
    edits_hold(studio);
    studio_drag_start(studio, DRAG_LENGTH);
    timeline_length_slide(studio, x);
}

void timeline_length_slide(Studio *studio, int x)
{
    int cell = x - studio->slide_x;
    cell = cell < 0 ? 0 : cell >= studio->slide_w ? studio->slide_w - 1 : cell;
    if (cell == studio->slide_cell) return;
    studio->slide_cell = cell;
    timeline_length(studio, slide_value(&studio->slide, studio->slide_from, cell, studio->slide_w));
}

int timeline_hit_lane(void) { return HIT_LANE; }

void timeline_lane_press(Studio *studio, int lane)
{
    const int total = studio->lane_count + studio->wave_count, rows = studio->timeline_h - 2;
    if (lane < 0) { studio->lane_scroll = studio->lane_scroll + rows >= total ? 0 : studio->lane_scroll + rows; return; }
    if (lane >= total) return;
    const char *path = lane < studio->lane_count ? studio->lanes[lane].path : studio->waves[lane - studio->lane_count].path;
    for (int i = 0; i < studio->desk.count; ++i)
        if (studio->desk.rows[i].kind == ROW_VALUE && !strcmp(studio->desk.rows[i].path, path)) {
            studio_select(studio, studio->selected);
            studio_desk_focus(studio, i);
            return;
        }
    char words[64];
    path_words(path, words, sizeof words);
    studio_status(studio, false, "%s is under All options: O opens them.", words);
}

/* How many keys of the selection lie past the end. */
static int keys_beyond(const Studio *studio, double seconds)
{
    int n = 0;
    for (int l = 0; l < studio->lane_count; ++l)
        for (int k = 0; k < studio->lanes[l].count; ++k) n += studio->lanes[l].keys[k].at_us > (uint64_t)(seconds * 1e6 + 0.5);
    return n;
}

void timeline_length(Studio *studio, double seconds)
{
    seconds = argand_kit_clamp(floor(seconds * 1000.0 + 0.5) / 1000.0, 0.5, 3600.0);
    studio->project.seconds = seconds;
    studio->project.seconds_chosen = true;
    if (studio->playhead > seconds) studio->playhead = studio->play_from = 0.0;
    studio->rebuild = true;
    edit_record(studio);
    char number[24];
    sj_number_text(seconds, number, sizeof number);
    const int beyond = keys_beyond(studio, seconds);
    if (beyond) studio_status(studio, false, "The timeline is %s s. %d key%s past the end %s kept.", number, beyond, beyond == 1 ? "" : "s", beyond == 1 ? "is" : "are");
    else studio_status(studio, false, "The timeline is %s s.", number);
}

void timeline_settle(Studio *studio)
{
    studio->natural = project_natural_loop(&studio->project);
    if (studio->project.seconds_chosen) return;
    const double length = studio->natural > 0.0 && studio->natural < 60.0 ? studio->natural : 60.0;
    if (fabs(length - studio->project.seconds) > 1e-9) {
        studio->project.seconds = length;
        if (studio->playhead > length) studio->playhead = studio->play_from = 0.0;
        studio->rebuild = true;
    }
}

void timeline_keep(Studio *studio)
{
    if (!studio->length_typing) return;
    double seconds;
    studio->length_typing = false;
    if (sj_number(studio->length_text, &seconds) && seconds > 0.0) timeline_length(studio, seconds);
    else studio_status(studio, true, "The length is a number of seconds.");
}

/* Keys for the focused length. True when it used the key. */
bool timeline_key(Studio *studio, const ArgandEvent *event)
{
    if (!studio->length_focus) return false;
    const uint32_t code = event->data.key.key;
    const double step = (event->data.key.modifiers & ARGAND_MOD_SHIFT) ? 10.0 : (event->data.key.modifiers & ARGAND_MOD_ALT) ? 0.1 : 1.0;
    if (studio->length_typing) {
        const size_t n = strlen(studio->length_text);
        if (code == ARGAND_KEY_ENTER) timeline_keep(studio);
        else if (code == ARGAND_KEY_BACKSPACE) { if (n) studio->length_text[n - 1] = 0; }
        else if (((code >= '0' && code <= '9') || code == '.') && n + 1 < sizeof studio->length_text) {
            studio->length_text[n] = (char)code;
            studio->length_text[n + 1] = 0;
        }
        return true;
    }
    if (code == ARGAND_KEY_UP || code == ARGAND_KEY_RIGHT) { timeline_length(studio, studio->project.seconds + step); return true; }
    if (code == ARGAND_KEY_DOWN || code == ARGAND_KEY_LEFT) { timeline_length(studio, studio->project.seconds - step); return true; }
    if (code == ARGAND_KEY_ENTER) { studio->length_focus = false; return true; }
    if ((code >= '0' && code <= '9') || code == '.') {
        studio->length_typing = true;
        studio->length_text[0] = (char)code;
        studio->length_text[1] = 0;
        return true;
    }
    return false;
}
