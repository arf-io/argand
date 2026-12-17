/* How full is the disk? Prints one line and leaves: argand_disk [DIRECTORY] */
#define _XOPEN_SOURCE 700
#include <argand/abi.h>
#include <argand/present.h>
#include <argand/scene.h>
#include <stdio.h>
#include <string.h>
#include <sys/statvfs.h>

static ArgandResult print(void *file, ArgandByteView text)
{
    return fwrite(text.data, 1, text.count, file) == text.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

int main(int count, char **words)
{
    struct statvfs disk;
    if (statvfs(count > 1 ? words[1] : ".", &disk)) { perror("argand_disk"); return 1; }
    if (!disk.f_blocks) { fputs("argand_disk: that is not on a disk\n", stderr); return 1; }
    const double size = (double)disk.f_blocks * (double)disk.f_frsize, left = (double)disk.f_bavail * (double)disk.f_frsize;

    /* The screen: a bar that takes the room the two labels leave. */
    char screen[640];
    snprintf(screen, sizeof screen,
        "[{\"op\": \"box\", \"id\": \"line\", \"kind\": \"row\", \"gap\": 2, \"items\": [{}, {\"growColumns\": true}, {}]},"
        " {\"op\": \"label\", \"id\": \"name\", \"parent\": \"line\", \"text\": \"disk\", \"foreground\": \"#ffffff\"},"
        " {\"op\": \"progress\", \"id\": \"bar\", \"parent\": \"line\", \"value\": %.0f, \"maximum\": 1000,"
        "  \"ramp\": {\"kind\": \"eighths-right\"}, \"filled\": {\"foreground\": \"#ffffff\"}},"
        " {\"op\": \"label\", \"id\": \"left\", \"parent\": \"line\", \"foreground\": \"#ffffff\","
        "  \"text\": \"%.1f of %.1f GB left\"}]",
        1000.0 * (1.0 - left / size), left / 1e9, size / 1e9);

    ArgandScene *scene = NULL;
    const ArgandFrame *frame;
    ArgandAnsiPresenter out = {.capabilities = {.utf8 = true, .width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}},
                               .matte = {0, 0, 0, 255}, .write = print, .write_context = stdout};
    ArgandResult result = argand_scene_create(NULL, NULL, &scene);
    if (result == ARGAND_RESULT_OK) result = argand_scene_register_stock(scene);
    if (result == ARGAND_RESULT_OK) result = argand_scene_command(scene, (ArgandByteView){screen, strlen(screen)});
    if (result == ARGAND_RESULT_OK) result = argand_scene_render(scene, (ArgandCellSize){72, 1}, &frame);
    if (result == ARGAND_RESULT_OK) result = argand_ansi_present(&out, frame, NULL, 0);
    if (result != ARGAND_RESULT_OK) fprintf(stderr, "argand_disk: %s\n", argand_result_name((int32_t)result));
    argand_scene_destroy(scene);
    return result != ARGAND_RESULT_OK;
}
