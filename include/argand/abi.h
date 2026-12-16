#ifndef ARGAND_ABI_H
#define ARGAND_ABI_H

#include <argand/base.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ARGAND_ABI_VERSION UINT32_C(3)

/* Version of the C ABI implemented by the linked portable core. */
uint32_t argand_abi_version(void);

/* Static C identifier for a known ArgandResult value, or NULL for an unknown
 * number. Bindings can preserve the number independently of this lookup. */
const char *argand_result_name(int32_t result);

#ifdef __cplusplus
}
#endif
#endif
