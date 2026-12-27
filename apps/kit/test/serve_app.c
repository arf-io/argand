/* The smallest application on the kit, linked with the kit's test build
 * (argand_kit_test, ARGAND_KIT_TEST_SEAMS) so kit_serve can shorten the interval
 * after which an unused address is renewed. Never installed. */
#include "kit.h"

int main(int argc, char **argv)
{
    ArgandTree *tree = NULL;
    if (argand_tree_create(NULL, &tree) != ARGAND_RESULT_OK) return 1;
    const ArgandKitAppOptions options = {.name = "kit test", .tree = tree, .matte = {12, 14, 20, 255}};
    const int status = argand_kit_app_run(&options, &argc, argv);
    argand_tree_destroy(tree);
    return status;
}
