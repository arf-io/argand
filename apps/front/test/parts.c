/* The programs that hang on the front page, as a web page tells of them: a test has no page, so it says itself that they are
 * there. With FRONT_PARTS=failed none of them came, until somebody has it tried again. */
#include "kit.h"

#include <stdlib.h>
#include <string.h>

static uint32_t version = 1;

static bool failed(void)
{
    const char *said = getenv("FRONT_PARTS");
    return version == 1 && said && !strcmp(said, "failed");
}

ArgandKitPart front_test_part(size_t index)
{
    (void)index;
    return (ArgandKitPart){.state = failed() ? ARGAND_KIT_PART_FAILED : ARGAND_KIT_PART_READY, .percent = -1};
}

uint32_t front_test_parts_version(void) { return version; }

void front_test_part_again(size_t index) { (void)index; ++version; }
