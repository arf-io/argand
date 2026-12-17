/* Orrery: the feed. A 3D model to turn, zoom and look at as faces, lines or points.
 *
 * The mesh is OBJ text. It is generated here (a trefoil knot tube with a
 * copper-to-verdigris vertex colour run) or read from the file named by
 * ARGAND_OBJ, then sent to the scene as a `mesh` resource. Every frame the
 * feed eases the camera toward where input has pointed it and sends the
 * model view its azimuth, elevation and distance. Keys, the pointer drag and
 * the wheel arrive through the document's `content` element, whose provider
 * (below) only records what the user did; the feed turns that into commands. */
#include "exhibit_embed.h"

#include <argand/backdrop.h>
#include <argand/window.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { STYLE_SOLID, STYLE_WIRE, STYLE_POINTS, STYLE_COUNT };
enum { OBJ_LIMIT = 2 * 1024 * 1024 };           /* bytes of a user's OBJ we will read */

typedef struct Orrery {
    /* The model. */
    char note[160];                              /* why we are showing the stand-in */
    char source[80];                             /* "trefoil knot" or the file's name */
    size_t vertices, faces;
    double radius;                               /* half-diagonal of the vertex bounds */

    /* Where the user has pointed the camera (targets), and where it is (eased). */
    double az_target, el_target, zoom_target;
    double az, el, zoom;
    double phase;                                /* azimuth the auto-orbit has added; it holds when the orbit stops */
    double breath;                               /* 1 while orbiting: a slow nod in elevation, eased in and out */
    bool spin;                                   /* auto-orbit */
    int style;
    bool dragging;
    ArgandCellPoint last;

    ArgandTimeUs last_frame, last_readout, last_sent;
    double sent_az, sent_el, sent_distance;      /* what the scene has, so an unchanged view costs nothing */
    int sent_style;
    bool sent_any, sent_static;
    ArgandPanelContentProvider provider;
} Orrery;

static const double PI = 3.14159265358979323846;
static const double HOME_AZ = 0.6, HOME_EL = 0.35, HOME_ZOOM = 0.85;
static const double ZOOM_MIN = 0.5, ZOOM_MAX = 2.6, FIELD = 0.62;
/* Painting the model costs milliseconds per frame (the raster is exact), so
 * the self-driven orbit is sent at this cadence; the user's own input is
 * always sent at once. */
static const ArgandTimeUs ORBIT_STEP_US = ARGAND_FRAME_US;

static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---- the procedural model ---------------------------------------------- */

/* A trefoil knot swept with a tube, one colour per ring: copper, amber,
 * sand and verdigris in a loop. Returns malloc'd OBJ text. */
static char *knot_obj(size_t *vertices, size_t *faces)
{
    enum { RINGS = 132, SIDES = 10 };
    static const double stops[4][3] = {{0.710, 0.396, 0.227}, {0.851, 0.604, 0.357}, {0.906, 0.784, 0.561}, {0.498, 0.639, 0.604}};
    const size_t capacity = (size_t)RINGS * SIDES * 72 + (size_t)RINGS * SIDES * 40 + 64;
    char *text = malloc(capacity);
    if (!text) return NULL;
    size_t at = 0;
    for (int i = 0; i < RINGS; ++i) {
        const double t = 2.0 * PI * i / RINGS;
        const double p[3] = {sin(t) + 2.0 * sin(2.0 * t), cos(t) - 2.0 * cos(2.0 * t), -sin(3.0 * t)};
        double d1[3] = {cos(t) + 4.0 * cos(2.0 * t), -sin(t) + 4.0 * sin(2.0 * t), -3.0 * cos(3.0 * t)};
        double d2[3] = {-sin(t) - 8.0 * sin(2.0 * t), -cos(t) + 8.0 * cos(2.0 * t), 9.0 * sin(3.0 * t)};
        const double l1 = sqrt(d1[0] * d1[0] + d1[1] * d1[1] + d1[2] * d1[2]);
        for (int k = 0; k < 3; ++k) d1[k] /= l1;
        const double along = d2[0] * d1[0] + d2[1] * d1[1] + d2[2] * d1[2];
        for (int k = 0; k < 3; ++k) d2[k] -= along * d1[k];
        const double l2 = sqrt(d2[0] * d2[0] + d2[1] * d2[1] + d2[2] * d2[2]);
        for (int k = 0; k < 3; ++k) d2[k] /= l2;
        const double b[3] = {d1[1] * d2[2] - d1[2] * d2[1], d1[2] * d2[0] - d1[0] * d2[2], d1[0] * d2[1] - d1[1] * d2[0]};
        const double radius = 0.34 + 0.07 * sin(3.0 * t + 0.8);
        /* The colour run: four stops round the loop, eased. */
        const double u = 4.0 * i / RINGS;
        const int s0 = (int)u % 4, s1 = (s0 + 1) % 4;
        const double f = u - floor(u), e = f * f * (3.0 - 2.0 * f);
        double c[3];
        for (int k = 0; k < 3; ++k) c[k] = stops[s0][k] + (stops[s1][k] - stops[s0][k]) * e;
        for (int j = 0; j < SIDES; ++j) {
            const double phi = 2.0 * PI * j / SIDES;
            double v[3];
            for (int k = 0; k < 3; ++k) v[k] = p[k] + radius * (cos(phi) * d2[k] + sin(phi) * b[k]);
            at += (size_t)snprintf(text + at, capacity - at, "v %.4f %.4f %.4f %.3f %.3f %.3f\n", v[0], v[1], v[2], c[0], c[1], c[2]);
        }
    }
    for (int i = 0; i < RINGS; ++i)
        for (int j = 0; j < SIDES; ++j) {
            const int i2 = (i + 1) % RINGS, j2 = (j + 1) % SIDES;
            at += (size_t)snprintf(text + at, capacity - at, "f %d %d %d %d\n", i * SIDES + j + 1, i2 * SIDES + j + 1,
                                   i2 * SIDES + j2 + 1, i * SIDES + j2 + 1);
        }
    *vertices = (size_t)RINGS * SIDES;
    *faces = (size_t)RINGS * SIDES;
    return text;
}

/* ---- reading a user's OBJ ---------------------------------------------- */

/* The file's bytes, NUL terminated, or NULL with a reason in why. */
static char *read_file(const char *path, char *why, size_t why_size)
{
    FILE *file = fopen(path, "rb");
    if (!file) { snprintf(why, why_size, "cannot open it"); return NULL; }
    char *text = malloc(OBJ_LIMIT + 1);
    const size_t count = text ? fread(text, 1, OBJ_LIMIT + 1, file) : 0;
    fclose(file);
    if (!text || !count) { free(text); snprintf(why, why_size, "it is empty or unreadable"); return NULL; }
    if (count > OBJ_LIMIT) { free(text); snprintf(why, why_size, "it is over %d MiB", OBJ_LIMIT >> 20); return NULL; }
    text[count] = 0;
    return text;
}

/* Count "v" and "f" lines and the vertex bounds' half-diagonal. */
static void measure_obj(const char *text, Orrery *o)
{
    double low[3] = {0}, high[3] = {0};
    o->vertices = o->faces = 0;
    for (const char *line = text; *line;) {
        if (line[0] == 'v' && (line[1] == ' ' || line[1] == '\t')) {
            char *end;
            double v[3];
            const char *p = line + 1;
            int got = 0;
            for (; got < 3; ++got) {
                v[got] = strtod(p, &end);
                if (end == p) break;
                p = end;
            }
            if (got == 3) {
                for (int k = 0; k < 3; ++k) {
                    if (!o->vertices || v[k] < low[k]) low[k] = v[k];
                    if (!o->vertices || v[k] > high[k]) high[k] = v[k];
                }
                ++o->vertices;
            }
        } else if (line[0] == 'f' && (line[1] == ' ' || line[1] == '\t')) ++o->faces;
        const char *next = strchr(line, '\n');
        if (!next) break;
        line = next + 1;
    }
    double sum = 0;
    for (int k = 0; k < 3; ++k) sum += (high[k] - low[k]) * (high[k] - low[k]) / 4.0;
    o->radius = sqrt(sum);
    if (!(o->radius > 0)) o->radius = 1;
}

/* text as the inside of a JSON string, cut to fit size. */
static void json_escape(char *out, size_t size, const char *text)
{
    size_t at = 0;
    for (; *text && at + 7 < size; ++text) {
        const unsigned char c = (unsigned char)*text;
        if (c == '"' || c == '\\') { out[at++] = '\\'; out[at++] = (char)c; }
        else if (c < 0x20) at += (size_t)snprintf(out + at, size - at, "\\u%04x", c);
        else out[at++] = (char)c;
    }
    out[at] = 0;
}

/* A mesh command carrying the OBJ as one JSON string. malloc'd, or NULL. */
static char *mesh_command(const char *obj)
{
    const size_t length = strlen(obj);
    char *json = malloc(length * 6 + 64);
    if (!json) return NULL;
    size_t at = (size_t)sprintf(json, "{\"op\":\"mesh\",\"id\":\"orrery-mesh\",\"obj\":\"");
    for (size_t i = 0; i < length; ++i) {
        const unsigned char c = (unsigned char)obj[i];
        if (c == '"' || c == '\\') { json[at++] = '\\'; json[at++] = (char)c; }
        else if (c == '\n') { json[at++] = '\\'; json[at++] = 'n'; }
        else if (c < 0x20) at += (size_t)sprintf(json + at, "\\u%04x", c);
        else json[at++] = (char)c;
    }
    strcpy(json + at, "\"}");
    return json;
}

static bool send_mesh(Exhibit *exhibit, const char *obj)
{
    char *json = mesh_command(obj);
    if (!json) return false;
    const bool ok = argand_scene_command(exhibit->scene, (ArgandByteView){json, strlen(json)}) == ARGAND_RESULT_OK;
    free(json);
    return ok;
}

/* The mesh the scene will show: ARGAND_OBJ if it parses, else the knot. */
static void load_model(Exhibit *exhibit, Orrery *o)
{
    const char *path = ak_setting("OBJ");
    if (path && *path) {
        char why[96] = "";
        char *text = read_file(path, why, sizeof why);
        if (text) {
            measure_obj(text, o);
            if (o->vertices && o->faces && send_mesh(exhibit, text)) {
                const char *slash = strrchr(path, '/');
                snprintf(o->source, sizeof o->source, "%s", slash ? slash + 1 : path);
                free(text);
                return;
            }
            if (!why[0]) snprintf(why, sizeof why, "the scene would not take it: %s", argand_scene_error(exhibit->scene));
            free(text);
        }
        snprintf(o->note, sizeof o->note, "ARGAND_OBJ: %.90s", why);
    }
    size_t vertices, faces;
    char *obj = knot_obj(&vertices, &faces);
    if (obj && send_mesh(exhibit, obj)) {
        o->vertices = vertices;
        o->faces = faces;
        measure_obj(obj, o);
        snprintf(o->source, sizeof o->source, "trefoil knot");
    } else {
        snprintf(exhibit->error, sizeof exhibit->error, "orrery: no model");
        exhibit->failed = true;
    }
    free(obj);
}

/* ---- input --------------------------------------------------------------- */

static void reset(Orrery *o)
{
    /* Come home by the short way round, keeping what the orbit has added. */
    o->az += o->phase;
    o->phase = 0;
    o->az_target = HOME_AZ + 2.0 * PI * floor((o->az - HOME_AZ) / (2.0 * PI) + 0.5);
    o->el_target = HOME_EL;
    o->zoom_target = HOME_ZOOM;
    o->spin = !ak_app_reduced();
    o->style = STYLE_SOLID;
}

static void zoom_by(Orrery *o, double factor) { o->zoom_target = clamp(o->zoom_target * factor, ZOOM_MIN, ZOOM_MAX); }

static bool on_key(Orrery *o, uint32_t key)
{
    switch (key) {
    case ARGAND_KEY_LEFT: case 'h': o->az_target -= 0.22; return true;
    case ARGAND_KEY_RIGHT: case 'l': o->az_target += 0.22; return true;
    case ARGAND_KEY_UP: case 'k': o->el_target = clamp(o->el_target + 0.14, -1.4, 1.4); return true;
    case ARGAND_KEY_DOWN: case 'j': o->el_target = clamp(o->el_target - 0.14, -1.4, 1.4); return true;
    case '+': case '=': zoom_by(o, 0.88); return true;
    case '-': case '_': zoom_by(o, 1.0 / 0.88); return true;
    case ' ': o->spin = !o->spin; return true;
    case 'r': reset(o); return true;
    case '1': o->style = STYLE_SOLID; return true;
    case '2': o->style = STYLE_WIRE; return true;
    case '3': o->style = STYLE_POINTS; return true;
    default: return false;
    }
}

static ArgandResult on_event(void *context, ArgandEventContext *at, const ArgandEvent *event, ArgandEventReply *reply)
{
    Orrery *o = context;
    ArgandCellPoint point;
    switch (event->kind) {
    case ARGAND_EVENT_KEY:
        if (event->data.key.state == ARGAND_KEY_RELEASE || (event->data.key.modifiers & (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT))) break;
        reply->consume = on_key(o, event->data.key.key);
        break;
    case ARGAND_EVENT_POINTER_DOWN:
        if (!argand_event_local_position(at, &point)) break;
        o->dragging = true;
        o->last = point;
        reply->capture = ARGAND_CAPTURE_TAKE;
        reply->consume = true;
        break;
    case ARGAND_EVENT_POINTER_MOVE:
        if (!o->dragging || !argand_event_local_position(at, &point)) break;
        /* A cell is twice as tall as wide, so a row turns the model further. */
        o->az_target -= (point.x - o->last.x) * 0.045;
        o->el_target = clamp(o->el_target + (point.y - o->last.y) * 0.09, -1.4, 1.4);
        o->last = point;
        reply->consume = true;
        break;
    case ARGAND_EVENT_POINTER_UP:
    case ARGAND_EVENT_POINTER_CANCEL:
        o->dragging = false;
        reply->capture = ARGAND_CAPTURE_RELEASE;
        reply->consume = true;
        break;
    case ARGAND_EVENT_WHEEL:
        zoom_by(o, pow(1.1, event->data.wheel.dy));
        reply->consume = true;
        break;
    default: break;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_nothing(const void *context, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)context; (void)paint; (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult update_nothing(void *context, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    (void)context; (void)info; (void)reply;
    return ARGAND_RESULT_OK;
}

static const ArgandPanelContentProvider *input_provider(void *user, const char *element)
{
    (void)element;
    Orrery *o = user;
    o->provider = (ArgandPanelContentProvider){.context = o, .paint = paint_nothing, .update = update_nothing, .event = on_event};
    return &o->provider;
}

/* ---- the starfield's look ---------------------------------------------------- */

/* The stock lattice supplies the stars; this gives them the Copper story's
 * light (warm whites and a few verdigris ones), fades them toward the edge of
 * the lattice and lets them breathe. The lattice's radius is the document's. */
static const double REACH = 110.0, BREATH = 0.9;         /* the lattice's radius, and radians of a breath a second */

static ArgandRgba star_tint(double hue)
{
    static const ArgandRgba tints[4] = {{146, 114, 91, 255}, {214, 186, 164, 255}, {231, 200, 143, 255}, {127, 163, 154, 255}};
    return tints[hue < 0.5 ? 0 : hue < 0.8 ? 1 : hue < 0.93 ? 2 : 3];
}

static ArgandResult star_look(void *user, const ArgandBackdropView *view, const ArgandStar *star, double distance, double depth, ArgandStarLook *out, ArgandStarMark *marks, size_t capacity)
{
    (void)user; (void)depth;
    const double breathe = 0.78 + 0.22 * sin((double)view->time / 1e6 * BREATH + star->phase * 2.0 * PI);
    const double alpha = clamp((1.0 - distance / REACH) * (0.3 + 0.7 * star->luminance) * breathe * 1.6, 0.0, 1.0);
    *out = (ArgandStarLook){.color = star_tint(star->hue), .mark_count = alpha > 0.02 ? 1 : 0};
    marks[0] = (ArgandStarMark){.alpha = alpha};
    if (star->luminance > 0.9 && out->mark_count && capacity >= 3) {
        out->mark_count = 3;
        marks[1] = (ArgandStarMark){.dx = -1, .alpha = alpha * 0.4};
        marks[2] = (ArgandStarMark){.dx = 1, .alpha = alpha * 0.4};
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult fill_stars(void *instance, void *record)
{
    (void)instance;
    ((ArgandStarfield *)record)->look = star_look;
    return ARGAND_RESULT_OK;
}

/* ---- the exhibit ---------------------------------------------------------- */

static void open(Exhibit *exhibit)
{
    Orrery *o = calloc(1, sizeof *o);
    if (!o) { exhibit->failed = true; snprintf(exhibit->error, sizeof exhibit->error, "orrery: out of memory"); return; }
    exhibit->data = o;
    o->az = o->az_target = HOME_AZ;
    o->el = o->el_target = HOME_EL;
    o->zoom = o->zoom_target = HOME_ZOOM;
    o->spin = true;
    const ArgandSceneCallback callbacks[] = {
        {.name = "orrery-input", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))input_provider,
         .user = o, .signature = "panel-content", .help = "Keys, drag and wheel of the Orrery."},
        {.name = "orrery-stars", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_stars,
         .signature = "backdrop-stars", .help = "Warm, breathing stars for the stock lattice."},
    };
    ArgandResult registered = ARGAND_RESULT_OK;
    for (size_t i = 0; registered == ARGAND_RESULT_OK && i < sizeof callbacks / sizeof *callbacks; ++i)
        registered = argand_scene_register_callback(exhibit->scene, &callbacks[i]);
    if (registered != ARGAND_RESULT_OK) {
        exhibit->failed = true;
        snprintf(exhibit->error, sizeof exhibit->error, "orrery: %s", argand_scene_error(exhibit->scene));
        return;
    }
    load_model(exhibit, o);
}

static void close(Exhibit *exhibit)
{
    free(exhibit->data);
    exhibit->data = NULL;
}

/* The distance at which the model-view's own fit would frame the bounds,
 * which the zoom multiplies. Mirrors the view's fit for its aspect. */
static double fit_distance(const Orrery *o, ArgandCellSize size)
{
    const double aspect = size.rows ? (double)size.columns * 2.0 / ((double)size.rows * 4.0) : 1.0;
    const double narrow = aspect < 1.0 ? aspect : 1.0;
    return o->radius / sin(atan(tan(FIELD / 2.0) * narrow)) * 1.04;
}

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    Orrery *o = exhibit->data;
    if (!o) return;
    if (!o->sent_any && ak_app_reduced()) o->spin = false;      /* less motion is asked for: the model stands until it is turned */
    const double dt = o->last_frame ? clamp((double)(now - o->last_frame) / 1e6, 0.001, 1.0) : 0.016;
    o->last_frame = now;

    if (o->spin && !o->dragging) o->phase += 0.52 * dt;
    /* Ease toward what the user asked for. */
    const double k = 1.0 - exp(-dt * 7.0);
    o->az += (o->az_target - o->az) * k;
    o->el += (o->el_target - o->el) * k;
    o->zoom += (o->zoom_target - o->zoom) * (1.0 - exp(-dt * 5.0));
    o->breath += ((o->spin ? 1.0 : 0.0) - o->breath) * k;

    const ArgandCellSize size = exhibit->size.columns ? exhibit->size : (ArgandCellSize){120, 36};
    const double azimuth = o->az + o->phase;
    const double elevation = o->el + o->breath * 0.05 * sin((double)now / 1e6 * 0.35);
    const double distance = o->zoom * fit_distance(o, size);
    const bool easing = fabs(o->az_target - o->az) > 1e-3 || fabs(o->el_target - o->el) > 1e-3 || fabs(o->zoom_target - o->zoom) > 1e-3;
    const bool changed = !o->sent_any || o->style != o->sent_style || fabs(azimuth - o->sent_az) > 1e-4 ||
                         fabs(elevation - o->sent_el) > 1e-4 || fabs(distance - o->sent_distance) > 1e-4;
    if (changed && (easing || !o->sent_any || o->style != o->sent_style || now - o->last_sent >= ak_app_step(ORBIT_STEP_US))) {
        static const char *const draws[STYLE_COUNT] = {"faces", "wire", "points"};
        /* The stars turn a fifth as far as the camera, which is what depth looks like. */
        const double yaw = azimuth * 180.0 / PI * 0.2, pitch = -elevation * 180.0 / PI * 0.2;
        exhibit_command(exhibit,
            "[{\"op\":\"model-view\",\"id\":\"model\",\"azimuth\":%.4f,\"elevation\":%.4f,\"distance\":%.4f,\"draw\":\"%s\","
            "\"sample\":{\"mode\":\"shapes\",\"average\":\"linear\"}},"
            "{\"op\":\"backdrop\",\"id\":\"sky\",\"view\":{\"background\":\"#110c0a\",\"camera\":{\"pose\":{\"position\":[0,0,0],\"yaw\":%.3f,\"pitch\":%.3f}},"
            "\"fovDegrees\":70,\"nearDepth\":0.15,\"farDepth\":400,\"raster\":{\"layers\":6,\"keptLayers\":3,\"depthScale\":1024,\"mergeDepth\":2}}}]",
            azimuth, elevation, distance, draws[o->style], yaw, pitch);
        o->sent_any = true;
        o->last_sent = now;
        o->sent_az = azimuth;
        o->sent_el = elevation;
        o->sent_distance = distance;
        o->sent_style = o->style;
    }

    if (!o->sent_static) {
        o->sent_static = true;
        char source[240], note[400];
        json_escape(source, sizeof source, o->source);
        json_escape(note, sizeof note, o->note);
        exhibit_command(exhibit, "{\"op\":\"label\",\"id\":\"source\",\"text\":\"%s%s%s\"}", source, note[0] ? "\\n" : "", note);
    }

    /* The readouts glide with the camera; ten a second is plenty. */
    if (!o->last_readout || now - o->last_readout >= 100000) {
        o->last_readout = now;
        double yaw = fmod(azimuth * 180.0 / PI, 360.0);
        if (yaw < 0) yaw += 360.0;
        static const char *const names[STYLE_COUNT] = {"solid", "wire", "points"};
        exhibit_command(exhibit,
            "{\"op\":\"label\",\"id\":\"readout-values\",\"text\":\"%zu\\n%zu\\n%.1f\\u00b0\\n%.1f\\u00b0\\n%s\\n%s\"}",
            o->vertices, o->faces, yaw, elevation * 180.0 / PI, names[o->style], o->spin ? "auto" : "hand");
        const int bar = (int)clamp(2.0 + 5.0 * o->zoom, 3.0, 14.0);
        exhibit_command(exhibit,
            "[{\"op\":\"box\",\"id\":\"scale\",\"items\":[{\"columns\":{\"min\":%d,\"max\":%d,\"bounded\":true}},{\"growColumns\":true}]},"
            "{\"op\":\"label\",\"id\":\"scale-name\",\"text\":\"%.2f\\u00d7\"}]",
            bar, bar, o->zoom);
    }
}

const ExhibitSpec exhibit_orrery = {
    .id = "orrery", .title = "ORRERY",
    .line = "A 3D model to turn with the arrow keys. It opens on a trefoil knot.",
    .medium = "mesh \xc2\xb7 model-view (shapes, lit) \xc2\xb7 backdrop (starfield) \xc2\xb7 content (input) \xc2\xb7 text-effect \xc2\xb7 rule",
    .story = AK_STORY_COPPER, .document = doc_orrery, .open = open, .feed = feed, .close = close, .code = EXHIBIT_SOURCES_orrery,
};
