/* The camera of the page between its stops. It is walked over the whole page in small steps, forwards and back. The sun
 * goes one way in a passage: what turned around, or stood still on its way, looked like a mistake. */
#include "../page.c"

/* The page paints these two of main.c; nothing is painted here. */
const char FRONT_WORD[] = "";
void front_top(Front *front, const ArgandKitInk *ink, int w, int spacing) { (void)front; (void)ink; (void)w; (void)spacing; }

static int failures;
static void check(bool ok, int passage, double part, const char *what)
{
    if (ok) return;
    ++failures;
    fprintf(stderr, "passage %d, %.3f: %s\n", passage, part, what);
}

enum { STEPS = 1000 };
static double place(int passage, double part) { return begins(passage) + stays(passage) + part * passages[passage].windows; }
static View seen_at(double at, int which)
{
    const Where w = where_is(at, false);
    View seen[2];
    views(&w, at, seen);
    return seen[which];
}
/* How high the sun is over the horizon, wherever the camera looks; and its upper edge, which is seen the longest. */
static double over_horizon(const View *v) { return (double)v->shot.sun_y - v->shot.pitch; }
static double seen_over(const View *v) { return over_horizon(v) + v->shot.sun_r; }

int main(void)
{
    int sunsets = 0;
    for (int i = 0; i + 1 < STOPS; ++i)
        for (int which = 0; which < 2; ++which) {
            const View first = seen_at(place(i, 1e-9), which), last = seen_at(place(i, 1 - 1e-9), which);
            const double way = over_horizon(&last) - over_horizon(&first);
            View before = first;
            for (int k = 1; k < STEPS; ++k) {
                const double part = (double)k / STEPS;
                const View now = seen_at(place(i, part), which);
                const double moved = over_horizon(&now) - over_horizon(&before);
                check(way < 0 ? moved < 1e-5 : moved > -1e-5, i, part, "the sun turns around");
                before = now;
            }
        }
    for (int i = 0; i + 1 < STOPS; ++i) {
        if (passages[i].camera != SUNSET) continue;
        ++sunsets;
        const View from = seen_at(place(i, -1e-6), 0), to = seen_at(place(i, 1 + 1e-6), 0);
        View before = from;
        double at_twentieth = from.shot.sun_y;
        for (int k = 0; k <= STEPS; ++k) {
            const double part = (double)k / STEPS;
            const View now = seen_at(place(i, part), 0);
            check(now.shot.sun_y <= before.shot.sun_y + 1e-6f, i, part, "the sun comes up again in the window");
            check(fabs(now.shot.sun_y - before.shot.sun_y) < 0.01 && fabs(now.shot.pitch - before.shot.pitch) < 0.01 &&
                  fabs(now.shot.sun_r - before.shot.sun_r) < 0.01 && fabs(now.shot.sun_x - before.shot.sun_x) < 0.01 &&
                  fabs(now.shot.light - before.shot.light) < 0.01, i, part, "something jumps");
            if (k >= STEPS / 10 && k <= STEPS * 9 / 10 && k % (STEPS / 20) == 0) {
                check(k == STEPS / 10 || at_twentieth - now.shot.sun_y > 0.001, i, part, "the sun stands still");
                at_twentieth = now.shot.sun_y;
            }
            before = now;
        }
        check(seen_over(&to) < seen_over(&from) / 2 && over_horizon(&to) < 0, i, 1, "it is no sunset");
        /* The way back is the same way: every place has one picture, whichever side somebody comes from. */
        for (int k = STEPS; k >= 0; --k) {
            const double at = place(i, (double)k / STEPS);
            const View down = seen_at(at, 0);
            (void)seen_at(at + 0.3, 0);
            const View up = seen_at(at, 0);
            check(!memcmp(&down.shot, &up.shot, sizeof down.shot), i, (double)k / STEPS, "it depends on the way");
            check(k == STEPS || down.shot.sun_y >= before.shot.sun_y - 1e-6f, i, (double)k / STEPS, "the sun goes down on the way back");
            before = down;
        }
        /* And it has set: in the next passage no more of it is seen, and what is seen gets less all the time. */
        before = to;
        for (int k = 1; k <= STEPS && i + 2 < STOPS; ++k) {
            const View now = seen_at(place(i + 1, (double)k / STEPS), 0);
            check(seen_over(&now) < seen_over(&before) + 1e-6, i + 1, (double)k / STEPS, "the sun is up again");
            const View behind = seen_at(place(i + 1, (double)k / STEPS), 1);       /* the picture that comes over this one */
            check(seen_over(&behind) < seen_over(&to) + 1e-6, i + 1, (double)k / STEPS, "the sun is up again");
            before = now;
        }
    }
    check(sunsets == 1, 0, 0, "there is one sunset");
    printf("cameras: %d failures\n", failures);
    return failures != 0;
}
