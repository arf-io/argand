#include <argand/abi.h>

extern "C" int argand_abi_conformance(void);
static_assert(ARGAND_ABI_VERSION == 3, "C++ must read the same ABI version as C");

int main()
{
    return argand_abi_conformance();
}
