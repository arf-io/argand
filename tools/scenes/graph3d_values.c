/* The derived numbers a graph-3d scene document states as data, from the
 * example's own formulas: the focal length, and per work node (one line
 * "kind<TAB>label<TAB>status<TAB>sha" on stdin) the kind hue and the work
 * card's size. Built and run by scene_documents.py. */
#include "graph3d_art.h"

#include <stdio.h>
#include <string.h>

int main(void)
{
    printf("%.17g\n", graph3d_focal(48, 64));
    char line[1024];
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\n")] = 0;
        char *kind = strtok(line, "\t"), *label = strtok(NULL, "\t"), *status = strtok(NULL, "\t"), *sha = strtok(NULL, "\t");
        if (!sha) return 2;
        char digest[80];
        snprintf(digest, sizeof digest, "SHA %s", sha);
        const ArgandRgba hue = graph3d_kind_hue(kind);
        ArgandGraphSceneCard card = {.padding = {1, 1, 1, 1}, .min_columns = 22, .max_columns = 44, .bordered = true};
        const char *rows[] = {kind, label, status, digest};
        for (int i = 0; i < 4; i++) card.rows[card.row_count++] = (ArgandGraphSceneRow){.text = {rows[i], strlen(rows[i])}};
        ArgandCellSize size;
        if (argand_graph_scene_card_size(&card, &size)) return 1;
        printf("#%02x%02x%02x %u %u\n", hue.red, hue.green, hue.blue, size.columns, size.rows);
    }
    return 0;
}
