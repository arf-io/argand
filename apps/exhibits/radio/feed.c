/* Night Radio: the feed. The radio plays eight short pieces that a small
 * sequencer writes as it goes (a chord progression and a melody per piece,
 * at the piece's tempo); the spectrum is the energy of the notes sounding
 * at that moment in 32 bands from 55 Hz to 7 kHz, harmonics included. Each
 * piece has its own room: a stock stage background and a stock text
 * transition that brings its title in. Everything drawn is the SDK's; the
 * feed sends the music's numbers. */
#include "exhibit_embed.h"

#include <argand/json.h>
#include <argand/numeric.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TRACKS = 8, BANDS = 32, MAX_ACKS = 64 };

typedef struct Piece {
    const char *title, *key, *stage, *transition;
    int root;                       /* MIDI note of the key */
    bool minor;
    double bpm, seconds;
    int chords[4];                  /* scale degrees, 0-based */
} Piece;

static const Piece pieces[TRACKS] = {
    {"Harbour Lights", "D minor", "plasma", "departure-board", 50, true, 84, 96, {0, 5, 2, 6}},
    {"Slow Orbit", "F major", "aurora", "orbital-type", 53, false, 72, 120, {0, 3, 4, 0}},
    {"Copper Rain", "A minor", "wave", "skyfall-type", 57, true, 96, 88, {0, 6, 5, 4}},
    {"Night Ferry", "E-flat major", "concentric", "ink-tide", 51, false, 66, 110, {0, 4, 5, 3}},
    {"Lantern Field", "G major", "interference", "constellation-type", 55, false, 104, 92, {0, 5, 3, 4}},
    {"Salt and Static", "C minor", "moire", "static-resolve", 48, true, 120, 80, {0, 3, 6, 4}},
    {"Low Tide Choir", "B-flat major", "diagonal", "velvet-dissolve", 46, false, 60, 128, {0, 2, 3, 4}},
    {"Last Train North", "E minor", "chevrons", "ticker-type", 52, true, 112, 100, {0, 6, 3, 4}},
};

typedef struct Radio {
    ArgandJsonWriter *writer;
    int track, shown;
    bool playing, clicked;
    bool held;                      /* less motion is asked for: it stands at one moment of the piece until somebody plays */
    int sent_track;
    double sent_volume;
    int asked;                      /* tracks the keys asked to move by, made with the scene's time */
    double position, volume;        /* seconds into the piece; 0..1 */
    ArgandTimeUs last, last_read, last_sent;
    uint64_t last_intent;
    double level[BANDS];            /* eased toward the notes, so bars fall gently */
} Radio;

static const int major_scale[7] = {0, 2, 4, 5, 7, 9, 11}, minor_scale[7] = {0, 2, 3, 5, 7, 8, 10};

static double hz(double midi) { return 440.0 * pow(2.0, (midi - 69.0) / 12.0); }

static int degree_note(const Piece *p, int degree)
{
    const int *scale = p->minor ? minor_scale : major_scale;
    return p->root + 12 * (degree / 7) + scale[((degree % 7) + 7) % 7];
}

/* The notes sounding at t seconds and their loudness: the bar's chord, a
 * bass note, and a melody note each beat. */
static int notes_at(const Piece *p, double t, double *midi, double *gain)
{
    const double beat = t * p->bpm / 60.0, in_beat = beat - floor(beat);
    const int bar = (int)(beat / 4.0), chord = p->chords[bar % 4];
    const double swell = 0.55 + 0.45 * exp(-in_beat * 3.0);
    int n = 0;
    for (int k = 0; k < 3; ++k) { midi[n] = degree_note(p, chord + 2 * k) + 12; gain[n++] = 0.5 * swell; }
    midi[n] = degree_note(p, chord) - 12; gain[n++] = 0.9 * (0.4 + 0.6 * exp(-in_beat * 2.0));
    /* A melody that wanders over the chord, the same for the same beat. */
    const uint32_t h = argand_hash32((uint32_t)floor(beat) * 2654435761u ^ (uint32_t)p->root);
    midi[n] = degree_note(p, chord + (int)(h % 7)) + 24;
    gain[n++] = 0.8 * exp(-in_beat * 4.0);
    return n;
}

static void spectrum(Radio *r, double dt, char *out, size_t size)
{
    const Piece *p = &pieces[r->track];
    double midi[8], gain[8], target[BANDS] = {0};
    const int n = r->playing || r->held ? notes_at(p, r->position, midi, gain) : 0;
    for (int i = 0; i < n; ++i)
        for (int harmonic = 1; harmonic <= 6; ++harmonic) {
            const double f = hz(midi[i]) * harmonic;
            const double band = log(f / 55.0) / log(7040.0 / 55.0) * BANDS;
            const int b = (int)band;
            if (b < 0 || b >= BANDS) continue;
            target[b] += gain[i] / harmonic;
        }
    const double k = 1.0 - exp(-dt / 0.12);
    int w = 0;
    for (int b = 0; b < BANDS; ++b) {
        const double v = argand_kit_clamp(target[b] * r->volume, 0.0, 1.0);
        r->level[b] = v > r->level[b] ? v : r->level[b] + (v - r->level[b]) * k;
        w += snprintf(out + w, size - (size_t)w, "%s{\"x\":%.4f,\"y\":%.3f}", b ? "," : "", (b + 0.5) / BANDS, r->level[b]);
    }
}

static void choose(Exhibit *exhibit, Radio *r, int track, ArgandTimeUs now)
{
    r->track = ((track % TRACKS) + TRACKS) % TRACKS;
    r->position = 0;
    r->shown = r->track;
    const Piece *p = &pieces[r->track];
    /* The title in letter-spaced capitals, words three cells apart. */
    char spaced[96];
    int n = 0;
    for (const char *c = p->title; *c && n + 4 < (int)sizeof spaced; ++c) {
        if (*c == ' ') { n += snprintf(spaced + n, sizeof spaced - (size_t)n, "  "); continue; }
        spaced[n++] = (char)(*c >= 'a' && *c <= 'z' ? *c - 32 : *c);
        if (c[1]) spaced[n++] = ' ';
    }
    spaced[n] = 0;
    exhibit_command(exhibit,
        "[{\"op\":\"text-effect\",\"id\":\"title\",\"text\":\"%s\",\"transition\":\"%s\",\"startUs\":%lld},"
        "{\"op\":\"text-effect\",\"id\":\"artist\",\"text\":\"the sequencer  \\u00b7  %s  \\u00b7  %d bpm\",\"startUs\":%lld},"
        "{\"op\":\"backdrop\",\"id\":\"room\",\"stage\":\"%s\"},"
        "{\"op\":\"choice\",\"id\":\"tracks\",\"selected\":%d}]",
        spaced, p->transition, (long long)now, p->key, (int)p->bpm, (long long)now + 300000, p->stage, r->track);
}

static double number(const ArgandJson *json, uint32_t token, double fallback)
{
    const ArgandJsonToken *t = token == ARGAND_JSON_NONE ? NULL : argand_json_token(json, token);
    return t && t->type == ARGAND_JSON_NUMBER ? t->number : fallback;
}

static void read_scene(Exhibit *exhibit, Radio *r, ArgandTimeUs now)
{
    if (argand_scene_snapshot(exhibit->scene, r->writer)) return;
    ArgandJson *json = NULL;
    const ArgandJsonLimits limits = {.bytes = (size_t)1 << 22, .tokens = (size_t)1 << 17, .depth = 64};
    if (argand_json_parse(NULL, argand_json_writer_view(r->writer), &limits, &json, NULL)) return;
    uint64_t acks[MAX_ACKS];
    int count = 0;
    const uint32_t intents = argand_json_field(json, 0, "intents");
    for (uint32_t i = intents == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(json, intents); i != ARGAND_JSON_NONE; i = argand_json_after(json, intents, i)) {
        const uint64_t id = (uint64_t)number(json, argand_json_field(json, i, "id"), 0);
        if (count < MAX_ACKS) acks[count++] = id;
        if (id <= r->last_intent) continue;
        r->last_intent = id;
        const uint32_t event = argand_json_field(json, i, "event");
        if (event == ARGAND_JSON_NONE) continue;
        if (argand_json_string_equal(json, event, "/element/tracks/choice-changed")) {
            const int t = (int)number(json, argand_json_field(json, i, "value"), r->track);
            if (t != r->track) { choose(exhibit, r, t, now); r->playing = true; }
        } else if (argand_json_string_equal(json, event, "/element/prev/activated")) choose(exhibit, r, r->track - 1, now);
        else if (argand_json_string_equal(json, event, "/element/next/activated")) choose(exhibit, r, r->track + 1, now);
        else if (argand_json_string_equal(json, event, "/element/play/activated")) r->playing = !r->playing;
    }
    const uint32_t live = argand_json_field(json, 0, "live"), focus = live == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, live, "focus");
    if (focus == ARGAND_JSON_NONE || argand_json_token(json, focus)->type == ARGAND_JSON_NULL) exhibit_command(exhibit, "{\"op\":\"focus\",\"id\":\"tracks\"}");
    argand_json_destroy(json);
    if (!count) return;
    char batch[MAX_ACKS * 40 + 8];
    int n = snprintf(batch, sizeof batch, "[");
    for (int i = 0; i < count; ++i) n += snprintf(batch + n, sizeof batch - (size_t)n, "%s{\"op\":\"ack-intent\",\"id\":%llu}", i ? "," : "", (unsigned long long)acks[i]);
    snprintf(batch + n, sizeof batch - (size_t)n, "]");
    exhibit_command(exhibit, "%s", batch);
}

static bool input(Exhibit *exhibit, const ArgandEvent *event)
{
    Radio *r = exhibit->data;
    if (!r) return false;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) { r->clicked = true; return false; }
    if (event->kind == ARGAND_EVENT_WHEEL) { r->volume = argand_kit_clamp(r->volume + (event->data.wheel.dy > 0 ? -0.05 : 0.05), 0.0, 1.0); return true; }
    if (event->kind != ARGAND_EVENT_KEY || event->data.key.state == ARGAND_KEY_RELEASE || (event->data.key.modifiers & (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT)))
        return false;
    switch (event->data.key.key) {
    case ' ': r->playing = !r->playing; return true;
    case ARGAND_KEY_LEFT: --r->asked; return true;
    case ARGAND_KEY_RIGHT: ++r->asked; return true;
    case '+': case '=': r->volume = argand_kit_clamp(r->volume + 0.1, 0.0, 1.0); return true;
    case '-': case '_': r->volume = argand_kit_clamp(r->volume - 0.1, 0.0, 1.0); return true;
    default: return false;
    }
}

static void open(Exhibit *exhibit)
{
    Radio *r = calloc(1, sizeof *r);
    exhibit->data = r;
    if (!r) return;
    if (argand_json_writer_create(NULL, (size_t)1 << 22, &r->writer)) { free(r); exhibit->data = NULL; return; }
    r->playing = true;
    r->volume = 0.7;
    r->shown = -1;
}

static void close_radio(Exhibit *exhibit)
{
    Radio *r = exhibit->data;
    if (r) argand_json_writer_destroy(r->writer);
    free(r);
    exhibit->data = NULL;
}

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    Radio *r = exhibit->data;
    if (!r) return;
    const double dt = r->last ? (double)(now - r->last) / 1e6 : 0.0;
    r->last = now;
    if (r->shown < 0) {
        choose(exhibit, r, 0, now);
        if (argand_kit_app_reduced()) {
            r->held = true;
            r->playing = false;
            r->position = 8.7;
            /* The stock hues of the clock and the wire turn by the clock alone: here a degree an hour. */
            exhibit_command(exhibit, "[{\"op\":\"digits\",\"id\":\"clock\",\"ink\":{\"callback\":\"segment-hue\",\"params\":{\"stepUs\":3600000000}}},"
                                     "{\"op\":\"rule\",\"id\":\"wire\",\"paintHook\":{\"callback\":\"rule-hue\",\"params\":{\"stepUs\":3600000000}}}]");
        }
    }
    if (r->clicked || !r->last_read || now - r->last_read >= 50000) {
        r->clicked = false;
        r->last_read = now;
        read_scene(exhibit, r, now);
    }
    if (r->asked) { choose(exhibit, r, r->track + r->asked, now); r->asked = 0; }
    if (r->playing) { r->position += dt; r->held = false; }
    if (r->position >= pieces[r->track].seconds) choose(exhibit, r, r->track + 1, now);
    if (r->last_sent && now - r->last_sent < argand_kit_app_step(ARGAND_FRAME_US)) return;
    if (r->held && r->last_sent && r->sent_track == r->track && r->sent_volume == r->volume) return;
    r->last_sent = now;
    r->sent_track = r->track;
    r->sent_volume = r->volume;
    char bars[4096];
    spectrum(r, dt, bars, sizeof bars);
    const Piece *p = &pieces[r->track];
    const int at = (int)r->position, total = (int)p->seconds;
    exhibit_command(exhibit,
        "[{\"op\":\"plot\",\"id\":\"spectrum\",\"data\":[%s]},"
        "{\"op\":\"digits\",\"id\":\"clock\",\"text\":\"%d:%02d\"},"
        "{\"op\":\"progress\",\"id\":\"position\",\"value\":%d},"
        "{\"op\":\"label\",\"id\":\"times\",\"text\":\"%d:%02d / %d:%02d\"},"
        "{\"op\":\"progress\",\"id\":\"volume\",\"value\":%d},"
        "{\"op\":\"button\",\"id\":\"play\",\"label\":\"%s\"},"
        "{\"op\":\"label\",\"id\":\"station\",\"text\":\"%02d / %02d  \\u00b7  %s\"}]",
        bars, at / 60, at % 60, (int)(1000.0 * r->position / p->seconds), at / 60, at % 60, total / 60, total % 60,
        (int)lround(r->volume * 100), r->playing ? "\\u2016 pause" : "\\u25b8 play", r->track + 1, TRACKS, r->playing ? "playing" : "paused");
}

const ExhibitSpec exhibit_radio = {
    .id = "radio", .title = "NIGHT RADIO",
    .line = "Eight tunes that a small sequencer writes while it plays them. You see every note and hear none, so the neighbours sleep well.",
    .medium = "backdrop (stage backgrounds) \xc2\xb7 text-effect (transitions) \xc2\xb7 plot (bar-ink) \xc2\xb7 digits (segment-hue) \xc2\xb7 rule (rule-hue) \xc2\xb7 button \xc2\xb7 choice \xc2\xb7 shade (glass)",
    .story = ARGAND_KIT_STORY_COPPER, .document = doc_radio, .open = open, .feed = feed, .close = close_radio, .input = input,
    .code = EXHIBIT_SOURCES_radio,
};
