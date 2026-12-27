/* Argand Gallery: where the work is shown. */
#include "gallery.h"
#include "side.h"

#include <argand/page_palette.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void frame(void *user, ArgandTimeUs now, ArgandCellSize size)
{
    Gallery *gallery = user;
    gallery->now = now;
    gallery->size = size;
    if (!gallery->looked) { gallery->looked = true; hall_looks(gallery, now); }
    argand_kit_story_tick(now);
    argand_kit_sky_update(gallery->sky, now);
    hall_update(gallery, now, size);
    look_sheet_update(gallery->sheet, now, size);
    if (!argand_tree_focus(gallery->tree).tree) (void)argand_tree_set_focus(gallery->tree, gallery->hall);
    (void)argand_tree_invalidate(gallery->tree, gallery->hall, ARGAND_INVALIDATE_PAINT);
}

static const char usage[] =
    "argand-gallery [options]\n"
    "\n"
    "Opens the Gallery: finished pieces on a wall, each running, each to be stepped into.\n"
    "The arrows walk, Enter steps in, Esc steps out, Ctrl+Q leaves.\n"
    "\n"
    "  --exhibit NAME          start at a piece;  --inside  and step into it\n"
    "  --palette NAME          draw everything in one of the page palettes\n"
    "  --log FILE              open the Logbook on a file, a folder, or a log of the system\n";

int main(int argc, char **argv)
{
    static const char *const own[] = {"--exhibit=", "--inside", "--palette=", "--log=", NULL};
    const int left = argand_kit_app_options("argand-gallery", usage, own, argc, argv);
    if (left >= 0) return left;
    for (int i = 1; i + 1 < argc; ++i) {
        size_t k = 0;
        if (!strcmp(argv[i], "--palette") && argand_page_palette_find(argv[i + 1], &k) != ARGAND_RESULT_OK) {
            fprintf(stderr, "argand-gallery: there is no palette %s; there are", argv[i + 1]);
            for (ArgandPagePalette palette; argand_page_palette_get(k, &palette) == ARGAND_RESULT_OK; ++k) fprintf(stderr, " %s", palette.name);
            fputc('\n', stderr);
            return 2;
        }
        if (strcmp(argv[i], "--exhibit")) continue;
        while (k < exhibit_count() && strcmp(exhibit_spec(k)->id, argv[i + 1])) ++k;
        if (k < exhibit_count()) continue;
        fprintf(stderr, "argand-gallery: there is no piece %s; there are", argv[i + 1]);
        for (k = 0; k < exhibit_count(); ++k) fprintf(stderr, " %s", exhibit_spec(k)->id);
        fputc('\n', stderr);
        return 2;
    }
    Gallery gallery = {0};
    gallery.palette = -1;
    /* --log WHAT opens the Logbook on a file, a folder, or a log of the system: journal and kernel, or on macOS log and eslogger. */
    const char *log = NULL;
    for (int i = 1; i + 1 < argc; ++i) if (!strcmp(argv[i], "--log")) log = argv[i + 1];
    if (log) (void)setenv("ARGAND_LOG", log, 1);
    if (argand_tree_create(NULL, &gallery.tree) != ARGAND_RESULT_OK) return 1;
    ArgandNodeId shell;
    if (argand_kit_shell_mount(gallery.tree, &shell) != ARGAND_RESULT_OK) {
        fprintf(stderr, "shell mount failed\n");
        return 1;
    }
    for (size_t i = 0; i < exhibit_count() && i < GALLERY_MAX_EXHIBITS; ++i)
        if (exhibit_open(&gallery.exhibits[gallery.count], exhibit_spec(i)) || gallery.exhibits[gallery.count].failed) ++gallery.count;
    gallery.sky = argand_kit_sky_mount(gallery.tree, shell, NULL);
    if (!gallery.sky) { fprintf(stderr, "sky mount failed\n"); return 1; }
    if (!hall_mount(&gallery, shell)) { fprintf(stderr, "hall mount failed\n"); return 1; }
    (void)argand_tree_set_focus(gallery.tree, gallery.hall);

    /* --palette NAME draws everything in one of the SDK's page palettes. */
    for (int i = 1; i + 1 < argc; ++i)
        if (!strcmp(argv[i], "--palette")) {
            size_t index;
            if (argand_page_palette_find(argv[i + 1], &index) == ARGAND_RESULT_OK) hall_palette(&gallery, (int)index, 0);
        }
    const ArgandKitAppOptions options = {.name = "Argand Gallery", .tree = gallery.tree, .matte = argand_kit_now()->ink,
                                         .frame = frame, .user = &gallery, .size = {160, 48}};
    /* --exhibit ID opens at a piece; --inside steps into it. */
    for (int i = 1; i + 1 < argc; ++i)
        if (!strcmp(argv[i], "--exhibit"))
            for (size_t k = 0; k < gallery.count; ++k)
                if (!strcmp(gallery.exhibits[k].spec->id, argv[i + 1])) {
                    bool inside = false;
                    for (int j = 1; j < argc; ++j) inside |= !strcmp(argv[j], "--inside");
                    hall_goto(&gallery, (int)k, inside, 0);
                }
    if (log)
        for (size_t k = 0; k < gallery.count; ++k)
            if (!strcmp(gallery.exhibits[k].spec->id, "logbook")) hall_goto(&gallery, (int)k, true, 0);
    const int status = argand_kit_app_run(&options, &argc, argv);
    side_close();
    for (size_t i = 0; i < gallery.count; ++i) exhibit_close(&gallery.exhibits[i]);
    if (getenv("ARGAND_KIT_PROFILE")) exhibit_profile();
    argand_tree_destroy(gallery.tree);
    look_sheet_free(gallery.sheet);
    argand_kit_sky_free(gallery.sky);
    return status;
}
