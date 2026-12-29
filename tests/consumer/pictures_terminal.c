/* A program that shows a picture through the terminal host, for pictures_terminal.py, which is the terminal.
 *   argand_pictures_terminal WAY REPORT [tmux]
 * After a q it goes on until nothing is on its way any more, then writes what every cell should show and ends. */
#include <argand/picture_view.h>
#include <argand/posix_host.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "pictures terminal line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static ArgandTimeUs now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (ArgandTimeUs)t.tv_sec * 1000000 + (ArgandTimeUs)t.tv_nsec / 1000;
}

static bool done;
static ArgandResult key(void *context, const ArgandEvent *event, ArgandByteView text)
{
    (void)context;
    (void)text;
    done = done || (event->kind == ARGAND_EVENT_KEY && event->data.key.key == 'q');
    return ARGAND_RESULT_OK;
}

/* One line for each cell of a picture: where it is, what is beneath, and its pixels. */
static void report(const ArgandFrame *frame, const char *name, ArgandPictureWay way)
{
    FILE *out = fopen(name, "w");
    CHECK(out);
    const ArgandCellSize size = argand_frame_size(frame);
    fprintf(out, "way %d\n", (int)way);
    for (uint32_t y = 0; y < size.rows; ++y)
        for (uint32_t x = 0; x < size.columns; ++x) {
            ArgandPicturePlace place;
            static ArgandRgba tile[4096];
            if (!argand_frame_picture(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &place)) continue;
            const size_t count = (size_t)place.cell.columns * place.cell.rows;
            CHECK(count <= sizeof tile / sizeof *tile);
            const ArgandPictureDraw draw = {.frame = place.frame, .look = place.look, .box = place.box, .cell = place.cell,
                                            .area = {{place.tile.x * (int32_t)place.cell.columns, place.tile.y * (int32_t)place.cell.rows}, place.cell}};
            OK(argand_picture_draw(place.picture, &draw, tile, place.cell.columns, count));
            fprintf(out, "%u %u %u %u %02x%02x%02x%02x ", x, y, place.cell.columns, place.cell.rows, place.ground.red, place.ground.green, place.ground.blue, place.ground.alpha);
            for (size_t i = 0; i < count; ++i) fprintf(out, "%02x%02x%02x%02x", tile[i].red, tile[i].green, tile[i].blue, tile[i].alpha);
            fputc('\n', out);
        }
    CHECK(!fclose(out));
}

int main(int argc, char **argv)
{
    CHECK(argc == 3 || (argc == 4 && !strcmp(argv[3], "tmux")));
    /* A sky with a round sun, clear outside of it below: every way has edges, slopes and a background to get right. */
    enum { WIDTH = 90, HEIGHT = 60 };
    static ArgandRgba pixels[WIDTH * HEIGHT];
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) {
            const int from = (x - 60) * (x - 60) + (y - 24) * (y - 24);
            pixels[y * WIDTH + x] = from < 200 ? (ArgandRgba){255, (uint8_t)(230 - from / 3), 60, 255}
                                  : y > 48     ? (ArgandRgba){0}
                                               : (ArgandRgba){(uint8_t)(20 + y), (uint8_t)(60 + x), (uint8_t)(160 + y), 255};
        }
    ArgandPicture *picture;
    OK(argand_picture_from_pixels(&(ArgandImageView){pixels, {WIDTH, HEIGHT}, WIDTH, WIDTH * HEIGHT}, NULL, &picture));
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_picture_view_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true},
                                 &(ArgandPictureViewOptions){.picture = picture, .background = {40, 90, 40, 255}}, &node));
    ArgandPosixTerminalReport probe;
    OK(argand_posix_terminal_probe(STDIN_FILENO, STDOUT_FILENO, NULL, &probe));
    CHECK(probe.host_available && probe.extensions);
    probe.capabilities.pictures.way = (ArgandPictureWay)atoi(argv[1]);
    probe.capabilities.pictures.tmux = argc == 4;
    ArgandRgba palette[ARGAND_XTERM256_COLORS];
    OK(argand_xterm256_palette(palette, ARGAND_XTERM256_COLORS));
    ArgandPosixHost *host;
    const ArgandPosixHostOptions options = {.input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO, .capabilities = probe.capabilities, .matte = {0, 0, 0, 255},
                                            .palette = {palette, ARGAND_XTERM256_COLORS}, .output_timeout_ms = 5000, .alternate_screen = true, .hide_cursor = true,
                                            .catch_signals = true, .reserved_key = key};
    const ArgandDispatchPolicy policy = {.reserved = &(ArgandKeyChord){.key = 'q'}, .reserved_count = 1};
    OK(argand_posix_host_open(tree, now(), NULL, &options, &host));
    ArgandPosixStep step = {.size = {0, 0}};
    for (bool rests = false; !done || !rests;) {
        OK(argand_posix_host_step(host, now(), &policy, &step));
        /* The step has put the terminal right, so a program may stop here, with everything still open. */
        if (step.signal_number) _exit(0);
        /* The loop of a program that sleeps until something is due, and never longer than a fiftieth of a second for its keys. */
        ArgandTimeUs due;
        const ArgandTimeUs at = now();
        rests = !argand_posix_host_input_deadline(host, &due) && argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE;
        const ArgandTimeUs wait = rests ? 20000 : due > at ? due - at : 0;
        const struct timespec rest = {.tv_nsec = (long)(wait < 20000 ? wait : 20000) * 1000};
        nanosleep(&rest, NULL);
    }
    report(argand_tree_frame(tree), argv[2], step.pictures);
    OK(argand_posix_host_close(host));
    argand_posix_host_destroy(host);
    argand_tree_destroy(tree);
    argand_picture_release(picture);
    return 0;
}
