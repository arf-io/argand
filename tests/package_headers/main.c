#include <argand/abi.h>
#include <argand/present.h>
#include <argand/scene.h>
#include <stdio.h>

int main(void)
{
    ArgandScene *scene = NULL;
    if (argand_abi_version() != ARGAND_ABI_VERSION || argand_scene_create(NULL, NULL, &scene) != ARGAND_RESULT_OK) return 1;
    argand_scene_destroy(scene);
    puts("the package's own headers");
    return 0;
}
