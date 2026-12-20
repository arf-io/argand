/* kit_colors: the two quiet weights of type can be read on a panel in every palette, in the order they are meant to
 * stand in, and argand_kit_story still has the palette as the SDK has it. */
#include "kit.h"

#include <argand/page_palette.h>

#include <stdio.h>
#include <string.h>

static int failures;

static void expect(bool condition, const char *palette, const char *what, double found)
{
    if (condition) return;
    fprintf(stderr, "%s: %s (%.2f)\n", palette, what, found);
    ++failures;
}

static bool same(ArgandRgba a, ArgandRgba b) { return !memcmp(&a, &b, sizeof a); }

int main(void)
{
    const ArgandRgba black = {0, 0, 0, 255}, white = {255, 255, 255, 255};
    expect(argand_kit_contrast(black, white) > 20.99 && argand_kit_contrast(white, black) < 21.01, "any", "black on white is 21 to 1", argand_kit_contrast(black, white));
    expect(argand_kit_contrast(white, white) == 1.0, "any", "a colour on itself is 1 to 1", argand_kit_contrast(white, white));
    ArgandTimeUs now = 0;
    for (int i = 0; i < ARGAND_KIT_STORY_COUNT; ++i) {
        argand_kit_story_set(i, now);
        argand_kit_story_tick(now);
        now += 2000000;
        argand_kit_story_tick(now);  /* The change from the story before has ended. */
        const ArgandKitStory *s = argand_kit_now();
        const ArgandRgba grounds[] = {s->ink, s->deep, s->raised};
        for (size_t g = 0; g < sizeof grounds / sizeof *grounds; ++g) {
            expect(argand_kit_contrast(s->faint, grounds[g]) >= ARGAND_KIT_FAINT_CONTRAST, s->name, "faint cannot be read on a ground", argand_kit_contrast(s->faint, grounds[g]));
            expect(argand_kit_contrast(s->dim, grounds[g]) >= ARGAND_KIT_DIM_CONTRAST, s->name, "dim cannot be read on a ground", argand_kit_contrast(s->dim, grounds[g]));
        }
        const double faint = argand_kit_contrast(s->faint, s->raised), dim = argand_kit_contrast(s->dim, s->raised), text = argand_kit_contrast(s->text, s->raised),
                     bright = argand_kit_contrast(s->bright, s->raised);
        expect(faint < dim && dim < text && text < bright, s->name, "the four weights of type are not in their order", dim);
        ArgandPagePalette palette;
        const bool got = argand_page_palette_get((size_t)i, &palette) == ARGAND_RESULT_OK;
        const ArgandKitStory *own = argand_kit_story(i);
        expect(got && same(own->faint, palette.roles[ARGAND_PAGE_FAINT]) && same(own->dim, palette.roles[ARGAND_PAGE_DIM]) &&
               same(own->text, palette.roles[ARGAND_PAGE_TEXT]), s->name, "argand_kit_story is not the palette as it is", 0);
    }
    /* Sixteen colours of anybody's own: a page of light paper, one whose type is as dark as its ground, and one that is
     * white under black panels. Each is the story after the cross-fade, and can be read. */
    static const uint32_t own[3][ARGAND_PAGE_ROLES] = {
        {0xf6f1e7, 0xfffaf0, 0xece4d4, 0xcfc4b0, 0xa89c86, 0x7a6f5c, 0x3a342a, 0x14110c, 0x2f5d8a, 0x8a3f6b, 0x2d7a6b, 0x9a5a1e, 0x5a4a9a, 0x2f7d43, 0xa8730a, 0xb3392f},
        {0x101010, 0x121212, 0x161616, 0x181818, 0x1a1a1a, 0x1c1c1c, 0x202020, 0x242424, 0x2f5d8a, 0x8a3f6b, 0x2d7a6b, 0x9a5a1e, 0x5a4a9a, 0x2f7d43, 0xa8730a, 0xb3392f},
        {0xffffff, 0x000000, 0x202020, 0x808080, 0x808080, 0x808080, 0x707070, 0x606060, 0x2f5d8a, 0x8a3f6b, 0x2d7a6b, 0x9a5a1e, 0x5a4a9a, 0x2f7d43, 0xa8730a, 0xb3392f}};
    static const char *const names[] = {"Paper", "Coal", "Torn"};
    for (int i = 0; i < 3; ++i) {
        char title[16];         /* gone before the story is */
        (void)snprintf(title, sizeof title, "%s", names[i]);
        ArgandPagePalette palette = {.title = title};
        for (int r = 0; r < ARGAND_PAGE_ROLES; ++r) palette.roles[r] = (ArgandRgba){(uint8_t)(own[i][r] >> 16), (uint8_t)(own[i][r] >> 8), (uint8_t)own[i][r], 255};
        argand_kit_story_show(&palette, now);
        memset(title, 'x', sizeof title - 1);
        argand_kit_story_tick(now + 300000);
        expect(argand_kit_story_fading() && !same(argand_kit_now()->ink, palette.roles[ARGAND_PAGE_INK]), palette.title, "it came without a cross-fade", 0);
        now += 2000000;
        argand_kit_story_tick(now);
        const ArgandKitStory *s = argand_kit_now();
        expect(!argand_kit_story_fading() && (i == 2 || same(s->ink, palette.roles[ARGAND_PAGE_INK])) && same(s->a, palette.roles[ARGAND_PAGE_A]), s->name, "the story is not the colours shown", 0);
        expect(!strcmp(s->name, names[i]), s->name, "the name is not its own", 0);
        expect(argand_kit_story_index() >= ARGAND_KIT_STORY_COUNT, s->name, "it says it is one of the SDK's", argand_kit_story_index());
        const ArgandRgba grounds[] = {s->ink, s->deep, s->raised};
        for (size_t g = 0; g < sizeof grounds / sizeof *grounds; ++g)
            expect(argand_kit_contrast(s->text, grounds[g]) >= ARGAND_KIT_FAINT_CONTRAST, s->name, "text cannot be read on a ground", argand_kit_contrast(s->text, grounds[g]));
        expect(argand_kit_contrast(s->faint, s->raised) >= ARGAND_KIT_FAINT_CONTRAST, s->name, "faint cannot be read on a panel", argand_kit_contrast(s->faint, s->raised));
        expect(argand_kit_contrast(s->dim, s->raised) >= ARGAND_KIT_DIM_CONTRAST, s->name, "dim cannot be read on a panel", argand_kit_contrast(s->dim, s->raised));
        const ArgandPagePalette page = argand_kit_story_page();
        expect(same(page.roles[ARGAND_PAGE_INK], s->ink) && same(page.roles[ARGAND_PAGE_DIM], s->dim) && same(page.roles[ARGAND_PAGE_BAD], s->bad), s->name, "argand_kit_story_page is another page", 0);
    }
    argand_kit_story_set(2, now);
    argand_kit_story_tick(now += 2000000);
    expect(argand_kit_story_index() == 2 && same(argand_kit_now()->ink, argand_kit_story(2)->ink), argand_kit_now()->name, "a palette of the SDK does not come back after another", argand_kit_story_index());
    /* The hues a palette's clouds take are its own: few where its accents are alike, many where they are far apart, and the
     * desert's run from violet to orange without a green. */
    for (int i = 0; i < ARGAND_KIT_STORY_COUNT; ++i) {
        double first, range;
        argand_kit_hues(argand_kit_story(i), &first, &range);
        expect(first >= -320.0 && first <= 150.0 && range >= 60.0 && range <= 280.0, argand_kit_story(i)->name, "its hues are out of bounds", first);
        if (i == ARGAND_KIT_STORY_DESERT) expect(first > -80.0 && first + range < 80.0, argand_kit_story(i)->name, "the desert's clouds have hues that are not its own", first + range);
    }
    ArgandKitStory alike = *argand_kit_story(0), apart = alike;
    alike.a = alike.b = alike.c = alike.d = alike.e = (ArgandRgba){200, 60, 40, 255};
    apart.a = apart.b = (ArgandRgba){200, 60, 40, 255}; apart.c = apart.d = apart.e = (ArgandRgba){30, 160, 150, 255};
    double first, few, many;
    argand_kit_hues(&alike, &first, &few);
    argand_kit_hues(&apart, &first, &many);
    expect(few == 60.0 && many > few + 60.0, "any", "accents far apart give no more hues than one", many);
    if (!failures) puts("kit colours: every palette can be read");
    return failures != 0;
}
