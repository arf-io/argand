/* Small _cran
 * Made in Argand Stage. The scene is data: change it here, or reopen
 * project.json in Argand Stage. feed() is where live data comes in. */
#define ARGAND_APP_IMPLEMENTATION
#include "argand_app.h"

/* Every piece is two commands: a slot that places it and the element itself. */
static const char scene[] =
    "[{\"op\":\"panel\",\"id\":\"__screen\",\"fill\":\"#101820\"},"
    "{\"op\":\"box\",\"id\":\"__layers\",\"parent\":\"__screen\",\"kind\":\"stack\",\"item\":{\"columns\":{\"min\":40,\"max\":40,\"bounded\":true},\"rows\":{\"min\":12,\"max\":12,\"bounded\":true}}},"
    "{\"op\": \"paint\", \"id\": \"paint1\", \"kind\": \"solid\", \"solid\": {\"space\": \"srgb\", \"channels\": [0.5, 0.7, 0.9]}},"
    "{\"op\":\"box\",\"id\":\"title__at\",\"parent\":\"__layers\",\"kind\":\"stack\",\"padding\":{\"left\":2,\"top\":1},\"item\":{\"columns\":{\"min\":20,\"max\":20,\"bounded\":true},\"rows\":{\"min\":1,\"max\":1,\"bounded\":true}}},"
    "{\"op\":\"label\",\"id\":\"title\",\"parent\":\"title__at\",\"text\":\"Tide \xc2""\xb7"" \\\"12\\\" m\",\"foreground\":\"#e8e0d0\"},"
    "{\"op\":\"box\",\"id\":\"clock__at\",\"parent\":\"__layers\",\"kind\":\"stack\",\"padding\":{\"left\":2,\"top\":3},\"item\":{\"columns\":{\"min\":12,\"max\":12,\"bounded\":true},\"rows\":{\"min\":1,\"max\":1,\"bounded\":true}}},"
    "{\"op\":\"label\",\"id\":\"clock\",\"parent\":\"clock__at\",\"text\":\"--:--\"}]";

/* The live data the screen shows: each entry names the element and option it
 * writes and where the values come from (see <argand/scene_feed.h>). Remove
 * an entry and send your own data from feed() instead. */
static const char live[] =
    "[{\"field\":\"text\",\"source\":\"clock\",\"format\":\"%H:%M\",\"op\":\"label\",\"id\":\"clock\"}]";

/* Called before every frame, after the live data, with the scene's time in
 * microseconds. A command for an existing id merges into that element, so
 * send only what changed: argand_scene_command(stage, (ArgandByteView){json, strlen(json)}). */
static void feed(ArgandScene *stage, ArgandTimeUs now, void *user)
{
    (void)stage; (void)now; (void)user;
}

int main(int argc, char **argv)
{
    return argand_app_main(argc, argv, "Small \xc3""\xa9""cran", scene, live, 40, 12, feed, NULL);
}

// Argand Stage project this program was made from, as base64, so that
// argand-stage --import opens the program as the project it was made
// from. The program does not read it. If the scene above is changed, the
// import reads the scene's commands instead.
// argand-project-base64 begin
// eyJzY2hlbWEiOiJhcmdhbmQucHJvamVjdC52MiIsIm5hbWUiOiJTbWFsbCDDqWNyYW4iLCJ2aWV3
// cG9ydCI6eyJjb2x1bW5zIjo0MCwicm93cyI6MTJ9LCJiYWNrZ3JvdW5kIjoiIzEwMTgyMCIsInRp
// bWVVcyI6MCwic2VlZCI6MjAzMCwic3RvcnkiOjAsInNlY29uZHMiOjQuMDAwLCJzZWNvbmRzQ2hv
// c2VuIjp0cnVlLCJjb21tYW5kcyI6W3sib3AiOiAicGFpbnQiLCAiaWQiOiAicGFpbnQxIiwgImtp
// bmQiOiAic29saWQiLCAic29saWQiOiB7InNwYWNlIjogInNyZ2IiLCAiY2hhbm5lbHMiOiBbMC41
// LCAwLjcsIDAuOV19fV0sImVsZW1lbnRzIjpbeyJpZCI6InRpdGxlIiwib3AiOiJsYWJlbCIsIm5h
// bWUiOiJ0aXRsZSIsIngiOjIsInkiOjEsIndpZHRoIjoyMCwiaGVpZ2h0IjoxLCJmaWVsZHMiOnsi
// dGV4dCI6ICJUaWRlIMK3IFwiMTJcIiBtIiwgImZvcmVncm91bmQiOiAiI2U4ZTBkMCJ9LCJhY3Rp
// dmF0aW9uIjpbXX0seyJpZCI6ImNsb2NrIiwib3AiOiJsYWJlbCIsIm5hbWUiOiJjbG9jayIsIngi
// OjIsInkiOjMsIndpZHRoIjoxMiwiaGVpZ2h0IjoxLCJmaWVsZHMiOnsidGV4dCI6ICItLTotLSJ9
// LCJhY3RpdmF0aW9uIjpbXSwiZGF0YSI6eyJmZWVkcyI6IFt7ImZpZWxkIjogInRleHQiLCAic291
// cmNlIjogImNsb2NrIiwgImZvcm1hdCI6ICIlSDolTSJ9XX19XSwidGltZWxpbmUiOltdfQ==
// argand-project-base64 end
