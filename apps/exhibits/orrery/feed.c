/* Fashionably Late: the feed. Twelve 3D models make their entrances, and each
 * is there to turn, zoom and look at as faces, lines or points.
 *
 * A model is OBJ text. The twelve are made here, and the file named by
 * ARGAND_OBJ comes before them. Each is sent to the scene as a `mesh` resource,
 * and the model view is told which one to show. When another is asked for, the
 * one on the floor leaves, the floor stays empty for a moment, and the next
 * one arrives from far away, turning. Until somebody touches the screen the
 * next one comes by itself.
 *
 * Every frame the feed eases the camera toward where input has pointed it and
 * sends the model view its azimuth, elevation and distance. Keys, the pointer
 * drag and the wheel arrive through the document's `content` element, whose
 * provider (below) only records what the user did; the feed turns that into
 * commands. The tiles of the mirror ball reflect the stars behind it; how much
 * of them is mirror is the user's, by the key m or ARGAND_MIRROR=clear|soft|off.
 * The id is that of the Orrery, which showed the knot alone. */
#include "exhibit_embed.h"

#include <argand/backdrop.h>
#include <argand/window.h>

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { STYLE_SOLID, STYLE_WIRE, STYLE_POINTS, STYLE_COUNT };
enum { MIRROR_CLEAR, MIRROR_SOFT, MIRROR_OFF, MIRROR_COUNT };
enum { OBJ_LIMIT = 2 * 1024 * 1024 };           /* bytes of a user's OBJ we will read */

enum { HERE_NOW, LEAVING, AWAITED, ARRIVING };          /* what the floor is doing */
enum { MOST_FIGURES = 16 };

/* One model as the scene has it. */
typedef struct Figure {
    char mesh[24], name[80];                     /* its resource, and what it is called */
    const char *late;                            /* why it is late */
    size_t vertices, faces;
    double radius;                               /* half-diagonal of the vertex bounds */
    double azimuth, elevation, near;             /* how it likes to be seen */
    bool swings, glass;
} Figure;

typedef struct Show {
    /* The models. */
    Figure figures[MOST_FIGURES];
    int count, made, own;                        /* how many there are to be, how many of ours are made, and whether the first is the user's */
    char note[160];                              /* why the user's is not here */
    int on, next, asked;                         /* who is on the floor, who comes after, and who was asked for (-1: nobody) */
    int floor;
    ArgandTimeUs since;                          /* when it began to do that */
    bool again;                                  /* it has just been put back, and stays its whole time from now */
    bool used;                                   /* somebody has touched it, so the next one waits to be asked */
    bool tapped;                                 /* the pointer went down and has not moved */

    /* Where the user has pointed the camera (targets), and where it is (eased). */
    double az_target, el_target, zoom_target;
    double az, el, zoom;
    double phase;                                /* azimuth the auto-orbit has added; it holds when the orbit stops */
    double breath;                               /* 1 while orbiting: a slow nod in elevation, eased in and out */
    bool spin;                                   /* auto-orbit */
    int style, mirror, own_mirror;               /* and how clear a mirror is: now, and as the user set it for every start */
    bool dragging;
    ArgandCellPoint last;

    ArgandTimeUs last_frame, last_readout, last_sent;
    double sent_az, sent_el, sent_distance;      /* what the scene has, so an unchanged view costs nothing */
    int sent_style, sent_on, sent_mirror, named_glass;
    bool sent_any, sent_static;
    int told;                                    /* whose name is written, or -1 */
    int narrow;                                  /* 1 where the title stands closer together, 2 where there is no room for the readout either */
    ArgandPanelContentProvider provider;
} Show;

static const double PI = 3.14159265358979323846;
static const double HOME_ZOOM = 0.85;
static const double ZOOM_MIN = 0.5, ZOOM_MAX = 2.6, FIELD = 0.62;
/* Painting the model costs milliseconds per frame (the raster is exact), so
 * the self-driven orbit is sent at this cadence; the user's own input is
 * always sent at once. */
static const ArgandTimeUs ORBIT_STEP_US = ARGAND_FRAME_US;
static const ArgandTimeUs LEAVE_US = 450000, WAIT_US = 550000, ARRIVE_US = 1300000;     /* an entrance, with the moment before it */
static const ArgandTimeUs STAY_US = 8000000;             /* how long one stays before the next comes by itself */
static const double FAR = 5.2, TWIRL = 3.4;             /* how far off it begins (a power of e), and how far it turns on the way */

static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---- the lineup -------------------------------------------------------------
 *
 * Every model is made here, as OBJ text: "v x y z r g b" for a point with its
 * colour and "f a b c d" for a face. A part is a grid of points whose
 * neighbours are joined, so a hat is a line turned about an axis, a chain is a
 * row of tubes and an umbrella is eight bent panels. Points that two faces
 * share round the light between them; a facet that should stay sharp, as on a
 * diamond, has points of its own. */

typedef struct Spot { double x, y, z; } Spot;           /* a point, or a colour from 0 to 1 */
typedef struct Pose { Spot at, turn; double size; } Pose;       /* turned about x, y and z in degrees, sized, then moved */

enum { GRID = 1024 };                                   /* the points of the largest part */
typedef struct Cloth {
    char *text;
    size_t at, room, vertices, faces;
    bool torn;                                          /* there was no memory for it */
    Spot points[GRID], inks[GRID];
} Cloth;

static const Spot COPPER = {0.710, 0.396, 0.227}, AMBER = {0.851, 0.604, 0.357}, SAND = {0.906, 0.784, 0.561}, VERDIGRIS = {0.498, 0.639, 0.604};
static const Spot GOLD = {0.930, 0.700, 0.300}, CREAM = {0.960, 0.915, 0.830}, ROSE = {0.830, 0.270, 0.300}, PLUM = {0.420, 0.250, 0.330};
static const Spot TEAL = {0.170, 0.330, 0.360}, OLIVE = {0.560, 0.610, 0.260}, ICE = {0.800, 0.920, 0.940};
static const Pose HERE = {.size = 1};

static Spot spot(double x, double y, double z) { return (Spot){x, y, z}; }
static Spot add(Spot a, Spot b) { return spot(a.x + b.x, a.y + b.y, a.z + b.z); }
static Spot less(Spot a, Spot b) { return spot(a.x - b.x, a.y - b.y, a.z - b.z); }
static Spot times(Spot a, double k) { return spot(a.x * k, a.y * k, a.z * k); }
static Spot blend(Spot a, Spot b, double k) { return add(times(a, 1 - k), times(b, k)); }
static double dot(Spot a, Spot b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Spot cross(Spot a, Spot b) { return spot(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static Spot unit(Spot a) { const double l = sqrt(dot(a, a)); return l > 0 ? times(a, 1 / l) : spot(0, 1, 0); }
static double smooth(double t) { t = clamp(t, 0, 1); return t * t * (3 - 2 * t); }
static double radians(double degrees) { return degrees * PI / 180; }

static Spot put(Pose pose, Spot p)
{
    const Spot t = spot(radians(pose.turn.x), radians(pose.turn.y), radians(pose.turn.z));
    p = spot(p.x, p.y * cos(t.x) - p.z * sin(t.x), p.y * sin(t.x) + p.z * cos(t.x));
    p = spot(p.x * cos(t.y) + p.z * sin(t.y), p.y, p.z * cos(t.y) - p.x * sin(t.y));
    p = spot(p.x * cos(t.z) - p.y * sin(t.z), p.x * sin(t.z) + p.y * cos(t.z), p.z);
    return add(times(p, pose.size), pose.at);
}

static void sew(Cloth *c, const char *format, ...)
{
    if (c->torn) return;
    if (c->room - c->at < 256) {
        const size_t room = c->room ? c->room * 2 : 65536;
        char *text = realloc(c->text, room);
        if (!text) { c->torn = true; return; }
        c->text = text;
        c->room = room;
    }
    va_list words;
    va_start(words, format);
    c->at += (size_t)vsnprintf(c->text + c->at, c->room - c->at, format, words);
    va_end(words);
}

static void pin(Cloth *c, Spot p, Spot ink)
{
    sew(c, "v %.4f %.4f %.4f %.3f %.3f %.3f\n", p.x, p.y, p.z, clamp(ink.x, 0, 1), clamp(ink.y, 0, 1), clamp(ink.z, 0, 1));
    ++c->vertices;
}

/* A face of four points of the grid, or of the three that are left where two of them are in one place. */
static void face(Cloth *c, size_t first, const int corner[4])
{
    int kept[4], count = 0;
    for (int i = 0; i < 4; ++i) {
        const Spot gap = less(c->points[corner[i]], c->points[corner[(i + 1) % 4]]);
        if (dot(gap, gap) > 1e-7) kept[count++] = corner[i];
    }
    if (count < 3) return;
    sew(c, "f");
    for (int i = 0; i < count; ++i) sew(c, " %zu", first + (size_t)kept[i]);
    sew(c, "\n");
    ++c->faces;
}

/* Join the grid's points: `around` the end of each row to its beginning, and `over` the last row to the first. */
static void skin(Cloth *c, int rows, int columns, bool around, bool over)
{
    const size_t first = c->vertices + 1;
    for (int i = 0; i < rows * columns; ++i) pin(c, c->points[i], c->inks[i]);
    for (int row = 0; row + !over < rows; ++row)
        for (int column = 0; column + !around < columns; ++column) {
            const int below = (row + 1) % rows * columns, beside = (column + 1) % columns;
            face(c, first, (int[4]){row * columns + column, row * columns + beside, below + beside, below + column});
        }
}

/* Four points of their own, so that the light on them is one flat light. */
static void facet(Cloth *c, Spot p, Spot q, Spot r, Spot s, Spot ink)
{
    const Spot corners[4] = {p, q, r, s};
    for (int i = 0; i < 4; ++i) { c->points[i] = corners[i]; c->inks[i] = ink; }
    const size_t first = c->vertices + 1;
    for (int i = 0; i < 4; ++i) pin(c, corners[i], ink);
    face(c, first, (int[4]){0, 1, 2, 3});
}

static void block(Cloth *c, Pose pose, Spot half, Spot ink)
{
    for (int axis = 0; axis < 3; ++axis)
        for (int side = -1; side <= 1; side += 2) {
            Spot corner[4];
            for (int i = 0; i < 4; ++i) {
                const double u = i == 1 || i == 2 ? 1 : -1, v = i >= 2 ? 1 : -1;
                const double p[3] = {axis == 0 ? side : u, axis == 1 ? side : axis == 0 ? u : v, axis == 2 ? side : v};
                corner[i] = put(pose, spot(p[0] * half.x, p[1] * half.y, p[2] * half.z));
            }
            facet(c, corner[0], corner[1], corner[2], corner[3], ink);
        }
}

/* A line of (distance from the axis, height) turned about the upright axis. The same point twice with two colours is a
 * sharp edge between them. `bend`, where there is one, moves each point afterwards. */
typedef struct Turning { double r, y; Spot ink; } Turning;
static void lathe(Cloth *c, Pose pose, const Turning *line, int count, int sides, Spot (*bend)(Spot))
{
    for (int i = 0; i < count; ++i)
        for (int k = 0; k < sides; ++k) {
            const double a = 2 * PI * k / sides;
            const Spot p = spot(line[i].r * sin(a), line[i].y, line[i].r * cos(a));
            c->points[i * sides + k] = put(pose, bend ? bend(p) : p);
            c->inks[i * sides + k] = line[i].ink;
        }
    skin(c, count, sides, true, false);
}

static void ball(Cloth *c, Spot at, Spot radius, int rows, int sides, Spot ink)
{
    for (int i = 0; i <= rows; ++i)
        for (int k = 0; k < sides; ++k) {
            const double down = PI * i / rows, a = 2 * PI * k / sides, r = i == 0 || i == rows ? 0 : sin(down);
            c->points[i * sides + k] = add(at, spot(radius.x * r * sin(a), radius.y * cos(down), radius.z * r * cos(a)));
            c->inks[i * sides + k] = ink;
        }
    skin(c, rows + 1, sides, true, false);
}

/* A tube along a line. Its rings are carried from one point to the next without a twist, and where the ends meet, the
 * twist that is left is spread over all of them. */
static void tube(Cloth *c, const Spot *line, int count, bool closed, double thick, int sides, Spot ink)
{
    Spot along[160], out[160];
    if (count < 2 || count > 160) return;
    for (int i = 0; i < count; ++i)
        along[i] = unit(closed ? less(line[(i + 1) % count], line[(i + count - 1) % count]) : less(line[i + 1 < count ? i + 1 : i], line[i ? i - 1 : 0]));
    out[0] = unit(cross(along[0], fabs(along[0].y) < 0.9 ? spot(0, 1, 0) : spot(1, 0, 0)));
    for (int i = 1; i < count; ++i) out[i] = unit(less(out[i - 1], times(along[i], dot(out[i - 1], along[i]))));
    double left = 0;
    if (closed) {
        const Spot back = unit(less(out[count - 1], times(along[0], dot(out[count - 1], along[0]))));
        left = atan2(dot(cross(back, out[0]), along[0]), dot(back, out[0]));
    }
    const int ends = closed ? 0 : 1, rows = count + 2 * ends;
    for (int row = 0; row < rows; ++row) {
        const int i = row - ends < 0 ? 0 : row - ends >= count ? count - 1 : row - ends;
        const double r = ends && (row == 0 || row == rows - 1) ? 0 : thick;
        const Spot side = cross(along[i], out[i]);
        for (int k = 0; k < sides; ++k) {
            const double a = 2 * PI * k / sides + left * i / count;
            c->points[row * sides + k] = add(line[i], add(times(out[i], r * cos(a)), times(side, r * sin(a))));
            c->inks[row * sides + k] = ink;
        }
    }
    skin(c, rows, sides, true, closed);
}

static void ring(Cloth *c, Pose pose, double radius, double thick, int count, int sides, Spot ink)
{
    Spot line[160];
    for (int i = 0; i < count; ++i) line[i] = put(pose, spot(radius * cos(2 * PI * i / count), radius * sin(2 * PI * i / count), 0));
    tube(c, line, count, true, thick * pose.size, sides, ink);
}

/* A trefoil knot with one colour per ring: copper, amber, sand and verdigris in a loop. */
static void knot(Cloth *c)
{
    enum { RINGS = 132, SIDES = 10, AT_ONCE = 66 };
    const Spot run[4] = {COPPER, AMBER, SAND, VERDIGRIS};
    const size_t first = c->vertices + 1;
    for (int i = 0; i < RINGS; ++i) {
        const double t = 2 * PI * i / RINGS;
        const Spot p = spot(sin(t) + 2 * sin(2 * t), cos(t) - 2 * cos(2 * t), -sin(3 * t));
        const Spot along = unit(spot(cos(t) + 4 * cos(2 * t), -sin(t) + 4 * sin(2 * t), -3 * cos(3 * t)));
        const Spot pull = spot(-sin(t) - 8 * sin(2 * t), -cos(t) + 8 * cos(2 * t), 9 * sin(3 * t));
        const Spot in = unit(less(pull, times(along, dot(pull, along)))), side = cross(along, in);
        const double radius = 0.34 + 0.07 * sin(3 * t + 0.8), u = 4.0 * i / RINGS;
        const Spot ink = blend(run[(int)u % 4], run[((int)u + 1) % 4], smooth(u - floor(u)));
        for (int k = 0; k < SIDES; ++k) {
            const double a = 2 * PI * k / SIDES;
            pin(c, add(p, add(times(in, radius * cos(a)), times(side, radius * sin(a)))), ink);
        }
    }
    for (int i = 0; i < RINGS; ++i)
        for (int k = 0; k < SIDES; ++k) {
            const size_t next = (size_t)((i + 1) % RINGS * SIDES), here = (size_t)(i * SIDES), beside = (size_t)((k + 1) % SIDES);
            sew(c, "f %zu %zu %zu %zu\n", first + here + (size_t)k, first + next + (size_t)k, first + next + beside, first + here + beside);
            ++c->faces;
        }
}

/* The brim of a hat dips in front and behind and curls up at the sides. */
static Spot brim(Spot p)
{
    const double out = clamp((hypot(p.x, p.z) - 0.95) / 0.75, 0, 1);
    return put((Pose){.turn = {10, 0, -13}, .size = 1}, spot(p.x * (1 + 0.04 * out), p.y + out * (0.42 * p.x * p.x / 2.9 - 0.12), p.z * (1 + 0.08 * out)));
}

static void top_hat(Cloth *c)
{
    const Spot felt = PLUM, lining = times(AMBER, 0.75);
    lathe(c, HERE, (Turning[]){{0, 1.66, felt}, {0.60, 1.67, felt}, {0.98, 1.64, felt}, {1.04, 1.58, felt}, {0.98, 1.10, felt}, {0.92, 0.50, felt}, {0.92, 0.50, AMBER},
                               {0.945, 0.48, AMBER}, {0.945, 0.12, AMBER}, {0.93, 0.10, AMBER}, {0.93, 0.10, felt}, {0.97, 0.03, felt}, {1.30, 0.00, felt}, {1.62, 0.03, felt},
                               {1.69, 0.08, felt}, {1.64, -0.01, felt}, {1.30, -0.05, felt}, {0.90, -0.05, felt}, {0.90, -0.05, lining}, {0.88, 1.50, lining}, {0, 1.52, lining}}, 21, 32, brim);
}

static void pocket_watch(Cloth *c)
{
    const Pose facing = {.turn = {90, 0, 0}, .size = 1};
    lathe(c, facing, (Turning[]){{0, -0.17, GOLD}, {0.70, -0.16, GOLD}, {0.98, -0.07, GOLD}, {1.06, 0.02, GOLD}, {1.02, 0.12, GOLD}, {0.93, 0.15, GOLD}, {0.91, 0.11, GOLD},
                                 {0.91, 0.11, CREAM}, {0.45, 0.11, CREAM}, {0, 0.11, CREAM}}, 10, 36, NULL);
    for (int hour = 0; hour < 12; ++hour) {
        const double a = radians(30 * hour), length = hour % 3 ? 0.045 : 0.085;
        block(c, (Pose){.at = {0.78 * sin(a), 0.78 * cos(a), 0.13}, .turn = {0, 0, -30 * hour}, .size = 1}, spot(hour % 3 ? 0.016 : 0.03, length, 0.015), hour % 3 ? PLUM : COPPER);
    }
    /* Twenty past eight. */
    const double hands[2][3] = {{250, 0.40, 0.040}, {120, 0.62, 0.028}};
    for (int i = 0; i < 2; ++i) {
        const double a = radians(hands[i][0]), half = hands[i][1] / 2;
        block(c, (Pose){.at = {half * sin(a), half * cos(a), 0.15 + 0.02 * i}, .turn = {0, 0, -hands[i][0]}, .size = 1}, spot(hands[i][2], half + 0.05, 0.012), TEAL);
    }
    ball(c, spot(0, 0, 0.17), spot(0.07, 0.07, 0.04), 4, 10, COPPER);
    lathe(c, HERE, (Turning[]){{0.07, 1.00, GOLD}, {0.07, 1.10, GOLD}, {0.14, 1.12, AMBER}, {0.15, 1.22, AMBER}, {0.10, 1.28, AMBER}, {0, 1.29, AMBER}}, 6, 12, NULL);
    ring(c, (Pose){.at = {0, 1.40, 0}, .size = 1}, 0.21, 0.035, 18, 6, GOLD);
    for (int i = 0; i < 11; ++i) {                      /* the chain, whose links lie flat and stand by turns */
        const double u = i / 10.0, a = 0.35 + 2.3 * u;
        ring(c, (Pose){.at = {0.78 - 0.72 * cos(a) - 0.12, 1.52 + 0.42 * sin(a) - 0.9 * u * u, -0.25 * u}, .turn = {i % 2 ? 90 : 0, 0, 60 - 130 * u}, .size = 1}, 0.095, 0.026, 10, 5, i % 2 ? AMBER : GOLD);
    }
}

/* The outline of one lens, for the eye on side -1 or 1, as far out as `scale`. */
static Spot lens(double a, double side, double scale)
{
    const double u = cos(a), v = sin(a);
    const double x = 0.60 * (u < 0 ? -1 : 1) * pow(fabs(u), 0.80), y = 0.43 * (v < 0 ? -1 : 1) * pow(fabs(v), 0.85);
    const double out = (x / 0.60 + 1) / 2, lift = 0.24 * out * out * (v > 0 ? 1 : 0.45);
    const double px = 0.74 + x * scale;
    return spot(side * px, (y + lift) * scale, 0.10 - 0.16 * px * px);
}

static void sunglasses(Cloth *c)
{
    enum { ROUND = 30, DEEP = 5 };
    for (int side = -1; side <= 1; side += 2) {
        Spot line[ROUND];
        for (int i = 0; i < ROUND; ++i) line[i] = lens(2 * PI * i / ROUND, side, 1);
        tube(c, line, ROUND, true, 0.065, 7, ROSE);
        for (int row = 0; row < DEEP; ++row)
            for (int i = 0; i < ROUND; ++i) {
                const Spot p = lens(2 * PI * i / ROUND, side, (double)row / (DEEP - 1));
                c->points[row * ROUND + i] = add(p, spot(0, 0, 0.05 * (1 - row / (DEEP - 1.0))));
                c->inks[row * ROUND + i] = blend(times(AMBER, 0.95), TEAL, smooth((p.y + 0.40) / 0.85));
            }
        skin(c, DEEP, ROUND, true, false);
        const Spot arm[9] = {{1.36, 0.36, -0.20}, {1.43, 0.37, -0.28}, {1.46, 0.36, -0.50}, {1.45, 0.34, -1.00}, {1.42, 0.32, -1.50}, {1.39, 0.27, -1.85}, {1.36, 0.12, -2.08}, {1.34, -0.08, -2.22}, {1.33, -0.24, -2.28}};
        Spot bent[9];
        for (int i = 0; i < 9; ++i) bent[i] = spot(side * arm[i].x, arm[i].y, arm[i].z);
        tube(c, bent, 9, false, 0.055, 7, ROSE);
        ball(c, spot(side * 1.30, 0.36, -0.10), spot(0.05, 0.05, 0.05), 4, 8, GOLD);
    }
    tube(c, (Spot[]){{-0.20, 0.13, 0.10}, {-0.10, 0.20, 0.13}, {0, 0.22, 0.14}, {0.10, 0.20, 0.13}, {0.20, 0.13, 0.10}}, 5, false, 0.05, 7, GOLD);
}

/* Where a shoe is at `u`, from the toe at 0 to the back of the heel at 1: its sole, half its width and how high it stands. */
typedef struct Last { double z, sole, wide, high; } Last;
static Last last_at(double u)
{
    const double toe = sqrt(clamp(u / 0.16, 0, 1)), back = sqrt(clamp((1 - u) / 0.10, 0, 1));
    const double wide = 0.44 - 0.20 * smooth((u - 0.30) / 0.35) + 0.05 * smooth((u - 0.65) / 0.25);
    return (Last){.z = 1.45 - 2.75 * u, .sole = 0.06 + 1.16 * smooth((u - 0.26) / 0.56), .wide = wide * toe * back,
                  .high = 0.10 + 0.32 * toe - 0.10 * smooth((u - 0.2) / 0.2) + 0.34 * smooth((u - 0.6) / 0.35)};
}

static void shoe(Cloth *c)
{
    /* Inside and outside share their rows, so the lining stays within the leather. It begins where the shoe opens. */
    enum { LONG = 30, UP = 8, ACROSS = 5, OPENS = 8, HEEL = 29 };
    for (int lining = 0; lining < 2; ++lining)
        for (int side = -1; side <= 1; side += 2) {
            const int first = lining ? OPENS : 0, rows = (lining ? HEEL : LONG) - first;
            for (int row = 0; row < rows; ++row) {
                const double u = (double)(first + row) / (LONG - 1);
                const Last at = last_at(u);
                const double top = PI / 2 * (1 - 0.36 * smooth((u - 0.27) / 0.06));     /* closed over the toes, and open behind them */
                for (int k = 0; k < UP; ++k) {
                    const double a = (lining ? 0.95 : 1) * top * k / (UP - 1), in = lining ? 0.90 : 1;
                    c->points[row * UP + k] = spot(side * at.wide * in * pow(clamp(cos(a), 0, 1), 0.55), at.sole + (lining ? 0.02 : 0) + at.high * in * sin(a), at.z);
                    c->inks[row * UP + k] = lining ? SAND : ROSE;
                }
            }
            skin(c, rows, UP, false, false);
        }
    for (int under = 0; under < 2; ++under) {
        const int first = under ? 0 : 2, rows = (under ? LONG : HEEL) - first;
        for (int row = 0; row < rows; ++row) {
            const Last at = last_at((double)(first + row) / (LONG - 1));
            for (int k = 0; k < ACROSS; ++k) {
                c->points[row * ACROSS + k] = spot(at.wide * (2.0 * k / (ACROSS - 1) - 1) * (under ? 1.03 : 0.97), at.sole + (under ? -0.04 : 0.03), at.z);
                c->inks[row * ACROSS + k] = under ? GOLD : SAND;
            }
        }
        skin(c, rows, ACROSS, false, false);
    }
    enum { DOWN = 9, ROUND = 10 };
    for (int row = 0; row < DOWN; ++row) {
        const double v = (double)row / (DOWN - 1), slim = pow(1 - v, 1.7), r = row == DOWN - 1 ? 0 : 1;
        for (int k = 0; k < ROUND; ++k) {
            const double a = 2 * PI * k / ROUND, y = 1.19 * (1 - clamp(v * DOWN / (DOWN - 1.0), 0, 1));
            c->points[row * ROUND + k] = spot(r * (0.055 + 0.19 * slim) * sin(a), y - (row ? 0 : 0.02), -1.03 - 0.10 * (1 - slim) + r * (0.055 + 0.20 * slim) * cos(a));
            c->inks[row * ROUND + k] = row >= DOWN - 3 ? GOLD : ROSE;
        }
    }
    skin(c, DOWN, ROUND, true, false);
}

static void diamond_ring(Cloth *c)
{
    ring(c, (Pose){.at = {0, -0.55, 0}, .size = 1}, 0.92, 0.13, 44, 10, GOLD);
    const double up = 0.98;
    Spot table[8], edge[8];
    for (int i = 0; i < 8; ++i) {
        const double a = radians(45 * i), b = radians(45 * i + 22.5);
        table[i] = spot(0.36 * sin(a), up + 0.22, 0.36 * cos(a));
        edge[i] = spot(0.66 * sin(b), up, 0.66 * cos(b));
    }
    const Spot point = spot(0, up - 0.52, 0), top = spot(0, up + 0.22, 0);
    for (int i = 0; i < 8; ++i) {
        const int next = (i + 1) % 8, before = (i + 7) % 8;
        const double gleam = i % 2 ? 1.0 : 0.78;
        facet(c, top, table[i], table[next], top, blend(ICE, CREAM, 0.5));
        facet(c, table[i], edge[i], table[next], table[i], times(ICE, gleam));
        facet(c, table[i], edge[before], edge[i], table[i], blend(VERDIGRIS, ICE, i % 2 ? 0.35 : 0.8));
        facet(c, edge[i], point, edge[next], edge[i], blend(times(TEAL, 1.3), ICE, i % 2 ? 0.25 : 0.65));
    }
    for (int i = 0; i < 4; ++i) {
        const double a = radians(90 * i + 45);
        const Spot way = spot(sin(a), 0, cos(a));
        tube(c, (Spot[]){add(times(way, 0.10), spot(0, 0.34, 0)), add(times(way, 0.40), spot(0, 0.66, 0)), add(times(way, 0.63), spot(0, up, 0)), add(times(way, 0.58), spot(0, up + 0.09, 0))}, 4, false, 0.042, 6, GOLD);
    }
}

static Spot around_a_neck(double a)
{
    const double low = (1 - cos(a)) / 2;                /* 0 behind the neck, 1 at the pendant */
    return spot(1.16 * sin(a) * (1 - 0.22 * low), 0.95 - 2.05 * pow(low, 0.85), -0.55 + 0.95 * smooth(low * 1.6));
}

static void pearls(Cloth *c)
{
    enum { PEARLS = 35, FINE = 2000 };
    double whole = 0;
    for (int i = 0; i < FINE; ++i) { const Spot d = less(around_a_neck(2 * PI * (i + 1) / FINE), around_a_neck(2 * PI * i / FINE)); whole += sqrt(dot(d, d)); }
    double gone = 0;
    for (int i = 0, n = 0; i < FINE && n < PEARLS; ++i) {       /* the same distance from each to the next */
        const Spot p = around_a_neck(2 * PI * i / FINE), d = less(around_a_neck(2 * PI * (i + 1) / FINE), p);
        if (gone >= whole * n / PEARLS) {
            const double r = whole / PEARLS * (n ? 0.49 : 0.42);
            ball(c, p, spot(r, r, r), 6, 9, n ? blend(CREAM, n % 2 ? SAND : ICE, 0.18) : GOLD);
            ++n;
        }
        gone += sqrt(dot(d, d));
    }
    const Spot lowest = around_a_neck(PI);
    ball(c, add(lowest, spot(0, -0.36, 0.02)), spot(0.20, 0.25, 0.20), 8, 14, blend(CREAM, AMBER, 0.12));
    ball(c, add(lowest, spot(0, -0.12, 0.02)), spot(0.05, 0.06, 0.05), 4, 8, GOLD);
}

static void umbrella(Cloth *c)
{
    enum { PANELS = 8, WIDE = 6, DEEP = 8 };
    const Pose lean = {.turn = {8, 0, -20}, .size = 1};
    for (int panel = 0; panel < PANELS; ++panel) {
        for (int row = 0; row <= DEEP; ++row)
            for (int k = 0; k <= WIDE; ++k) {
                const double v = (double)row / DEEP, u = (double)k / WIDE, down = radians(76) * v, sag = sin(PI * u) * v * v;
                const double a = 2 * PI * (panel + u) / PANELS, r = 1.62 * sin(down) * (1 - 0.06 * sag);
                c->points[row * (WIDE + 1) + k] = put(lean, spot(r * sin(a), 0.25 + 1.22 * cos(down) + 0.14 * sag, r * cos(a)));
                c->inks[row * (WIDE + 1) + k] = panel % 2 ? CREAM : ROSE;
            }
        skin(c, DEEP + 1, WIDE + 1, false, false);
        const double a = 2 * PI * panel / PANELS, edge = radians(76);
        ball(c, put(lean, spot(1.63 * sin(edge) * sin(a), 0.24 + 1.22 * cos(edge), 1.63 * sin(edge) * cos(a))), spot(0.05, 0.05, 0.05), 4, 6, GOLD);
    }
    Spot stick[16];
    stick[0] = spot(0, 1.72, 0);
    stick[1] = spot(0, 1.40, 0);
    stick[2] = spot(0, 0.20, 0);
    stick[3] = spot(0, -1.20, 0);
    for (int i = 4; i < 16; ++i) { const double a = PI * (i - 3) / 12; stick[i] = spot(0.24 - 0.24 * cos(a), -1.20 - 0.27 * sin(a), 0); }
    for (int i = 0; i < 16; ++i) stick[i] = put(lean, stick[i]);
    tube(c, stick, 4, false, 0.04, 7, AMBER);
    tube(c, stick + 3, 13, false, 0.065, 8, COPPER);
}

static void bow_tie(Cloth *c)
{
    enum { LONG = 12, ROUND = 24 };
    for (int side = -1; side <= 1; side += 2) {
        for (int row = 0; row < LONG; ++row) {
            const double u = clamp(row / (LONG - 2.0), 0, 1), end = row == LONG - 1 ? 0 : 1;
            const double tall = 0.20 + 0.58 * smooth(u * 1.05), deep = (0.15 + 0.12 * sin(PI * u)) * (1 - 0.45 * u);
            for (int k = 0; k < ROUND; ++k) {
                const double a = 2 * PI * k / ROUND, fold = 1 + 0.30 * cos(6 * a) * (1 - smooth(u * 1.2));
                c->points[row * ROUND + k] = spot(side * (0.14 + 1.30 * u), end * tall * sin(a), end * deep * cos(a) * fold);
                c->inks[row * ROUND + k] = blend(TEAL, VERDIGRIS, 0.25 + 0.75 * u);
            }
        }
        skin(c, LONG, ROUND, true, false);
        /* Dots, sewn on in front and behind. */
        for (int i = 0; i < 9; ++i) {
            const double u = 0.36 + 0.25 * (i / 3), tall = 0.20 + 0.58 * smooth(u * 1.05), v = (i % 3 - 1) * 0.58 + (i / 3 % 2 ? 0.24 : 0);
            const double deep = (0.15 + 0.12 * sin(PI * u)) * (1 - 0.45 * u) * sqrt(clamp(1 - v * v, 0, 1));
            for (int face = -1; face <= 1; face += 2)
                ball(c, spot(side * (0.14 + 1.30 * u), tall * v, face * deep), spot(0.062, 0.062, 0.022), 4, 8, CREAM);
        }
    }
    ball(c, spot(0, 0, 0), spot(0.21, 0.27, 0.24), 8, 14, VERDIGRIS);
}

static void cocktail(Cloth *c)
{
    const Spot glass = blend(VERDIGRIS, ICE, 0.45), drink = blend(AMBER, ROSE, 0.35);
    lathe(c, HERE, (Turning[]){{0, -1.42, glass}, {0.60, -1.42, glass}, {0.66, -1.38, glass}, {0.40, -1.32, glass}, {0.10, -1.24, glass}, {0.05, -1.05, glass}, {0.045, -0.25, glass},
                               {0.09, -0.12, glass}, {0.60, 0.42, glass}, {1.12, 0.96, glass}, {1.14, 1.00, CREAM}, {1.10, 1.00, CREAM}, {1.08, 0.95, glass}, {0.90, 0.78, glass}}, 14, 34, NULL);
    lathe(c, HERE, (Turning[]){{0.91, 0.79, drink}, {0.45, 0.80, drink}, {0, 0.80, blend(drink, SAND, 0.35)}}, 3, 34, NULL);
    const Spot low = {-0.30, 0.62, 0.10}, high = {0.98, 1.50, -0.16};
    tube(c, (Spot[]){low, high}, 2, false, 0.026, 6, GOLD);
    ball(c, high, spot(0.07, 0.07, 0.07), 5, 8, GOLD);
    for (int i = 0; i < 2; ++i) {
        const Spot at = blend(low, high, 0.20 + 0.23 * i);
        ball(c, at, spot(0.16, 0.14, 0.14), 7, 12, OLIVE);
        ball(c, add(at, spot(0.11, 0.075, -0.02)), spot(0.06, 0.05, 0.06), 4, 8, ROSE);
    }
    lathe(c, (Pose){.at = {-0.98, 1.05, 0.30}, .turn = {78, 24, 14}, .size = 1}, (Turning[]){{0, 0.045, CREAM}, {0.27, 0.045, GOLD}, {0.27, 0.045, CREAM}, {0.31, 0.04, CREAM}, {0.31, 0.04, AMBER}, {0.36, 0.02, AMBER},
                               {0.36, -0.02, AMBER}, {0.31, -0.04, AMBER}, {0.31, -0.04, CREAM}, {0, -0.045, CREAM}}, 10, 20, NULL);
}

static void mirror_ball(Cloth *c)
{
    enum { ROWS = 13, TILES = 26 };
    const Spot glass = {0.97, 0.98, 1.0};           /* the tiles have no colours of their own: those are the stars' */
    ball(c, spot(0, 0, 0), spot(1.22, 1.22, 1.22), 12, 20, times(PLUM, 0.45));
    for (int row = 0; row < ROWS; ++row) {
        const double high = PI * (row + 0.5) / ROWS;
        const int tiles = (int)(TILES * sin(high) + 0.5) > 4 ? (int)(TILES * sin(high) + 0.5) : 4;
        for (int i = 0; i < tiles; ++i) {
            unsigned mix = (unsigned)(row * 97 + i * 31 + 7) * 2654435761u;
            mix ^= mix >> 15;
            const Spot ink = times(glass, 0.86 + 0.14 * (double)(mix >> 8 & 255) / 255);
            Spot corner[4];
            for (int k = 0; k < 4; ++k) {
                const double down = high + (k >= 2 ? 0.45 : -0.45) * PI / ROWS, a = 2 * PI * (i + (k == 1 || k == 2 ? 0.95 : 0.05)) / tiles;
                corner[k] = times(spot(sin(down) * sin(a), cos(down), sin(down) * cos(a)), 1.26);
            }
            facet(c, corner[0], corner[1], corner[2], corner[3], ink);
        }
    }
    lathe(c, HERE, (Turning[]){{0.22, 1.20, GOLD}, {0.22, 1.32, GOLD}, {0.10, 1.38, GOLD}, {0, 1.38, GOLD}}, 4, 14, NULL);
    ring(c, (Pose){.at = {0, 1.47, 0}, .size = 1}, 0.09, 0.025, 12, 5, GOLD);
    tube(c, (Spot[]){{0, 1.55, 0}, {0, 2.10, 0}}, 2, false, 0.018, 5, SAND);
}

static void paper_fan(Cloth *c)
{
    enum { FOLDS = 26, BANDS = 6 };
    const double reach[BANDS] = {0.78, 1.15, 1.66, 1.66, 1.78, 1.88};
    const Spot inks[BANDS] = {blend(PLUM, ROSE, 0.35), ROSE, blend(ROSE, AMBER, 0.75), GOLD, GOLD, GOLD};
    for (int row = 0; row < BANDS; ++row)
        for (int k = 0; k <= FOLDS; ++k) {
            const double a = radians(-76 + 152.0 * k / FOLDS), r = reach[row];
            c->points[row * (FOLDS + 1) + k] = spot(r * sin(a), r * cos(a) - 0.85, (k % 2 ? 0.05 : -0.05) * r);
            c->inks[row * (FOLDS + 1) + k] = inks[row];
        }
    skin(c, BANDS, FOLDS + 1, false, false);
    for (int k = 0; k <= FOLDS; k += 2) {               /* the sticks, of which the outer two are the stronger ones */
        const bool guard = k == 0 || k == FOLDS;
        const double turn = -76 + 152.0 * k / FOLDS, half = (guard ? 1.90 : 0.95) / 2, a = radians(turn);
        block(c, (Pose){.at = {half * sin(a), half * cos(a) - 0.85, guard ? 0 : -0.03}, .turn = {0, 0, -turn}, .size = 1}, spot(guard ? 0.045 : 0.026, half, guard ? 0.05 : 0.012), guard ? COPPER : AMBER);
    }
    ball(c, spot(0, -0.85, 0), spot(0.09, 0.09, 0.11), 6, 10, GOLD);
    tube(c, (Spot[]){{0, -0.93, 0}, {0.03, -1.10, 0.02}, {-0.02, -1.28, 0}, {0.02, -1.45, 0}}, 4, false, 0.03, 6, VERDIGRIS);
    lathe(c, (Pose){.at = {0.02, -1.45, 0}, .size = 1}, (Turning[]){{0, 0.04, GOLD}, {0.06, 0, GOLD}, {0.06, -0.06, VERDIGRIS}, {0.11, -0.34, VERDIGRIS}, {0, -0.32, VERDIGRIS}}, 5, 10, NULL);
}

/* Who is in the show, why each of them is late, and the side from which it likes to be seen. One that is flat does not
 * turn its back: it swings from side to side. `near` brings the camera closer to one that fills little of its box. One of
 * glass reflects the stars. */
typedef struct Model { const char *name, *late; void (*make)(Cloth *); double azimuth, elevation, near; bool swings, glass; } Model;
static const Model lineup[] = {
    {"trefoil knot", "on time, to everybody's surprise", knot, 0.60, 0.35, 1.00, false, false},
    {"top hat", "held up by a rabbit", top_hat, 0.45, 0.26, 0.80, false, false},
    {"sunglasses", "could not find the door", sunglasses, 0.25, 0.20, 0.88, true, false},
    {"pocket watch", "thought that it was early", pocket_watch, 0.35, 0.16, 0.94, true, false},
    {"red shoe", "the other one is still on the stairs", shoe, 1.05, 0.34, 1.00, false, false},
    {"mirror ball", "went around one more time", mirror_ball, 0.30, 0.22, 0.86, false, true},
    {"diamond ring", "stopped to say yes", diamond_ring, 0.50, 0.30, 0.94, false, false},
    {"umbrella", "waited for the rain to begin", umbrella, 0.60, 0.12, 0.86, false, false},
    {"bow tie", "took four attempts", bow_tie, 0.20, 0.18, 0.94, true, false},
    {"cocktail", "came by way of the bar", cocktail, 0.35, 0.42, 0.94, false, false},
    {"string of pearls", "had to be untangled", pearls, 0.30, 0.20, 0.94, true, false},
    {"paper fan", "unfolded at the last minute", paper_fan, 0.30, 0.16, 0.88, true, false},
};
enum { LINEUP = sizeof lineup / sizeof *lineup };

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
static void measure_obj(const char *text, Figure *o)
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
static char *mesh_command(const char *id, const char *obj)
{
    const size_t length = strlen(obj);
    const size_t room = length * 6 + strlen(id) + 96;
    char *json = malloc(room);
    if (!json) return NULL;
    size_t at = (size_t)snprintf(json, room, "{\"op\":\"mesh\",\"id\":\"%s\",\"obj\":\"", id);
    for (size_t i = 0; i < length; ++i) {
        const unsigned char c = (unsigned char)obj[i];
        if (c == '"' || c == '\\') { json[at++] = '\\'; json[at++] = (char)c; }
        else if (c == '\n') { json[at++] = '\\'; json[at++] = 'n'; }
        else if (c < 0x20) at += (size_t)snprintf(json + at, room - at, "\\u%04x", c);
        else json[at++] = (char)c;
    }
    strcpy(json + at, "\"}");
    return json;
}

static bool send_mesh(Exhibit *exhibit, const char *id, const char *obj)
{
    char *json = mesh_command(id, obj);
    if (!json) return false;
    const bool ok = argand_scene_command(exhibit->scene, (ArgandByteView){json, strlen(json)}) == ARGAND_RESULT_OK;
    free(json);
    return ok;
}

static const char *path_end(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

/* The user's own model, where ARGAND_OBJ names a file that parses. */
static bool load_own(Exhibit *exhibit, Show *o)
{
    const char *path = argand_kit_setting("OBJ");
    if (!path || !*path) return false;
    char why[140] = "";
    char *text = read_file(path, why, sizeof why);
    Figure own = {.mesh = "orrery-mesh", .late = "came with you", .azimuth = 0.6, .elevation = 0.35, .near = 1};
    if (text) {
        measure_obj(text, &own);
        if (own.vertices && own.faces && send_mesh(exhibit, own.mesh, text)) {
            snprintf(own.name, sizeof own.name, "%s", path_end(path));
            o->figures[0] = own;
            free(text);
            return true;
        }
        if (!own.vertices || !own.faces) snprintf(why, sizeof why, "%s has no %s", path_end(path), own.vertices ? "faces" : "vertices");
        else snprintf(why, sizeof why, "%s", argand_scene_error(exhibit->scene));
        free(text);
    }
    snprintf(o->note, sizeof o->note, "ARGAND_OBJ: %s", why);
    return false;
}

/* Make the next of our models. The first one of all is called orrery-mesh, the name that the document knows; the others
 * have their own, with a hyphen for a space: "top-hat". */
static bool make_figure(Exhibit *exhibit, Show *o)
{
    const Model *model = &lineup[o->made];
    const int at = o->own + o->made;
    Figure *f = &o->figures[at];
    *f = (Figure){.late = model->late, .azimuth = model->azimuth, .elevation = model->elevation, .near = model->near, .swings = model->swings, .glass = model->glass};
    snprintf(f->name, sizeof f->name, "%s", model->name);
    snprintf(f->mesh, sizeof f->mesh, "%s", at ? model->name : "orrery-mesh");
    for (char *c = f->mesh; *c; ++c) if (*c == ' ') *c = '-';
    Cloth *cloth = calloc(1, sizeof *cloth);
    bool ok = cloth != NULL;
    if (ok) model->make(cloth);
    ok = ok && !cloth->torn && send_mesh(exhibit, f->mesh, cloth->text);
    if (ok) measure_obj(cloth->text, f);
    if (cloth) free(cloth->text);
    free(cloth);
    ++o->made;
    return ok;
}

/* How clear the mirror is from the start: clear, unless ARGAND_MIRROR says soft or off. */
static int mirror_setting(void)
{
    static const char *const names[MIRROR_COUNT] = {"clear", "soft", "off"};
    const char *said = argand_kit_setting("MIRROR");
    for (int i = 0; said && i < MIRROR_COUNT; ++i) if (!strcmp(said, names[i])) return i;
    return MIRROR_CLEAR;
}

static void fail(Exhibit *exhibit, const char *what)
{
    exhibit->failed = true;
    snprintf(exhibit->error, sizeof exhibit->error, "orrery: %s", what);
}

/* ---- entrances ----------------------------------------------------------------- */

static const Figure *shown(const Show *o) { return &o->figures[o->on]; }

/* How far the model has turned by itself. One that is flat swings, and never shows its back. */
static double turned(const Show *o) { return shown(o)->swings ? 0.65 * sin(o->phase) : o->phase; }

/* Put a model on the floor, seen as it likes to be. */
static void take_the_floor(Show *o, int who)
{
    o->on = who;
    o->phase = 0;
    o->az = o->az_target = shown(o)->azimuth;
    o->el = o->el_target = shown(o)->elevation;
    o->zoom = o->zoom_target = HOME_ZOOM;
}

static void ask(Show *o, int step)
{
    const int from = o->asked >= 0 ? o->asked : o->floor == HERE_NOW || o->floor == ARRIVING ? o->on : o->next;
    o->asked = (from + step + o->count) % o->count;
}

/* Move the entrance on, and say how far away the model is: 0 in its place, 1 out of sight. Each part begins when the one
 * before it was due to end, so a clock that jumps ahead finds the model where it would have been. */
static double entrance(Show *o, ArgandTimeUs now, bool still)
{
    if (now < o->since || (o->again && o->floor == HERE_NOW)) o->since = now;
    o->again = false;
    if (o->asked >= 0) {
        if (still) { take_the_floor(o, o->asked); o->floor = HERE_NOW; o->since = now; }
        else if (o->floor == HERE_NOW || o->floor == ARRIVING) { o->floor = LEAVING; o->since = now; }
        o->next = o->asked;
        o->asked = -1;
    }
    for (ArgandTimeUs due; o->floor != HERE_NOW; o->since += due) {
        due = o->floor == LEAVING ? LEAVE_US : o->floor == AWAITED ? WAIT_US : ARRIVE_US;
        if (now - o->since < due || (o->floor == AWAITED && o->next >= o->own + o->made)) break;
        if (o->floor == AWAITED) take_the_floor(o, o->next);
        o->floor = o->floor == LEAVING ? AWAITED : o->floor == AWAITED ? ARRIVING : HERE_NOW;
    }
    if (!o->used && !still && o->spin && !o->own && o->floor == HERE_NOW && now - o->since >= STAY_US) ask(o, 1);
    const double spent = (double)(now - o->since);
    switch (o->floor) {
    case LEAVING: return pow(clamp(spent / LEAVE_US, 0, 1), 2.2);
    case AWAITED: return 1;
    case ARRIVING: return pow(1 - clamp(spent / ARRIVE_US, 0, 1), 2.6);
    default: return 0;
    }
}

/* ---- input --------------------------------------------------------------- */

static void reset(Show *o)
{
    /* Come home by the short way round, keeping what the orbit has added. */
    const double home = shown(o)->azimuth;
    o->az += turned(o);
    o->phase = 0;
    o->az_target = home + 2.0 * PI * floor((o->az - home) / (2.0 * PI) + 0.5);
    o->el_target = shown(o)->elevation;
    o->zoom_target = HOME_ZOOM;
    o->spin = !argand_kit_app_reduced();
    o->style = STYLE_SOLID;
    o->mirror = o->own_mirror;
    o->again = true;
}

static void zoom_by(Show *o, double factor) { o->zoom_target = clamp(o->zoom_target * factor, ZOOM_MIN, ZOOM_MAX); }

static bool on_key(Show *o, uint32_t key)
{
    switch (key) {
    case ARGAND_KEY_LEFT: case 'h': o->az_target -= 0.22; return true;
    case ARGAND_KEY_RIGHT: case 'l': o->az_target += 0.22; return true;
    case ARGAND_KEY_UP: case 'k': o->el_target = clamp(o->el_target + 0.14, -1.4, 1.4); return true;
    case ARGAND_KEY_DOWN: case 'j': o->el_target = clamp(o->el_target - 0.14, -1.4, 1.4); return true;
    case '+': case '=': zoom_by(o, 0.88); return true;
    case '-': case '_': zoom_by(o, 1.0 / 0.88); return true;
    case ' ': o->spin = !o->spin; return true;
    case 'n': case '.': case ARGAND_KEY_ENTER: ask(o, 1); return true;     /* Enter is what a press is */
    case 'p': case ',': ask(o, -1); return true;
    case 'r': reset(o); return true;
    case '1': o->style = STYLE_SOLID; return true;
    case '2': o->style = STYLE_WIRE; return true;
    case '3': o->style = STYLE_POINTS; return true;
    case 'm': o->mirror = (o->mirror + 1) % MIRROR_COUNT; return true;
    default: return false;
    }
}

static ArgandResult on_event(void *context, ArgandEventContext *at, const ArgandEvent *event, ArgandEventReply *reply)
{
    Show *o = context;
    ArgandCellPoint point;
    switch (event->kind) {
    case ARGAND_EVENT_KEY:
        if (event->data.key.state == ARGAND_KEY_RELEASE || (event->data.key.modifiers & (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT))) break;
        if (on_key(o, event->data.key.key)) {
            reply->consume = true;
            o->used = event->data.key.key != 'r';        /* after a reset the show goes on */
        }
        break;
    case ARGAND_EVENT_POINTER_DOWN:
        if (!argand_event_local_position(at, &point)) break;
        o->dragging = o->tapped = o->used = true;
        o->last = point;
        reply->capture = ARGAND_CAPTURE_TAKE;
        reply->consume = true;
        break;
    case ARGAND_EVENT_POINTER_MOVE:
        if (!o->dragging || !argand_event_local_position(at, &point)) break;
        if (point.x != o->last.x || point.y != o->last.y) o->tapped = false;
        /* A cell is twice as tall as wide, so a row turns the model further. */
        o->az_target -= (point.x - o->last.x) * 0.045;
        o->el_target = clamp(o->el_target + (point.y - o->last.y) * 0.09, -1.4, 1.4);
        o->last = point;
        reply->consume = true;
        break;
    case ARGAND_EVENT_POINTER_UP:
        if (o->dragging && o->tapped) ask(o, 1);         /* a press without a drag asks for the next one */
        /* fall through */
    case ARGAND_EVENT_POINTER_CANCEL:
        o->dragging = o->tapped = false;
        reply->capture = ARGAND_CAPTURE_RELEASE;
        reply->consume = true;
        break;
    case ARGAND_EVENT_WHEEL:
        o->used = true;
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
    Show *o = user;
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
    Show *o = calloc(1, sizeof *o);
    if (!o) { fail(exhibit, "out of memory"); return; }
    exhibit->data = o;
    o->spin = true;
    o->asked = o->told = -1;
    o->mirror = o->own_mirror = mirror_setting();
    const ArgandSceneCallback callbacks[] = {
        {.name = "orrery-input", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))input_provider,
         .user = o, .signature = "panel-content", .help = "Keys, drag and wheel of Fashionably Late."},
        {.name = "orrery-stars", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_stars,
         .signature = "backdrop-stars", .help = "Warm, breathing stars for the stock lattice."},
    };
    ArgandResult registered = ARGAND_RESULT_OK;
    for (size_t i = 0; registered == ARGAND_RESULT_OK && i < sizeof callbacks / sizeof *callbacks; ++i)
        registered = argand_scene_register_callback(exhibit->scene, &callbacks[i]);
    if (registered != ARGAND_RESULT_OK) { fail(exhibit, argand_scene_error(exhibit->scene)); return; }
    o->own = load_own(exhibit, o);
    const char *mirror = argand_kit_setting("MIRROR");
    if (mirror && !o->mirror && strcmp(mirror, "clear") && !o->note[0]) snprintf(o->note, sizeof o->note, "ARGAND_MIRROR is clear, soft or off");
    o->count = o->own + LINEUP;
    if (!o->own && !make_figure(exhibit, o)) { fail(exhibit, "no model"); return; }
    take_the_floor(o, 0);
    o->floor = AWAITED;                          /* the first one is late as well */
}

static void close(Exhibit *exhibit)
{
    free(exhibit->data);
    exhibit->data = NULL;
}

/* The distance at which the model-view's own fit would frame the bounds,
 * which the zoom multiplies. Mirrors the view's fit for its aspect. */
static double fit_distance(const Show *o, ArgandCellSize size)
{
    const double aspect = size.rows ? (double)size.columns * 2.0 / ((double)size.rows * 4.0) : 1.0;
    const double narrow = aspect < 1.0 ? aspect : 1.0;
    /* Closer only where there is room beside the model: a narrow window needs the whole of the distance. */
    const double near = 1 - (1 - shown(o)->near) * clamp((aspect - 1.0) / 0.5, 0, 1);
    return shown(o)->radius * near / sin(atan(tan(FIELD / 2.0) * narrow)) * 1.04;
}

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    Show *o = exhibit->data;
    if (!o) return;
    const bool still = argand_kit_app_reduced();
    if (!o->sent_any && still) { o->spin = false; o->floor = HERE_NOW; }        /* less motion is asked for: the model stands until it is turned */
    if (!o->sent_any && now > STAY_US) o->since = now;          /* the scene was running before this did */
    /* The others are made one to a frame while the first is on its way. */
    if (o->made < LINEUP && !make_figure(exhibit, o)) { fail(exhibit, argand_scene_error(exhibit->scene)); return; }
    const double dt = o->last_frame ? clamp((double)(now - o->last_frame) / 1e6, 0.001, 1.0) : 0.016;
    o->last_frame = now;

    const double away = entrance(o, now, still);
    if (o->spin && !o->dragging) o->phase += 0.52 * dt;
    /* Ease toward what the user asked for. */
    const double k = 1.0 - exp(-dt * 7.0);
    o->az += (o->az_target - o->az) * k;
    o->el += (o->el_target - o->el) * k;
    o->zoom += (o->zoom_target - o->zoom) * (1.0 - exp(-dt * 5.0));
    o->breath += ((o->spin ? 1.0 : 0.0) - o->breath) * k;

    const ArgandCellSize size = exhibit->size.columns ? exhibit->size : (ArgandCellSize){120, 36};
    const double azimuth = o->az + turned(o) - (o->floor == LEAVING ? -TWIRL : TWIRL) * away;
    const double elevation = o->el + o->breath * 0.05 * sin((double)now / 1e6 * 0.35);
    const double distance = o->zoom * fit_distance(o, size) * exp(FAR * away);
    const bool easing = fabs(o->az_target - o->az) > 1e-3 || fabs(o->el_target - o->el) > 1e-3 || fabs(o->zoom_target - o->zoom) > 1e-3;
    const bool changed = !o->sent_any || o->on != o->sent_on || o->style != o->sent_style || o->mirror != o->sent_mirror || fabs(azimuth - o->sent_az) > 1e-4 ||
                         fabs(elevation - o->sent_el) > 1e-4 || fabs(distance - o->sent_distance) > 1e-4;
    if (changed && (easing || away > 0 || !o->sent_any || o->on != o->sent_on || o->style != o->sent_style || o->mirror != o->sent_mirror || now - o->last_sent >= argand_kit_app_step(ORBIT_STEP_US))) {
        static const char *const draws[STYLE_COUNT] = {"faces", "wire", "points"};
        static const double clear[MIRROR_COUNT] = {0.94, 0.7, 0};
        /* The stars turn a fifth as far as the camera, which is what depth looks like. */
        const double yaw = (o->az + turned(o)) * 180.0 / PI * 0.2, pitch = -elevation * 180.0 / PI * 0.2;
        exhibit_command(exhibit,
            "[{\"op\":\"model-view\",\"id\":\"model\",\"mesh\":\"%s\",\"azimuth\":%.4f,\"elevation\":%.4f,\"distance\":%.4f,\"draw\":\"%s\",\"mirror\":{\"strength\":%.2f},"
            "\"sample\":{\"mode\":\"shapes\",\"average\":\"linear\"}},"
            "{\"op\":\"backdrop\",\"id\":\"sky\",\"view\":{\"background\":\"#110c0a\",\"camera\":{\"pose\":{\"position\":[0,0,0],\"yaw\":%.3f,\"pitch\":%.3f}},"
            "\"fovDegrees\":70,\"nearDepth\":0.15,\"farDepth\":400,\"raster\":{\"layers\":6,\"keptLayers\":3,\"depthScale\":1024,\"mergeDepth\":2}}}]",
            shown(o)->mesh, azimuth, elevation, distance, draws[o->style], shown(o)->glass ? clear[o->mirror] : 0.0, yaw, pitch);
        o->sent_any = true;
        o->last_sent = now;
        o->sent_az = azimuth;
        o->sent_el = elevation;
        o->sent_distance = distance;
        o->sent_style = o->style;
        o->sent_mirror = o->mirror;
        o->sent_on = o->on;
    }

    /* Its name and its excuse, once it can be seen. */
    const int told = o->floor == HERE_NOW || o->floor == ARRIVING ? o->on : -1;
    if (!o->sent_static || told != o->told) {
        o->sent_static = true;
        o->told = told;
        char name[240] = "", more[400] = "";
        if (told >= 0) {
            json_escape(name, sizeof name, shown(o)->name);
            json_escape(more, sizeof more, o->note[0] && !told ? o->note : shown(o)->late);
        }
        exhibit_command(exhibit, "{\"op\":\"label\",\"id\":\"source\",\"text\":\"%s\\n%s\"}", name, more);
    }
    const int narrow = size.columns < 44 ? 2 : size.columns < 62 ? 1 : 0;
    if (o->narrow != narrow) {
        o->narrow = narrow;
        const int readout = narrow == 2 ? 0 : 18;
        exhibit_command(exhibit, "[{\"op\":\"text-effect\",\"id\":\"title\",\"text\":\"%s\"},"
            "{\"op\":\"box\",\"id\":\"head\",\"items\":[{\"growColumns\":true},{\"columns\":{\"min\":%d,\"max\":%d,\"bounded\":true}}]}]",
            narrow ? "FASHIONABLY LATE" : "F A S H I O N A B L Y   L A T E", readout, readout);
    }

    /* The readouts glide with the camera; ten a second is plenty. */
    if (!o->last_readout || now - o->last_readout >= 100000) {
        o->last_readout = now;
        double yaw = fmod(azimuth * 180.0 / PI, 360.0);
        if (yaw < 0) yaw += 360.0;
        static const char *const names[STYLE_COUNT] = {"solid", "wire", "points"};
        static const char *const mirrors[MIRROR_COUNT] = {"\\nclear", "\\nsoft", "\\noff"};
        const bool glass = shown(o)->glass;
        if (o->named_glass != glass) {
            o->named_glass = glass;
            exhibit_command(exhibit, "{\"op\":\"label\",\"id\":\"readout-names\",\"text\":\"model\\nvertices\\nfaces\\nyaw\\npitch\\nstyle\\norbit%s\"}", glass ? "\\nmirror" : "");
        }
        exhibit_command(exhibit,
            "{\"op\":\"label\",\"id\":\"readout-values\",\"text\":\"%d / %d\\n%zu\\n%zu\\n%.1f\\u00b0\\n%.1f\\u00b0\\n%s\\n%s%s\"}",
            o->on + 1, o->count, shown(o)->vertices, shown(o)->faces, yaw, elevation * 180.0 / PI, names[o->style], o->spin ? "auto" : "hand", glass ? mirrors[o->mirror] : "");
        const int bar = (int)clamp(2.0 + 5.0 * o->zoom, 3.0, 14.0);
        exhibit_command(exhibit,
            "[{\"op\":\"box\",\"id\":\"scale\",\"items\":[{\"columns\":{\"min\":%d,\"max\":%d,\"bounded\":true}},{\"growColumns\":true}]},"
            "{\"op\":\"label\",\"id\":\"scale-name\",\"text\":\"%.2f\\u00d7\"}]",
            bar, bar, o->zoom);
    }
}

const ExhibitSpec exhibit_orrery = {
    .id = "orrery", .title = "FASHIONABLY LATE",
    .line = "Twelve models who know how to make an entrance, a top hat and a mirror ball among them. Turn them around, or bring one of your own.",
    .medium = "mesh \xc2\xb7 model-view (shapes, lit) \xc2\xb7 backdrop (starfield) \xc2\xb7 content (input) \xc2\xb7 text-effect \xc2\xb7 rule",
    .story = ARGAND_KIT_STORY_COPPER, .document = doc_orrery, .open = open, .feed = feed, .close = close, .code = EXHIBIT_SOURCES_orrery,
};
