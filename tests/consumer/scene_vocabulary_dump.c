/* Writes the scene vocabulary of the library (stock and spatial ops) as the JSON of argand_scene_help to the file
 * named on the command line. tools/packs/contents.py reads the op titles from it (test pack_contents_current). */
#include <argand/json.h>
#include <argand/scene.h>
#include <argand/scene_spatial.h>
#include <stdio.h>

int main(int argc, char **argv)
{
    if (argc != 2) { fputs("usage: scene_vocabulary_dump OUT.json\n", stderr); return 2; }
    ArgandScene *scene = NULL;
    ArgandJsonWriter *writer = NULL;
    if (argand_scene_create(NULL, NULL, &scene) || argand_scene_register_stock(scene) || argand_scene_register_spatial(scene)
        || argand_json_writer_create(NULL, 0, &writer) || argand_scene_help(scene, writer)) {
        fputs("scene_vocabulary_dump: cannot build the vocabulary\n", stderr);
        return 1;
    }
    const ArgandByteView view = argand_json_writer_view(writer);
    FILE *f = fopen(argv[1], "wb");
    const int ok = f && fwrite(view.data, 1, view.count, f) == view.count && fclose(f) == 0;
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
    if (!ok) { fprintf(stderr, "scene_vocabulary_dump: cannot write %s\n", argv[1]); return 1; }
    return 0;
}
