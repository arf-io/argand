/* Small _cran
 * Made in Argand Stage. The scene is data: change it here, or reopen
 * project.json in Argand Stage. feed() is where live data comes in. */
#define NOCTURNE_APP_IMPLEMENTATION
#include "nocturne_app.h"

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
 * writes and where the values come from (see <nocturne/scene_feed.h>). Remove
 * an entry and send your own data from feed() instead. */
static const char live[] =
    "[{\"field\":\"text\",\"source\":\"clock\",\"format\":\"%H:%M\",\"op\":\"label\",\"id\":\"clock\"}]";

/* Called before every frame, after the live data, with the scene's time in
 * microseconds. A command for an existing id merges into that element, so
 * send only what changed: nt_scene_command(stage, (NtByteView){json, strlen(json)}). */
static void feed(NtScene *stage, NtTimeUs now, void *user)
{
    (void)stage; (void)now; (void)user;
}

int main(int argc, char **argv)
{
    return nocturne_app_main(argc, argv, "Small \xc3""\xa9""cran", scene, live, 40, 12, feed, NULL);
}

// Argand Stage project this program was made from, as base64, so that
// argand-stage --import opens the program as the project it was made
// from. The program does not read it. If the scene above is changed, the
// import reads the scene's commands instead.
// nocturne-project-base64 begin
// eyJzY2hlbWEiOiJub2N0dXJuZS5wcm9qZWN0LnYyIiwibmFtZSI6IlNtYWxsIMOpY3JhbiIsInZp
// ZXdwb3J0Ijp7ImNvbHVtbnMiOjQwLCJyb3dzIjoxMn0sImJhY2tncm91bmQiOiIjMTAxODIwIiwi
// dGltZVVzIjowLCJzZWVkIjoyMDMwLCJzdG9yeSI6MCwic2Vjb25kcyI6NC4wMDAsInNlY29uZHND
// aG9zZW4iOnRydWUsImNvbW1hbmRzIjpbeyJvcCI6ICJwYWludCIsICJpZCI6ICJwYWludDEiLCAi
// a2luZCI6ICJzb2xpZCIsICJzb2xpZCI6IHsic3BhY2UiOiAic3JnYiIsICJjaGFubmVscyI6IFsw
// LjUsIDAuNywgMC45XX19XSwiZWxlbWVudHMiOlt7ImlkIjoidGl0bGUiLCJvcCI6ImxhYmVsIiwi
// bmFtZSI6InRpdGxlIiwieCI6MiwieSI6MSwid2lkdGgiOjIwLCJoZWlnaHQiOjEsImZpZWxkcyI6
// eyJ0ZXh0IjogIlRpZGUgwrcgXCIxMlwiIG0iLCAiZm9yZWdyb3VuZCI6ICIjZThlMGQwIn0sImFj
// dGl2YXRpb24iOltdfSx7ImlkIjoiY2xvY2siLCJvcCI6ImxhYmVsIiwibmFtZSI6ImNsb2NrIiwi
// eCI6MiwieSI6Mywid2lkdGgiOjEyLCJoZWlnaHQiOjEsImZpZWxkcyI6eyJ0ZXh0IjogIi0tOi0t
// In0sImFjdGl2YXRpb24iOltdLCJkYXRhIjp7ImZlZWRzIjogW3siZmllbGQiOiAidGV4dCIsICJz
// b3VyY2UiOiAiY2xvY2siLCAiZm9ybWF0IjogIiVIOiVNIn1dfX1dLCJ0aW1lbGluZSI6W119
// nocturne-project-base64 end
