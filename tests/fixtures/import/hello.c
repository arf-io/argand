/* A hand-written screen in C: the import reads its commands without
 * compiling it. "{\"op\":\"label\"}" in a comment is not a command. */
#include <stdio.h>
#include "nocturne/scene.h"

#define TITLE "Harbour"

static const char quote = '"';      /* a character holding a quote */

/* The screen: a column and a label, two literals joined, escapes decoded. */
static const char screen[] =
    "[{\"op\":\"box\",\"id\":\"page\",\"kind\":\"column\"},"
    "{\"op\":\"label\",\"id\":\"caption\",\"parent\":\"page\",\"foreground\":\"#e8e0d0\",\"text\":\"tide \xc2\xb7 \x31\x32 m\"}]";

static void send(NtScene *scene, const char *json) { nt_scene_command(scene, (NtByteView){json, 0}); }

int main(void)
{
    NtScene *scene = NULL;
    nt_scene_create(NULL, NULL, &scene);
    send(scene, screen);
    char text[256];
    int level = 3;
    snprintf(text, sizeof text, "{\"op\":\"label\",\"id\":\"title\",\"parent\":\"page\",\"foreground\":\"#e8e0d0\",\"text\":\"%s\"}", TITLE);
    send(scene, text);
    snprintf(text, sizeof text, "{\"op\":\"label\",\"id\":\"level\",\"parent\":\"page\",\"foreground\":\"#e8e0d0\",\"tabStop\":%d,\"text\":\"at %d%%\"}", level, level);
    send(scene, text);
    send(scene, "{\"op\":\"label\",\"id\":\"spliced\",\"parent\":\"page\",\"foreground\":\"#e8e0d0\",\"text\":\"one \
two\"}");
    (void)quote;
    return 0;
}
