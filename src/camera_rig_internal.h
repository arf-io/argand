#ifndef ARGAND_CAMERA_RIG_INTERNAL_H
#define ARGAND_CAMERA_RIG_INTERNAL_H

#include <argand/camera_rig.h>

#include "math_source_internal.h"

#define ARGAND_CAMERA_PI 3.14159265358979323846

static inline ArgandVec3 v_add(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline ArgandVec3 v_sub(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline ArgandVec3 v_scale(ArgandVec3 a, double s) { return (ArgandVec3){a.x * s, a.y * s, a.z * s}; }
static inline double v_dot(ArgandVec3 a, ArgandVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline ArgandVec3 v_cross(ArgandVec3 a, ArgandVec3 b)
{
    return (ArgandVec3){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

double argand_camera_sin(const ArgandMath *m, double degrees);
double argand_camera_cos(const ArgandMath *m, double degrees);
double argand_camera_atan2(const ArgandMath *m, double y, double x);
double argand_camera_sqrt(const ArgandMath *m, double value);
double argand_camera_rsin(const ArgandMath *m, double radians);
double argand_camera_rcos(const ArgandMath *m, double radians);
bool argand_camera_finite_vec(ArgandVec3 v);
bool argand_camera_pose_valid(const ArgandCameraPose *pose);
void argand_camera_basis(const ArgandCameraPose *c, const ArgandMath *m, ArgandVec3 *r, ArgandVec3 *u, ArgandVec3 *f);
void argand_camera_orient(ArgandCameraPose *c, ArgandVec3 right, ArgandVec3 forward, const ArgandMath *m);

#endif
