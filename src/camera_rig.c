#include "camera_rig_internal.h"

#include <math.h>
#include <string.h>
#include "argand_math.h"

double argand_camera_sin(const ArgandMath *m, double degrees)
{
    double v;
    if (m && m->sine) return m->sine(m->user, argand_math_in(m, degrees, ARGAND_ANGLE_DEGREES));
    if (m && argand_math_source_sin(m, degrees, ARGAND_ANGLE_DEGREES, &v)) return v;
    return argand_sin(degrees * ARGAND_CAMERA_PI / 180);
}
double argand_camera_cos(const ArgandMath *m, double degrees)
{
    double v;
    if (m && m->cosine) return m->cosine(m->user, argand_math_in(m, degrees, ARGAND_ANGLE_DEGREES));
    if (m && argand_math_source_cos(m, degrees, ARGAND_ANGLE_DEGREES, &v)) return v;
    return argand_cos(degrees * ARGAND_CAMERA_PI / 180);
}
double argand_camera_atan2(const ArgandMath *m, double y, double x)
{
    double v;
    if (m && m->arc_tangent) return argand_math_out(m, m->arc_tangent(m->user, y, x), ARGAND_ANGLE_DEGREES);
    if (m && argand_math_source_atan2(m, y, x, ARGAND_ANGLE_DEGREES, &v)) return v;
    return argand_atan2(y, x) * 180 / ARGAND_CAMERA_PI;
}
double argand_camera_sqrt(const ArgandMath *m, double value)
{
    return m && m->square_root ? m->square_root(m->user, value) : sqrt(value);
}
double argand_camera_rsin(const ArgandMath *m, double radians)
{
    double v;
    if (m && m->sine) return m->sine(m->user, argand_math_in(m, radians, ARGAND_ANGLE_RADIANS));
    if (m && argand_math_source_sin(m, radians, ARGAND_ANGLE_RADIANS, &v)) return v;
    return argand_sin(radians);
}
double argand_camera_rcos(const ArgandMath *m, double radians)
{
    double v;
    if (m && m->cosine) return m->cosine(m->user, argand_math_in(m, radians, ARGAND_ANGLE_RADIANS));
    if (m && argand_math_source_cos(m, radians, ARGAND_ANGLE_RADIANS, &v)) return v;
    return argand_cos(radians);
}

double argand_camera_wrap_degrees(double degrees)
{
    return degrees - 360 * floor((degrees + 180) / 360);
}

bool argand_camera_finite_vec(ArgandVec3 v)
{
    return isfinite(v.x) && isfinite(v.y) && isfinite(v.z);
}

bool argand_camera_pose_valid(const ArgandCameraPose *p)
{
    return p && argand_camera_finite_vec(p->position) && isfinite(p->yaw) && isfinite(p->pitch) &&
           isfinite(p->roll);
}

void argand_camera_basis(const ArgandCameraPose *c, const ArgandMath *m, ArgandVec3 *r, ArgandVec3 *u, ArgandVec3 *f)
{
    const double cy = argand_camera_cos(m, c->yaw), sy = argand_camera_sin(m, c->yaw);
    const double cp = argand_camera_cos(m, c->pitch), sp = argand_camera_sin(m, c->pitch);
    const double cr = argand_camera_cos(m, c->roll), sr = argand_camera_sin(m, c->roll);
    const ArgandVec3 a = {cy, 0, sy}, b = {-sy * sp, cp, cy * sp};
    *f = (ArgandVec3){sy * cp, sp, -cy * cp};
    *r = v_add(v_scale(a, cr), v_scale(b, sr));
    *u = v_add(v_scale(b, cr), v_scale(a, -sr));
}

ArgandResult argand_camera_pose_basis(const ArgandCameraPose *pose, const ArgandMath *math,
                                      ArgandVec3 *right, ArgandVec3 *up, ArgandVec3 *forward)
{
    if (!argand_camera_pose_valid(pose) || !right || !up || !forward) return ARGAND_RESULT_INVALID_ARGUMENT;
    argand_camera_basis(pose, math, right, up, forward);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_camera_pose_to_spatial(const ArgandCameraPose *pose, const ArgandMath *math,
                                           ArgandSpatialCamera *out)
{
    if (!argand_camera_pose_valid(pose) || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandVec3 r, u, f;
    argand_camera_basis(pose, math, &r, &u, &f);
    *out = (ArgandSpatialCamera){.position = pose->position, .right = r, .up = u, .backward = v_scale(f, -1), .tolerance = 0};
    return ARGAND_RESULT_OK;
}

void argand_camera_orient(ArgandCameraPose *c, ArgandVec3 right, ArgandVec3 forward, const ArgandMath *m)
{
    const double horizontal = argand_hypot(forward.x, forward.z);
    double yaw = c->yaw;
    if (horizontal > 1e-12) yaw = argand_camera_atan2(m, forward.x, -forward.z);  /* vertical to 1e-12: yaw is undefined, keep it */
    c->yaw = argand_camera_wrap_degrees(yaw);
    c->pitch = argand_camera_atan2(m, forward.y, horizontal);
    const double sy = argand_camera_sin(m, c->yaw), cy = argand_camera_cos(m, c->yaw);
    const double sp = argand_camera_sin(m, c->pitch), cp = argand_camera_cos(m, c->pitch);
    const ArgandVec3 a = {cy, 0, sy}, b = {-sy * sp, cp, cy * sp};
    c->roll = argand_camera_wrap_degrees(argand_camera_atan2(m, v_dot(right, b), v_dot(right, a)));
}

ArgandResult argand_camera_pose_orient(ArgandCameraPose *pose, ArgandVec3 right, ArgandVec3 forward, const ArgandMath *math)
{
    if (!argand_camera_pose_valid(pose) || !argand_camera_finite_vec(right) || !argand_camera_finite_vec(forward) ||
        (!forward.x && !forward.y && !forward.z))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    argand_camera_orient(pose, right, forward, math);
    return ARGAND_RESULT_OK;
}

static ArgandVec3 rotated(ArgandVec3 v, ArgandVec3 axis, double degrees, const ArgandMath *m)
{
    const double c = argand_camera_cos(m, degrees), s = argand_camera_sin(m, degrees);
    return v_add(v_add(v_scale(v, c), v_scale(v_cross(axis, v), s)), v_scale(axis, v_dot(axis, v) * (1 - c)));
}

static ArgandVec3 rotated_xyz(ArgandVec3 v, ArgandVec3 d, const ArgandMath *m)
{
    v = rotated(v, (ArgandVec3){1, 0, 0}, d.x, m);
    v = rotated(v, (ArgandVec3){0, 1, 0}, d.y, m);
    return rotated(v, (ArgandVec3){0, 0, 1}, d.z, m);
}

static void rotate_about(ArgandCameraPose *c, ArgandVec3 pivot, ArgandVec3 degrees, bool position, bool rotation,
                         const ArgandMath *m)
{
    ArgandVec3 r, u, f;
    argand_camera_basis(c, m, &r, &u, &f);
    if (position) c->position = v_add(pivot, rotated_xyz(v_sub(c->position, pivot), degrees, m));
    if (rotation) argand_camera_orient(c, rotated_xyz(r, degrees, m), rotated_xyz(f, degrees, m), m);
}

static void look(ArgandCameraPose *c, int axis, double degrees, const ArgandMath *m)
{
    ArgandVec3 r, u, f;
    argand_camera_basis(c, m, &r, &u, &f);
    const ArgandVec3 a = axis == 0 ? r : axis == 1 ? u : v_scale(f, -1);
    argand_camera_orient(c, rotated(r, a, degrees, m), rotated(f, a, degrees, m), m);
}

static ArgandVec3 local(const ArgandCameraPose *c, ArgandVec3 v, const ArgandMath *m)
{
    ArgandVec3 r, u, f;
    argand_camera_basis(c, m, &r, &u, &f);
    return v_add(v_add(v_scale(r, v.x), v_scale(u, v.y)), v_scale(f, v.z));
}

/* ---- Rigs ---------------------------------------------------------- */

static bool kind_valid(ArgandCameraRigKind k) { return k >= ARGAND_CAMERA_RIG_ORBIT && k <= ARGAND_CAMERA_RIG_SPACECRAFT; }
static bool mode_valid(ArgandCameraRigMode m) { return m >= ARGAND_CAMERA_MODE_ORBIT && m <= ARGAND_CAMERA_MODE_FLY; }

ArgandResult argand_camera_rig_axes(ArgandCameraRigMode mode, ArgandCameraAxis out[3])
{
    if (!out || !mode_valid(mode)) return ARGAND_RESULT_INVALID_ARGUMENT;
    static const ArgandCameraAction actions[3][3] = {
        {ARGAND_CAMERA_ACTION_ORBIT_Y, ARGAND_CAMERA_ACTION_ORBIT_X, ARGAND_CAMERA_ACTION_PAN_Z},
        {ARGAND_CAMERA_ACTION_PAN_X, ARGAND_CAMERA_ACTION_PAN_Y, ARGAND_CAMERA_ACTION_PAN_Z},
        {ARGAND_CAMERA_ACTION_LOOK_Y, ARGAND_CAMERA_ACTION_LOOK_X, ARGAND_CAMERA_ACTION_LOOK_Z}};
    for (int i = 0; i < 3; ++i)
        out[i] = (ArgandCameraAxis){.action = actions[mode][i], .disabled = false, .invert = mode == ARGAND_CAMERA_MODE_PAN ? i == 0 : i < 2, .sensitivity = 1};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_camera_rig_init(ArgandCameraRigKind kind, const ArgandCameraPose *body, ArgandCameraRig *out)
{
    if (!kind_valid(kind) || !argand_camera_pose_valid(body) || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCameraRig rig = {0};
    rig.kind = kind;
    rig.mode = kind == ARGAND_CAMERA_RIG_HEAD || kind == ARGAND_CAMERA_RIG_SPACECRAFT ? ARGAND_CAMERA_MODE_FLY :
               kind == ARGAND_CAMERA_RIG_DOLLY || kind == ARGAND_CAMERA_RIG_CHASE ? ARGAND_CAMERA_MODE_PAN :
               ARGAND_CAMERA_MODE_ORBIT;
    rig.input_head = kind == ARGAND_CAMERA_RIG_SPACECRAFT;
    argand_camera_rig_axes(rig.mode, rig.axes);
    rig.crane_boom = body->position;
    rig.chase_offset = body->position;
    *out = rig;
    return ARGAND_RESULT_OK;
}

static bool limits_valid(const ArgandCameraLimits *l)
{
    return (!l->pitch || (isfinite(l->pitch_min) && isfinite(l->pitch_max) && l->pitch_min <= l->pitch_max)) &&
           (!l->distance || (isfinite(l->distance_min) && isfinite(l->distance_max) &&
                             l->distance_min >= 0 && l->distance_min <= l->distance_max));
}

static bool rig_valid(const ArgandCameraRig *k)
{
    if (!k || !kind_valid(k->kind) || !mode_valid(k->mode) || !limits_valid(&k->limits)) return false;
    for (int i = 0; i < 3; ++i)
        if (k->axes[i].action < ARGAND_CAMERA_ACTION_NONE || k->axes[i].action > ARGAND_CAMERA_ACTION_LOOK_Z ||
            !isfinite(k->axes[i].sensitivity)) return false;
    const ArgandVec3 v[] = {k->pan_scale, k->head_position, k->head_rotation, k->crane_pivot, k->crane_boom,
                            k->chase_offset, k->chase_reference, k->anchor};
    for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); ++i) if (!argand_camera_finite_vec(v[i])) return false;
    return true;
}

static void apply_limits(const ArgandCameraRig *k, ArgandCameraPose *body, ArgandVec3 pivot, bool head)
{
    if (k->limits.pitch) body->pitch = fmin(fmax(body->pitch, k->limits.pitch_min), k->limits.pitch_max);
    if (!head && k->limits.distance && (k->kind == ARGAND_CAMERA_RIG_ORBIT || k->kind == ARGAND_CAMERA_RIG_CRANE)) {
        const ArgandVec3 d = v_sub(body->position, pivot);
        const double length = sqrt(v_dot(d, d));
        const double clamped = fmin(fmax(length, k->limits.distance_min), k->limits.distance_max);
        if (length > 0 && clamped != length) body->position = v_add(pivot, v_scale(d, clamped / length));
    }
}

ArgandResult argand_camera_rig_input(ArgandCameraRig *rig, const ArgandCameraRigInput *input, ArgandCameraPose *body,
                                     const ArgandMath *math)
{
    if (!rig_valid(rig) || !input || !argand_camera_finite_vec(input->delta) ||
        !argand_camera_finite_vec(input->pivot) || !argand_camera_pose_valid(body))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCameraRig k = *rig;
    ArgandCameraPose c = *body;
    const double inputs[] = {input->delta.x, input->delta.y, input->delta.z};
    ArgandVec3 pivot = k.anchored ? k.anchor : input->pivot;
    if (k.kind == ARGAND_CAMERA_RIG_CRANE) pivot = k.crane_pivot;
    else if (k.kind == ARGAND_CAMERA_RIG_CHASE) pivot = k.chase_reference;
    const bool head = k.input_head && !input->pan, owned = input->locked;
    if (head) {
        c.yaw = k.head_rotation.y;
        c.pitch = k.head_rotation.x;
        c.roll = k.head_rotation.z;
        c.position = k.head_position;
    }
    if (input->pan) {
        if (k.kind != ARGAND_CAMERA_RIG_HEAD && !owned) {
            const ArgandVec3 s = k.pan_scale.x || k.pan_scale.y || k.pan_scale.z ? k.pan_scale : (ArgandVec3){-1, 1, 1};
            const ArgandVec3 d = local(&c, (ArgandVec3){inputs[0] * s.x, inputs[1] * s.y, inputs[2] * s.z}, math);
            c.position = v_add(c.position, d);
            if (k.kind == ARGAND_CAMERA_RIG_CRANE) k.crane_pivot = v_add(k.crane_pivot, d);
        }
    } else for (int i = 0; i < 3; ++i) {
        const ArgandCameraAxis *a = &k.axes[i];
        if (a->disabled || a->action == ARGAND_CAMERA_ACTION_NONE || !inputs[i] || !a->sensitivity) continue;
        const double n = inputs[i] * a->sensitivity * (a->invert ? -1 : 1);
        const int axis = ((int)a->action - 1) % 3;
        const ArgandVec3 v = {axis == 0 ? n : 0, axis == 1 ? n : 0, axis == 2 ? n : 0};
        if (a->action <= ARGAND_CAMERA_ACTION_ORBIT_Z) {
            if (head || k.kind == ARGAND_CAMERA_RIG_HEAD) look(&c, axis, n, math);
            else rotate_about(&c, pivot, v, !owned, k.kind != ARGAND_CAMERA_RIG_CRANE, math);
        } else if (a->action <= ARGAND_CAMERA_ACTION_PAN_Z) {
            if ((k.kind == ARGAND_CAMERA_RIG_HEAD || owned) && !head) continue;
            c.position = v_add(c.position, local(&c, v, math));
            if (k.kind == ARGAND_CAMERA_RIG_CRANE && !head) k.crane_pivot = v_add(k.crane_pivot, local(&c, v, math));
        } else look(&c, axis, n, math);
    }
    if (k.kind == ARGAND_CAMERA_RIG_CRANE) pivot = k.crane_pivot;
    apply_limits(&k, &c, pivot, head);
    if (!argand_camera_pose_valid(&c)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (head) {
        k.head_position = c.position;
        k.head_rotation = (ArgandVec3){c.pitch, c.yaw, c.roll};
        *rig = k;
        return ARGAND_RESULT_OK;
    }
    if (k.kind == ARGAND_CAMERA_RIG_CRANE && !owned) k.crane_boom = v_sub(c.position, k.crane_pivot);
    if (k.kind == ARGAND_CAMERA_RIG_CHASE && !owned) k.chase_offset = v_sub(c.position, k.chase_reference);
    *rig = k;
    *body = c;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_camera_rig_set_crane(ArgandCameraRig *rig, ArgandVec3 pivot, ArgandVec3 boom, ArgandCameraPose *body)
{
    if (!rig_valid(rig) || !argand_camera_finite_vec(pivot) || !argand_camera_finite_vec(boom) ||
        !argand_camera_pose_valid(body)) return ARGAND_RESULT_INVALID_ARGUMENT;
    rig->crane_pivot = pivot;
    rig->crane_boom = boom;
    if (rig->kind == ARGAND_CAMERA_RIG_CRANE) body->position = v_add(pivot, boom);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_camera_rig_attach(ArgandCameraRig *rig, ArgandVec3 target, bool keep_offset, ArgandCameraPose *body)
{
    if (!rig_valid(rig) || !argand_camera_finite_vec(target) || !argand_camera_pose_valid(body))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!keep_offset) rig->chase_offset = v_sub(body->position, target);
    rig->chase_reference = target;
    body->position = v_add(target, rig->chase_offset);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_camera_rig_compose(const ArgandCameraRig *rig, const ArgandCameraPose *body, ArgandVec3 target,
                                       const ArgandMath *math, ArgandCameraPose *out)
{
    if (!rig_valid(rig) || !argand_camera_pose_valid(body) || !argand_camera_finite_vec(target) || !out)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCameraPose c = *body;
    if (rig->kind == ARGAND_CAMERA_RIG_CHASE) {
        c.position = v_add(c.position, v_sub(target, rig->chase_reference));
        if (!rig->chase_free_aim) {
            const ArgandVec3 d = v_sub(target, c.position);
            const double h = argand_hypot(d.x, d.z);
            if (h > 1e-12 || fabs(d.y) > 1e-12) {
                c.yaw = argand_camera_atan2(math, d.x, -d.z);
                c.pitch = argand_camera_atan2(math, d.y, h);
            }
        }
    }
    ArgandVec3 r, u, f, hr, hu, hf;
    argand_camera_basis(&c, math, &r, &u, &f);
    c.position = v_add(c.position, local(&c, rig->head_position, math));
    ArgandCameraPose head = c;
    head.yaw = rig->head_rotation.y;
    head.pitch = rig->head_rotation.x;
    head.roll = rig->head_rotation.z;
    argand_camera_basis(&head, math, &hr, &hu, &hf);
    const ArgandVec3 right = v_add(v_add(v_scale(r, hr.x), v_scale(u, hr.y)), v_scale(f, -hr.z));
    const ArgandVec3 forward = v_add(v_add(v_scale(r, hf.x), v_scale(u, hf.y)), v_scale(f, -hf.z));
    argand_camera_orient(&c, right, forward, math);
    if (rig->post_process) {
        const ArgandResult result = rig->post_process(rig->post_process_user, rig, &c);
        if (result != ARGAND_RESULT_OK) return ARGAND_RESULT_CALLBACK_FAILED;
    }
    if (!argand_camera_pose_valid(&c)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = c;
    return ARGAND_RESULT_OK;
}

/* ---- Direct actions -------------------------------------------------- */

ArgandResult argand_camera_turn(ArgandCameraPose *pose, const ArgandCameraTurn *turn, double yaw, double pitch,
                                const ArgandMath *math)
{
    if (!argand_camera_pose_valid(pose) || !turn || !isfinite(yaw) || !isfinite(pitch) ||
        !argand_camera_finite_vec(turn->target) || !isfinite(turn->min_distance) ||
        !isfinite(turn->pitch_min) || !isfinite(turn->pitch_max) || turn->pitch_min > turn->pitch_max)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCameraPose c = *pose;
    const ArgandVec3 d = v_sub(c.position, turn->target);
    double distance = argand_camera_sqrt(math, v_dot(d, d));
    if (distance < turn->min_distance) distance = turn->min_distance;
    c.yaw = argand_camera_wrap_degrees(c.yaw + yaw);
    c.pitch += pitch;
    if (turn->pitch_min < turn->pitch_max) c.pitch = fmin(fmax(c.pitch, turn->pitch_min), turn->pitch_max);
    c.roll = argand_camera_wrap_degrees(c.roll);
    if (turn->orbit) {
        ArgandVec3 r, u, f;
        argand_camera_basis(&c, math, &r, &u, &f);
        c.position = v_sub(turn->target, v_scale(f, distance));
    }
    if (!argand_camera_pose_valid(&c)) return ARGAND_RESULT_OUT_OF_RANGE;
    *pose = c;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_camera_move(ArgandCameraPose *pose, ArgandVec3 local_move, ArgandVec3 *target, const ArgandMath *math)
{
    if (!argand_camera_pose_valid(pose) || !argand_camera_finite_vec(local_move) ||
        (target && !argand_camera_finite_vec(*target))) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandVec3 next = v_add(pose->position, local(pose, local_move, math));
    if (!argand_camera_finite_vec(next)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (target) *target = v_add(*target, v_sub(next, pose->position));
    pose->position = next;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_camera_dolly(ArgandCameraPose *pose, ArgandVec3 target, double units, double min_distance,
                                 double max_distance, const ArgandMath *math)
{
    if (!argand_camera_pose_valid(pose) || !argand_camera_finite_vec(target) || !isfinite(units) ||
        !isfinite(min_distance) || !isfinite(max_distance) || min_distance < 0 || min_distance > max_distance)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandVec3 r, u, f;
    argand_camera_basis(pose, math, &r, &u, &f);
    const ArgandVec3 d = v_sub(pose->position, target);
    const double distance = fmin(fmax(argand_camera_sqrt(math, v_dot(d, d)) - units, min_distance), max_distance);
    const ArgandVec3 next = v_sub(target, v_scale(f, distance));
    if (!argand_camera_finite_vec(next)) return ARGAND_RESULT_OUT_OF_RANGE;
    pose->position = next;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_camera_fit(ArgandCameraPose *pose, const ArgandCameraFit *fit, ArgandVec3 *target, const ArgandMath *math)
{
    if (!argand_camera_pose_valid(pose) || !fit || !fit->points || !fit->count || !target ||
        !(fit->fov_degrees > 0 && fit->fov_degrees < 180) || !(fit->width > 0) || !(fit->height > 0) ||
        !(fit->padding > 0) || !isfinite(fit->width) || !isfinite(fit->height) || !isfinite(fit->padding) ||
        !isfinite(fit->min_distance)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandVec3 lo = fit->points[0], hi = fit->points[0];
    for (size_t i = 0; i < fit->count; ++i) {
        const ArgandVec3 p = fit->points[i];
        if (!argand_camera_finite_vec(p)) return ARGAND_RESULT_INVALID_ARGUMENT;
        lo = (ArgandVec3){fmin(lo.x, p.x), fmin(lo.y, p.y), fmin(lo.z, p.z)};
        hi = (ArgandVec3){fmax(hi.x, p.x), fmax(hi.y, p.y), fmax(hi.z, p.z)};
    }
    const ArgandVec3 center = v_scale(v_add(lo, hi), .5);
    ArgandVec3 right, up, forward;
    argand_camera_basis(pose, math, &right, &up, &forward);
    const double half = fit->fov_degrees / 2;
    const double horizontal = argand_camera_sin(math, half) / argand_camera_cos(math, half);
    const double vertical = horizontal * fit->height * 2 / fit->width;
    double distance = fit->min_distance;
    for (size_t i = 0; i < fit->count; ++i) {
        const ArgandVec3 d = v_sub(fit->points[i], center);
        const double z = v_dot(d, forward), x = fabs(v_dot(d, right)) * fit->padding / horizontal - z,
                     y = fabs(v_dot(d, up)) * fit->padding / vertical - z;
        if (x > distance) distance = x;
        if (y > distance) distance = y;
        if (1 - z > distance) distance = 1 - z;
    }
    const ArgandVec3 next = v_sub(center, v_scale(forward, distance));
    if (!argand_camera_finite_vec(next)) return ARGAND_RESULT_OUT_OF_RANGE;
    pose->position = next;
    *target = center;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_camera_pointer_point(const ArgandCameraPose *pose, const ArgandCameraPointer *p, double depth,
                                         const ArgandMath *math, ArgandVec3 *out)
{
    if (!argand_camera_pose_valid(pose) || !p || !out || !isfinite(depth) || !isfinite(p->x) || !isfinite(p->y) ||
        !isfinite(p->center_x) || !isfinite(p->center_y) || !isfinite(p->focal_x) || !isfinite(p->focal_y) ||
        !p->focal_x || !p->focal_y) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandVec3 r, u, f;
    argand_camera_basis(pose, math, &r, &u, &f);
    const ArgandVec3 offset = v_add(v_scale(r, (p->x - p->center_x) / p->focal_x), v_scale(u, -(p->y - p->center_y) / p->focal_y));
    const ArgandVec3 point = p->orthographic ? v_add(pose->position, v_add(offset, v_scale(f, depth))) :
                                           v_add(pose->position, v_scale(v_add(f, offset), depth));
    if (!argand_camera_finite_vec(point)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = point;
    return ARGAND_RESULT_OK;
}

/* ---- Damping --------------------------------------------------------- */

ArgandResult argand_camera_pose_damp(const ArgandCameraPose *current, const ArgandCameraPose *target, double rate,
                                     double seconds, ArgandCameraPose *out)
{
    if (!argand_camera_pose_valid(current) || !argand_camera_pose_valid(target) || !out || !isfinite(rate) ||
        rate < 0 || !isfinite(seconds) || seconds < 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    const double keep = argand_exp(-rate * seconds), move = 1 - keep;
    ArgandCameraPose c = *current;
    c.position = v_add(current->position, v_scale(v_sub(target->position, current->position), move));
    c.yaw = argand_camera_wrap_degrees(current->yaw + argand_camera_wrap_degrees(target->yaw - current->yaw) * move);
    c.pitch = current->pitch + (target->pitch - current->pitch) * move;
    c.roll = argand_camera_wrap_degrees(current->roll + argand_camera_wrap_degrees(target->roll - current->roll) * move);
    *out = c;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_camera_inertia_step(ArgandCameraInertia *inertia, double seconds, ArgandVec3 *delta)
{
    if (!inertia || !delta || !argand_camera_finite_vec(inertia->velocity) || !isfinite(inertia->friction) ||
        inertia->friction < 0 || !isfinite(seconds) || seconds < 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!inertia->friction) {
        *delta = v_scale(inertia->velocity, seconds);
        return ARGAND_RESULT_OK;
    }
    const double keep = argand_exp(-inertia->friction * seconds);
    *delta = v_scale(inertia->velocity, (1 - keep) / inertia->friction);
    inertia->velocity = v_scale(inertia->velocity, keep);
    return ARGAND_RESULT_OK;
}
