#ifndef ARGAND_STATE_H
#define ARGAND_STATE_H

#include <argand/property.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandStateSnapshot ArgandStateSnapshot;
enum { ARGAND_STATE_SCHEMA_VERSION = 1 };

/* Capture explicitly listed writable properties and own their encoded
 * values. The supplied allocator must outlive the snapshot. */
ArgandResult argand_tree_state_capture(ArgandTree *tree, const ArgandPropertyRef *properties, size_t count,
                                const ArgandAllocator *allocator, ArgandStateSnapshot **out);
/* Validate and copy a versioned snapshot. Its bytes may contain NULs. */
ArgandResult argand_state_snapshot_import(const ArgandAllocator *allocator, ArgandByteView bytes, ArgandStateSnapshot **out);
ArgandByteView argand_state_snapshot_bytes(const ArgandStateSnapshot *snapshot);
void argand_state_snapshot_destroy(ArgandStateSnapshot *snapshot);

/* Restore onto corresponding live writable properties in snapshot order.
 * IDs and types must agree. The caller chooses each destination mount. */
ArgandResult argand_tree_state_restore(ArgandTree *tree, const ArgandPropertyRef *properties, size_t count,
                                const ArgandStateSnapshot *snapshot);

#ifdef __cplusplus
}
#endif
#endif
