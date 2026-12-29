/* The headings of the page in many windows: each stands whole between the window's sides, and where the window is as narrow
 * as a telephone its letters are tall enough that an F has both its bars and an A its hole. And the rows they take are not
 * taken from the program in five places, which is not there at all in too few of them. */
#include "../page.c"

/* The page paints these two of main.c; nothing is painted here. */
const char FRONT_WORD[] = "ARGAND";
void front_top(Front *front, const ArgandKitInk *ink, int w, int spacing) { (void)front; (void)ink; (void)w; (void)spacing; }

static int failures;

enum { CELLS_WIDE = 24, CELLS_HIGH = 8, FINE = 2, WIDE = CELLS_WIDE * FINE, HIGH = CELLS_HIGH * 2 * FINE };

/* How often the face of a letter is met going down it, at a place between its left side (0) and its right (1). A cell has
 * two points across and four down, as in the finest characters. */
static int faces_down(const char *letter, double cap, double narrow, double place)
{
    static ArgandRgba points[WIDE * HIGH];
    Lettering l = {.lines = 1, .narrow = narrow, .age = 1e3, .pace = 0.5, .still = true};
    snprintf(l.line[0].text, sizeof l.line[0].text, "%s", letter);
    l.line[0].x = 2; l.line[0].base = CELLS_HIGH - 2; l.line[0].cap = cap;
    memset(points, 0, sizeof points);
    for (int i = 0; i < WIDE * HIGH; ++i) points[i].alpha = 255;
    letters_show(&l);
    letters_into(points, WIDE, HIGH, CELLS_WIDE, CELLS_HIGH, false);
    const int x = (int)((2 + letters_span(letter) * cap * 2 * narrow * place) * FINE);
    int met = 0;
    bool on = false;
    for (int y = 0; y < HIGH; ++y) {
        const ArgandRgba *p = &points[y * WIDE + x];
        const bool face = 0.2126 * p->red + 0.7152 * p->green + 0.0722 * p->blue > 96;
        met += face && !on;
        on = face;
    }
    return met;
}

int main(void)
{
    static const int windows[][2] = {{45, 40}, {48, 57}, {49, 52}, {53, 57}, {55, 24}, {60, 40}, {80, 24}, {100, 30}, {144, 62}, {200, 56}, {240, 80}};
    if (!letters_open(front_face, front_face_bytes)) { fputs("the face does not open\n", stderr); return 1; }
    for (size_t k = 0; k < sizeof windows / sizeof *windows; ++k) {
        const int w = windows[k][0], h = windows[k][1];
        for (int i = 0; i < STOPS; ++i) {
            const Stop *stop = &stops[i];
            const Plan p = plan_for(w, h, stop);
            if (stop->kind == STOP_TAPE || !p.lines) continue;
            if (p.narrow < 0.6 - 1e-9 || p.narrow > 1.0) { ++failures; fprintf(stderr, "%d by %d, stop %d: letters %.2f as wide as the face's\n", w, h, i, p.narrow); }
            for (int n = 0; n < p.lines; ++n) {
                const LetterLine *line = &p.line[n];
                const double end = line->x + letters_span(line->text) * line->cap * 2.0 * p.narrow;
                if (line->x < 0 || end > w + 1e-6) { ++failures; fprintf(stderr, "%d by %d, \"%s\": it ends at column %.1f\n", w, h, line->text, end); }
            }
            if (stop->kind == STOP_WHERE) {
                const int down = places_down(p.pw), end = p.py + p.ph;
                printf("%d by %d: %d rows for %d places one under another\n", w, h, p.ph, down);
                if (p.ph < 3 * down) { ++failures; fprintf(stderr, "%d by %d: %d rows, and %d places under another need %d\n", w, h, p.ph, down, 3 * down); }
                bool on = p.px < 0 || p.px + p.pw > w || end > h;                       /* the window, the words, the heading */
                on |= p.px < p.x + p.words_w && p.x < p.px + p.pw && p.py < p.text_y + p.text_rows && p.text_y < end;
                for (int n = 0; n < p.lines; ++n) {
                    const LetterLine *line = &p.line[n];
                    const double to = line->x + letters_span(line->text) * line->cap * 2.0 * p.narrow;
                    on |= p.px < to && line->x < p.px + p.pw && p.py < line->base && line->base - line->cap < end;
                }
                if (on) { ++failures; fprintf(stderr, "%d by %d: the places stand on other things\n", w, h); }
            }
            if (w <= 60 && h >= 40) {
                const double cap = p.line[0].cap;
                const int f = faces_down("F", cap, p.narrow, 0.62), a = faces_down("A", cap, p.narrow, 0.5);
                printf("%d by %d, \"%s\": %.2f rows, %.2f wide, F %d A %d\n", w, h, p.line[0].text, cap, p.narrow, f, a);
                if (f < 2) { ++failures; fprintf(stderr, "%d by %d, \"%s\", %.2f rows: an F has %d of its two bars\n", w, h, p.line[0].text, cap, f); }
                if (a < 2) { ++failures; fprintf(stderr, "%d by %d, \"%s\", %.2f rows: an A has no hole\n", w, h, p.line[0].text, cap); }
            }
        }
    }
    /* The word at the top goes from one side of a telephone to the other, in whole rows and with letters little
     * narrower than the face's: at least six sevenths of the window, at every width from the smallest telephone to a tablet,
     * and never over its sides. */
    for (int w = 45; w < 92; ++w) {
        double narrow;
        const double cap = top_capitals(w, 96, &narrow), across = top_across(w, 96);
        int under;
        const Lettering l = top_lettering(w, 96, 8.0, true, &under);
        if (w == 49 || w == 51 || w == 53 || w == 60) printf("%d columns: the word is %.0f rows tall, %.0f%% of the window, letters %.2f wide\n", w, cap, 100.0 * across / w, narrow);
        const double from = l.line[0].x, to = from + letters_span(FRONT_WORD) * l.line[0].cap * 2.0 * l.narrow;
        if (across < w * 0.86 || cap != floor(cap) || narrow < 0.83 || narrow > 1.0) { ++failures; fprintf(stderr, "%d columns: the word takes %.0f of them, %.2f rows tall and %.2f wide\n", w, across, cap, narrow); }
        if (from < 1.0 - 1e-6 || to > w - 1.0 + 1e-6) { ++failures; fprintf(stderr, "%d columns: the word stands from %.1f to %.1f\n", w, from, to); }
    }
    letters_close();
    printf("headings: %d failures\n", failures);
    return failures != 0;
}
