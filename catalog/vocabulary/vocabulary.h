#ifndef CATALOG_VOCABULARY_H
#define CATALOG_VOCABULARY_H

/* The catalog command vocabulary on an ArgandScene.
 *
 * catalog_register puts every op of the catalog vocabulary on a scene, with
 * its field table (op_tables.inc). An op some family glue implements (catalog_implement)
 * translates the catalog command into the scene's own element ops, driving
 * stock components and the examples' named callbacks. Every other op, and
 * every field an implementation does not list as supported, fails with an
 * error naming it.
 *
 * A catalog object (a widget with id 1, the environment) is kept as a record
 * element ("widget-1", "environment") of op "catalog.<catalog op>", whose
 * fields are the catalog fields merged over every command for it, so partial
 * updates merge into what earlier commands set, and rollback, snapshots
 * and restore cover them like any element. The shell (screen, world,
 * content and chrome layers, header and prompt) exists from the first
 * catalog command on: the catalog's default world. */
#include <argand/scene.h>
#include <argand/camera_rig.h>

#include <stdbool.h>
#include <stddef.h>

/* The latest scene time, 2^53 - 1 us: absolute times go up to it. */
#define CATALOG_LAST_US 9007199254740991.0

enum {
    CATALOG_SINGLETON = 1u << 0,   /* no id: one record named after the op */
    CATALOG_NO_RECORD = 1u << 1,   /* a command only: nothing is kept */
};

typedef struct CatalogOp {
    const char *name;          /* the catalog op */
    const char *supported;     /* space-separated field paths accepted ("x", "cursor.shape") */
    const char *drives;        /* space-separated scene ops and SDK functions it drives */
    ArgandSceneApply check;    /* optional: catalog validation rules beyond the table */
    ArgandSceneApply apply;    /* after the record is written; record ops read it with catalog_record */
    ArgandSceneApply realize;  /* optional: the record element's own apply; NULL mounts an empty node */
    const char *layer;         /* shell container of the record: "content", "chrome" or NULL (hidden) */
    unsigned flags;
    const char *fixed;       /* of supported: accepted only at the value the art was made for */
} CatalogOp;

ArgandResult catalog_register(ArgandScene *scene);
ArgandResult catalog_implement(ArgandScene *scene, const CatalogOp *op);
/* The family-free ops (world.c). */
ArgandResult catalog_register_world(ArgandScene *scene);
/* The family glue, each compiled in its example family (see CMakeLists). */
ArgandResult catalog_register_core(ArgandScene *scene);
ArgandResult catalog_register_weather(ArgandScene *scene);
ArgandResult catalog_register_sky(ArgandScene *scene);
typedef ArgandResult (*CatalogMaterialStatic)(ArgandSceneContext *context, int id, const char *path, uint32_t *rgb, double *alpha);
ArgandResult catalog_register_float(ArgandScene *scene, CatalogMaterialStatic material_static);
ArgandResult catalog_register_window(ArgandScene *scene, CatalogMaterialStatic material_static);
ArgandResult catalog_register_text(ArgandScene *scene);  /* glue/text.c, core family */
ArgandResult catalog_register_assets(ArgandScene *scene, CatalogMaterialStatic *material_static);
ArgandResult catalog_register_prompt(ArgandScene *scene);  /* glue/prompt.c, core family */
ArgandResult catalog_register_stage(ArgandScene *scene);   /* glue/stage.c, core family */
/* Every family the build has, then the vocabulary over them. */
ArgandResult catalog_register_all(ArgandScene *scene);

/* Coverage: every catalog op and field, whether it is accepted and what it drives. */
ArgandResult catalog_coverage(ArgandScene *scene, ArgandJsonWriter *out);

/* ---- helpers for implementations ---- */

/* The record element id of a catalog object: "<op>-<id>", or "<op>" for singletons. */
void catalog_record_id(const char *op, double id, char out[64]);
/* The merged catalog fields of a record, or NULL when it does not exist yet. */
const ArgandJson *catalog_record(ArgandSceneContext *context, const char *record_id);
double catalog_number(const ArgandJson *record, const char *name, double fallback);
bool catalog_bool(const ArgandJson *record, const char *name, bool fallback);
/* Copies a string member; returns false (and fallback) when absent. */
bool catalog_text(const ArgandJson *record, const char *name, char *out, size_t size, const char *fallback);
/* A catalog color: a 24-bit number, "#rrggbb" or "0xrrggbb". */
bool catalog_color(const ArgandJson *record, const char *name, uint32_t *out);
/* Fail unless every member of the JSON object at name is in allowed
 * (space-separated); the error names the first other one. */
ArgandResult catalog_members(ArgandSceneContext *context, ArgandSceneArg object, const char *path, const char *allowed);

/* A growing command text. */
typedef struct CatalogText { char *data; size_t length, capacity; bool failed; } CatalogText;
void catalog_put(CatalogText *t, const char *format, ...);
void catalog_put_string(CatalogText *t, const char *utf8, size_t length);
/* Run and clear the text as one command (or array) inside the transaction. */
ArgandResult catalog_run(ArgandSceneContext *context, CatalogText *t);
void catalog_text_free(CatalogText *t);

/* The shell: created on first use, then emitted again from the records of
 * resize, environment, camera and prompt state. */
ArgandResult catalog_shell(ArgandSceneContext *context);
/* Run after every shell sync (every catalog command), so what a family draws
 * from the shell's records (camera, size, environment, prompt) follows them. */
typedef struct CatalogSize { uint32_t columns, rows; } CatalogSize;
CatalogSize catalog_size(ArgandSceneContext *context);
/* Glue whose elements are laid out from the shell (its size) re-emits them
 * after every shell emission; a follower must not emit the shell itself. */
typedef ArgandResult (*CatalogShellFollower)(ArgandSceneContext *context);
ArgandResult catalog_shell_follow(CatalogShellFollower follower);

/* The world camera of a camera params object ({position, yaw, pitch, roll,
 * flight}) at a time: its pose, or its "original"-profile flight (steps,
 * cruise or orbit from origin at startUs) sampled through argand_flight_pose. */
bool catalog_camera_pose(const ArgandJson *params, uint32_t camera, ArgandTimeUs now, ArgandCameraPose *out);

/* ---- between families ---- */

/* The implementation an op has now (to wrap it before implementing it
 * again), or NULL. */
const CatalogOp *catalog_implementation(const char *name);
/* Run hook at the end of every shell sync, inside its transaction. A
 * family that draws the world itself (the simulation view) mounts it under
 * "shell.stage": above the shell's world layer, below its content. */
ArgandResult catalog_add_shell_hook(ArgandResult (*hook)(ArgandSceneContext *context));
/* Refresh the world from changed records as part of the current transaction. */
ArgandResult catalog_refresh_shell_hooks(ArgandSceneContext *context);

#endif
