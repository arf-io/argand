#include <argand/camera_rig.h>

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "camera rig line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static bool near(double a, double b, double tolerance) { return fabs(a - b) <= tolerance; }
static bool near_vec(ArgandVec3 a, ArgandVec3 b, double t) { return near(a.x, b.x, t) && near(a.y, b.y, t) && near(a.z, b.z, t); }
static double dot(ArgandVec3 a, ArgandVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static ArgandVec3 sub(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x - b.x, a.y - b.y, a.z - b.z}; }
static double length(ArgandVec3 a) { return sqrt(dot(a, a)); }
static bool same_pose(ArgandCameraPose a, ArgandCameraPose b, double t)
{
    return near_vec(a.position, b.position, t) && near(a.yaw, b.yaw, t) && near(a.pitch, b.pitch, t) &&
           near(a.roll, b.roll, t);
}

static int calls;
static const double radians_per_degree = 0.01745329251994329577;
static double counted_sine(void *user, double degrees) { (void)user; ++calls; return sin(degrees * radians_per_degree); }
static double counted_cosine(void *user, double degrees) { (void)user; ++calls; return cos(degrees * radians_per_degree); }

static int basis_and_orientation(void)
{
    ArgandVec3 r, u, f;
    OK(argand_camera_pose_basis(&(ArgandCameraPose){0}, NULL, &r, &u, &f));
    CHECK(near_vec(r, (ArgandVec3){1, 0, 0}, 1e-15) && near_vec(u, (ArgandVec3){0, 1, 0}, 1e-15) &&
          near_vec(f, (ArgandVec3){0, 0, -1}, 1e-15));
    const ArgandCameraPose poses[] = {{.position = {1, 2, 3}, .yaw = 30, .pitch = 20, .roll = 10}, {.position = {0, 0, 0}, .yaw = -170, .pitch = -60, .roll = 175}, {.position = {5, 0, 0}, .yaw = 90, .pitch = 0, .roll = -45}};
    for (size_t i = 0; i < 3; ++i) {
        OK(argand_camera_pose_basis(&poses[i], NULL, &r, &u, &f));
        CHECK(near(dot(r, u), 0, 1e-14) && near(dot(r, f), 0, 1e-14) && near(dot(u, f), 0, 1e-14));
        CHECK(near(length(r), 1, 1e-14) && near(length(u), 1, 1e-14) && near(length(f), 1, 1e-14));
        ArgandCameraPose back = poses[i];
        back.yaw = back.pitch = back.roll = 0;
        OK(argand_camera_pose_orient(&back, r, f, NULL));
        CHECK(same_pose(back, poses[i], 1e-11));
    }
    ArgandSpatialCamera spatial;
    OK(argand_camera_pose_to_spatial(&poses[0], NULL, &spatial));
    OK(argand_camera_pose_basis(&poses[0], NULL, &r, &u, &f));
    CHECK(near_vec(spatial.backward, (ArgandVec3){-f.x, -f.y, -f.z}, 0));
    calls = 0;
    const ArgandMath math = {.sine = counted_sine, .cosine = counted_cosine, .arc_tangent = NULL, .square_root = NULL, .user = NULL};
    OK(argand_camera_pose_basis(&poses[0], &math, &r, &u, &f));
    CHECK(calls == 6);
    CHECK(near(argand_camera_wrap_degrees(190), -170, 1e-12) && argand_camera_wrap_degrees(-180) == -180);
    return 0;
}

static ArgandResult shake(void *user, const ArgandCameraRig *rig, ArgandCameraPose *pose)
{
    (void)rig;
    if (!user) return ARGAND_RESULT_INVALID_ARGUMENT;
    pose->roll += *(const double *)user;
    return ARGAND_RESULT_OK;
}

static int rigs(void)
{
    /* Zero record: an orbit rig with no axes mapped is inert but valid. */
    ArgandCameraRig zero = {0};
    ArgandCameraPose body = {.position = {0, 0, 10}, .yaw = 0, .pitch = 0, .roll = 0};
    OK(argand_camera_rig_input(&zero, &(ArgandCameraRigInput){.delta = {5, 5, 5}, .pan = false, .pivot = {0, 0, 0}, .locked = false}, &body, NULL));
    CHECK(same_pose(body, (ArgandCameraPose){.position = {0, 0, 10}, .yaw = 0, .pitch = 0, .roll = 0}, 0));

    /* Orbit keeps its distance to the pivot and keeps looking at it. */
    ArgandCameraRig orbit;
    OK(argand_camera_rig_init(ARGAND_CAMERA_RIG_ORBIT, &body, &orbit));
    CHECK(orbit.mode == ARGAND_CAMERA_MODE_ORBIT && orbit.axes[0].action == ARGAND_CAMERA_ACTION_ORBIT_Y &&
          orbit.axes[0].invert && orbit.axes[2].action == ARGAND_CAMERA_ACTION_PAN_Z);
    OK(argand_camera_rig_input(&orbit, &(ArgandCameraRigInput){.delta = {30, 20, 0}, .pan = false, .pivot = {0, 0, 0}, .locked = false}, &body, NULL));
    CHECK(near(length(body.position), 10, 1e-12));
    ArgandVec3 r, u, f;
    OK(argand_camera_pose_basis(&body, NULL, &r, &u, &f));
    CHECK(near_vec(f, (ArgandVec3){-body.position.x / 10, -body.position.y / 10, -body.position.z / 10}, 1e-12));

    /* An anchor replaces the input pivot. */
    ArgandCameraPose anchored_body = {.position = {0, 0, 10}, .yaw = 0, .pitch = 0, .roll = 0};
    ArgandCameraRig anchored = orbit;
    anchored.anchored = true;
    anchored.anchor = (ArgandVec3){0, 0, 5};
    OK(argand_camera_rig_input(&anchored, &(ArgandCameraRigInput){.delta = {-90, 0, 0}, .pan = false, .pivot = {0, 0, 0}, .locked = false}, &anchored_body, NULL));
    CHECK(near_vec(anchored_body.position, (ArgandVec3){5, 0, 5}, 1e-12));

    /* Limits clamp pitch and distance. */
    ArgandCameraPose limited = {.position = {0, 0, 10}, .yaw = 0, .pitch = 0, .roll = 0};
    ArgandCameraRig clamp = orbit;
    clamp.limits = (ArgandCameraLimits){.pitch = true, .distance = true, .pitch_min = -10, .pitch_max = 10, .distance_min = 2, .distance_max = 6};
    OK(argand_camera_rig_input(&clamp, &(ArgandCameraRigInput){.delta = {0, 40, 0}, .pan = false, .pivot = {0, 0, 0}, .locked = false}, &limited, NULL));
    CHECK(near(limited.pitch, -10, 1e-12) && near(length(limited.position), 6, 1e-12));

    /* A crane swings its boom but keeps the orientation. */
    ArgandCameraPose crane_body = {.position = {0, 5, 20}, .yaw = 10, .pitch = -5, .roll = 0};
    ArgandCameraRig crane;
    OK(argand_camera_rig_init(ARGAND_CAMERA_RIG_CRANE, &crane_body, &crane));
    OK(argand_camera_rig_set_crane(&crane, (ArgandVec3){0, 0, 0}, (ArgandVec3){0, 5, 20}, &crane_body));
    OK(argand_camera_rig_input(&crane, &(ArgandCameraRigInput){.delta = {12, 0, 0}, .pan = false, .pivot = {99, 99, 99}, .locked = false}, &crane_body, NULL));
    CHECK(near(crane_body.yaw, 10, 1e-9) && near(crane_body.pitch, -5, 1e-9));
    CHECK(near(length(crane_body.position), length((ArgandVec3){0, 5, 20}), 1e-12));
    CHECK(near_vec(crane.crane_boom, crane_body.position, 1e-12));
    const ArgandVec3 swung = crane_body.position;
    OK(argand_camera_rig_input(&crane, &(ArgandCameraRigInput){.delta = {2, 0, 0}, .pan = true, .pivot = {0, 0, 0}, .locked = false}, &crane_body, NULL));
    CHECK(near_vec(sub(crane_body.position, swung), crane.crane_pivot, 1e-12) && length(crane.crane_pivot) > 1);

    /* A head rig only looks: pan input and pan actions do not translate it. */
    ArgandCameraPose head_body = {.position = {1, 2, 3}, .yaw = 0, .pitch = 0, .roll = 0};
    ArgandCameraRig head;
    OK(argand_camera_rig_init(ARGAND_CAMERA_RIG_HEAD, &head_body, &head));
    OK(argand_camera_rig_input(&head, &(ArgandCameraRigInput){.delta = {10, 10, 0}, .pan = true, .pivot = {0, 0, 0}, .locked = false}, &head_body, NULL));
    OK(argand_camera_rig_input(&head, &(ArgandCameraRigInput){.delta = {-20, 5, 0}, .pan = false, .pivot = {0, 0, 0}, .locked = false}, &head_body, NULL));
    CHECK(near_vec(head_body.position, (ArgandVec3){1, 2, 3}, 0) && near(head_body.yaw, -20, 1e-9) &&
          near(head_body.pitch, -5, 1e-9));

    /* A spacecraft steers its head; the body pose is untouched until compose. */
    ArgandCameraPose craft = {.position = {0, 0, 0}, .yaw = 45, .pitch = 0, .roll = 0};
    ArgandCameraRig spacecraft;
    OK(argand_camera_rig_init(ARGAND_CAMERA_RIG_SPACECRAFT, &craft, &spacecraft));
    CHECK(spacecraft.input_head && spacecraft.mode == ARGAND_CAMERA_MODE_FLY);
    OK(argand_camera_rig_input(&spacecraft, &(ArgandCameraRigInput){.delta = {-30, 0, 0}, .pan = false, .pivot = {0, 0, 0}, .locked = false}, &craft, NULL));
    CHECK(near(craft.yaw, 45, 0) && near(spacecraft.head_rotation.y, -30, 1e-9));
    ArgandCameraPose view;
    OK(argand_camera_rig_compose(&spacecraft, &craft, (ArgandVec3){0, 0, 0}, NULL, &view));
    CHECK(near(view.yaw, 15, 1e-9) && near(view.pitch, 0, 1e-9));

    /* A chase rig carries its offset with the target and aims at it. */
    ArgandCameraPose chase_body = {.position = {0, 4, 12}, .yaw = 0, .pitch = 0, .roll = 0};
    ArgandCameraRig chase;
    OK(argand_camera_rig_init(ARGAND_CAMERA_RIG_CHASE, &chase_body, &chase));
    OK(argand_camera_rig_attach(&chase, (ArgandVec3){0, 0, 0}, false, &chase_body));
    CHECK(near_vec(chase.chase_offset, (ArgandVec3){0, 4, 12}, 0));
    OK(argand_camera_rig_compose(&chase, &chase_body, (ArgandVec3){10, 0, 0}, NULL, &view));
    CHECK(near_vec(view.position, (ArgandVec3){10, 4, 12}, 1e-12));
    OK(argand_camera_pose_basis(&view, NULL, &r, &u, &f));
    const ArgandVec3 aim = sub((ArgandVec3){10, 0, 0}, view.position);
    CHECK(near_vec(f, (ArgandVec3){aim.x / length(aim), aim.y / length(aim), aim.z / length(aim)}, 1e-12));

    /* Post-processing runs last; a failing callback leaves the output alone. */
    double extra = 7;
    chase.post_process = shake;
    chase.post_process_user = &extra;
    ArgandCameraPose shaken;
    OK(argand_camera_rig_compose(&chase, &chase_body, (ArgandVec3){10, 0, 0}, NULL, &shaken));
    CHECK(near(shaken.roll, view.roll + 7, 1e-12));
    chase.post_process_user = NULL;
    const ArgandCameraPose kept = shaken;
    CHECK(argand_camera_rig_compose(&chase, &chase_body, (ArgandVec3){10, 0, 0}, NULL, &shaken) == ARGAND_RESULT_CALLBACK_FAILED);
    CHECK(memcmp(&kept, &shaken, sizeof(kept)) == 0);

    /* Invalid records are rejected without touching the pose. */
    ArgandCameraRig bad = orbit;
    bad.axes[1].sensitivity = NAN;
    const ArgandCameraPose before = body;
    CHECK(argand_camera_rig_input(&bad, &(ArgandCameraRigInput){.delta = {1, 1, 1}, .pan = false, .pivot = {0, 0, 0}, .locked = false}, &body, NULL) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(memcmp(&before, &body, sizeof(body)) == 0);
    CHECK(argand_camera_rig_init((ArgandCameraRigKind)9, &body, &bad) == ARGAND_RESULT_INVALID_ARGUMENT);
    return 0;
}

static int actions(void)
{
    ArgandCameraPose pose = {.position = {0, 0, 10}, .yaw = 0, .pitch = 0, .roll = 0};
    OK(argand_camera_turn(&pose, &(ArgandCameraTurn){.orbit = true, .target = {0, 0, 0}, .min_distance = .2, .pitch_min = -89, .pitch_max = 89}, 90, 100, NULL));
    CHECK(near(pose.pitch, 89, 0) && near(length(pose.position), 10, 1e-12));
    ArgandVec3 target = {0, 0, 0};
    pose = (ArgandCameraPose){.position = {0, 0, 10}, .yaw = 0, .pitch = 0, .roll = 0};
    OK(argand_camera_move(&pose, (ArgandVec3){1, 2, 3}, &target, NULL));
    CHECK(near_vec(pose.position, (ArgandVec3){1, 2, 7}, 1e-12) && near_vec(target, (ArgandVec3){1, 2, -3}, 1e-12));
    pose = (ArgandCameraPose){.position = {0, 0, 10}, .yaw = 0, .pitch = 0, .roll = 0};
    OK(argand_camera_dolly(&pose, (ArgandVec3){0, 0, 0}, 9.9, .25, 100, NULL));
    CHECK(near(pose.position.z, .25, 1e-12));
    const ArgandVec3 points[] = {{-4, -1, 0}, {4, 1, 0}};
    pose = (ArgandCameraPose){.position = {0, 0, 0}, .yaw = 0, .pitch = 0, .roll = 0};
    OK(argand_camera_fit(&pose, &(ArgandCameraFit){.points = points, .count = 2, .fov_degrees = 90, .width = 80, .height = 40, .padding = 1, .min_distance = 1}, &target, NULL));
    CHECK(near_vec(target, (ArgandVec3){0, 0, 0}, 0) && near(pose.position.z, 4, 1e-12));
    CHECK(argand_camera_fit(&pose, &(ArgandCameraFit){.points = points, .count = 0, .fov_degrees = 90, .width = 80, .height = 40, .padding = 1, .min_distance = 1}, &target, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* The pointer ray: the center at depth 10 is 10 units ahead; an offset
     * pointer lands on the plane at that forward depth. */
    pose = (ArgandCameraPose){.position = {1, 2, 3}, .yaw = 0, .pitch = 0, .roll = 0};
    ArgandVec3 point;
    OK(argand_camera_pointer_point(&pose, &(ArgandCameraPointer){.x = 40, .y = 12, .center_x = 40, .center_y = 12, .focal_x = 20, .focal_y = 10, .orthographic = false}, 10, NULL, &point));
    CHECK(near_vec(point, (ArgandVec3){1, 2, -7}, 1e-12));
    OK(argand_camera_pointer_point(&pose, &(ArgandCameraPointer){.x = 60, .y = 2, .center_x = 40, .center_y = 12, .focal_x = 20, .focal_y = 10, .orthographic = false}, 10, NULL, &point));
    CHECK(near_vec(point, (ArgandVec3){11, 12, -7}, 1e-12));
    OK(argand_camera_pointer_point(&pose, &(ArgandCameraPointer){.x = 60, .y = 2, .center_x = 40, .center_y = 12, .focal_x = 20, .focal_y = 10, .orthographic = true}, 10, NULL, &point));
    CHECK(near_vec(point, (ArgandVec3){2, 3, -7}, 1e-12));
    CHECK(argand_camera_pointer_point(&pose, &(ArgandCameraPointer){.x = 0, .y = 0, .center_x = 0, .center_y = 0, .focal_x = 0, .focal_y = 1, .orthographic = false}, 1, NULL, &point) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    return 0;
}

static int damping(void)
{
    const ArgandCameraPose a = {.position = {0, 0, 0}, .yaw = 170, .pitch = 0, .roll = 0}, b = {.position = {10, -4, 2}, .yaw = -170, .pitch = 30, .roll = 20};
    ArgandCameraPose once, half, twice;
    OK(argand_camera_pose_damp(&a, &b, 3, .2, &once));
    OK(argand_camera_pose_damp(&a, &b, 3, .1, &half));
    OK(argand_camera_pose_damp(&half, &b, 3, .1, &twice));
    CHECK(same_pose(once, twice, 1e-12));
    /* The short way across +-180: 170 toward -170 passes 180, never 0. */
    CHECK(once.yaw > 170 || once.yaw < -170);
    OK(argand_camera_pose_damp(&a, &b, 3, 60, &once));
    CHECK(same_pose(once, b, 1e-9));
    CHECK(argand_camera_pose_damp(&a, &b, -1, .1, &once) == ARGAND_RESULT_INVALID_ARGUMENT);

    ArgandCameraInertia one = {.velocity = {10, -6, 2}, .friction = 4}, two = one;
    ArgandVec3 d1, d2, d3;
    OK(argand_camera_inertia_step(&one, .5, &d1));
    OK(argand_camera_inertia_step(&two, .25, &d2));
    OK(argand_camera_inertia_step(&two, .25, &d3));
    CHECK(near_vec(d1, (ArgandVec3){d2.x + d3.x, d2.y + d3.y, d2.z + d3.z}, 1e-12));
    CHECK(near_vec(one.velocity, two.velocity, 1e-12) && near(one.velocity.x, 10 * exp(-2), 1e-12));
    ArgandCameraInertia free_flight = {.velocity = {2, 0, 0}, .friction = 0};
    OK(argand_camera_inertia_step(&free_flight, 3, &d1));
    CHECK(near(d1.x, 6, 0) && near(free_flight.velocity.x, 2, 0));
    return 0;
}

static int flight(void)
{
    const ArgandCameraPose origin = {.position = {0, 0, 0}, .yaw = -18, .pitch = 8, .roll = 12};
    /* Cruise: a step and a plan travel speed * t along forward. */
    const ArgandFlightStep cruise = {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 4000000, .speed = 5};
    ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = origin, .steps = &cruise, .step_count = 1};
    ArgandCameraPose pose;
    ArgandVec3 r, u, f;
    OK(argand_camera_pose_basis(&origin, NULL, &r, &u, &f));
    OK(argand_flight_pose(&plan, 2000000, NULL, &pose));
    CHECK(near_vec(pose.position, (ArgandVec3){f.x * 10, f.y * 10, f.z * 10}, 1e-12));
    OK(argand_flight_pose(&plan, 9000000, NULL, &pose));
    CHECK(near_vec(pose.position, (ArgandVec3){f.x * 20, f.y * 20, f.z * 20}, 1e-12));
    ArgandFlightPlan travel = {.kind = ARGAND_FLIGHT_PLAN_CRUISE, .origin = origin, .cruise_speed = 5};
    OK(argand_flight_pose(&travel, 2000000, NULL, &pose));
    CHECK(near_vec(pose.position, (ArgandVec3){f.x * 10, f.y * 10, f.z * 10}, 1e-12));

    /* A coordinated turn: yaw reaches its change, bank peaks at the middle. */
    const ArgandFlightStep turn = {.kind = ARGAND_FLIGHT_TURN, .duration_us = 18000000, .speed = 9, .degrees = -90,
                                   .bank = 32, .coordinated = true};
    plan.steps = &turn;
    OK(argand_flight_pose(&plan, 9000000, NULL, &pose));
    CHECK(near(pose.roll, 12 - 32, 1e-9) && near(pose.yaw, -63, 1e-9));
    OK(argand_flight_pose(&plan, 18000000, NULL, &pose));
    CHECK(near(pose.yaw, -108, 1e-9) && near(pose.roll, 12, 1e-9));
    /* The exact integral agrees with Simpson quadrature of the same rates. */
    ArgandFlightPlan eased = plan;
    eased.profile = ARGAND_FLIGHT_EASED;
    eased.quadrature = 512;
    ArgandCameraPose approx;
    OK(argand_flight_pose(&eased, 18000000, NULL, &approx));
    CHECK(near_vec(pose.position, approx.position, 1e-9));

    /* Steps chain: climb, roll, dive; continuity at the boundaries. */
    const ArgandFlightStep script[] = {
        {.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 9000000, .speed = 9, .degrees = 22},
        {.kind = ARGAND_FLIGHT_ROLL, .duration_us = 6000000, .speed = 9, .degrees = 60},
        {.kind = ARGAND_FLIGHT_DIVE, .duration_us = 12000000, .speed = 9, .degrees = 35}};
    plan.steps = script;
    plan.step_count = 3;
    ArgandCameraPose edge, after;
    OK(argand_flight_pose(&plan, 9000000, NULL, &edge));
    OK(argand_flight_pose(&plan, 9000001, NULL, &after));
    CHECK(near(edge.pitch, 30, 1e-9) && near_vec(edge.position, after.position, 1e-4));
    OK(argand_flight_pose(&plan, 27000000, NULL, &edge));
    OK(argand_flight_pose(&plan, 99000000, NULL, &after));
    CHECK(same_pose(edge, after, 0) && near(edge.pitch, -5, 1e-9) && near(edge.roll, 72, 1e-9));
    ArgandTimeUs total;
    OK(argand_flight_duration(&plan, &total));
    CHECK(total == 27000000);

    /* Eased orbit steps approach their radius around the target. */
    const ArgandFlightStep circle = {.kind = ARGAND_FLIGHT_ORBIT, .duration_us = 10000000, .target = {0, 0, 0},
                                     .radius = 6, .approach_rate = 5, .aim_rate = 8};
    ArgandFlightPlan around = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 0, 20}, .yaw = 0, .pitch = 0, .roll = 0}, .steps = &circle,
                               .step_count = 1, .profile = ARGAND_FLIGHT_EASED, .easing = ARGAND_SMOOTH};
    OK(argand_flight_pose(&around, 5000000, NULL, &pose));
    CHECK(near(hypot(pose.position.x, pose.position.z), 6, 1e-12));
    /* In the constant-rate profile an orbit step goes at constant rate: the radius approaches linearly. */
    around.profile = ARGAND_FLIGHT_CONSTANT_RATE;
    OK(argand_flight_pose(&around, 5000000, NULL, &pose));
    CHECK(near(hypot(pose.position.x, pose.position.z), 6, 1e-12));
    OK(argand_flight_pose(&around, 20000000, NULL, &pose));
    CHECK(near(hypot(pose.position.x, pose.position.z), 6, 1e-12) && pose.yaw >= -180 && pose.yaw < 180);
    around.profile = ARGAND_FLIGHT_EASED;
    /* Every easing the library has is a flight easing. */
    around.easing = ARGAND_BOUNCE_OUT;
    OK(argand_flight_pose(&around, 5000000, NULL, &pose));
    around.easing = ARGAND_CUBIC_IN_OUT;
    OK(argand_flight_pose(&around, 5000000, NULL, &pose));
    around.easing = (ArgandEasing)(ARGAND_BOUNCE_OUT + 1);
    CHECK(argand_flight_pose(&around, 5000000, NULL, &pose) == ARGAND_RESULT_INVALID_ARGUMENT);
    around.easing = ARGAND_SMOOTH;

    /* Orbit plans: constant radius, looking at the target; falling clamps. */
    ArgandFlightPlan orbit = {.kind = ARGAND_FLIGHT_PLAN_ORBIT, .origin = {.position = {0, 0, 30}, .yaw = 0, .pitch = 0, .roll = 0},
                              .orbit = {.law = ARGAND_FLIGHT_ORBIT_STABLE, .target = {0, 0, 0}, .period_seconds = 24, .radial_rate = 1.2, .min_radius = 2, .bank = 20, .bank_seconds = 0}};
    OK(argand_flight_pose(&orbit, 6000000, NULL, &pose));
    CHECK(near(length(pose.position), 30, 1e-12) && near(pose.roll, 20, 1e-12));
    OK(argand_camera_pose_basis(&pose, NULL, &r, &u, &f));
    CHECK(near_vec(f, (ArgandVec3){-pose.position.x / 30, -pose.position.y / 30, -pose.position.z / 30}, 1e-12));
    orbit.orbit.law = ARGAND_FLIGHT_ORBIT_FALLING;
    orbit.orbit.radial_rate = 30;
    OK(argand_flight_pose(&orbit, 60000000, NULL, &pose));
    CHECK(near(length(pose.position), 2, 1e-12));

    /* Manual control moves the origin and adds the turn to look. */
    plan.steps = &cruise;
    plan.step_count = 1;
    plan.look_pitch_min = -90;
    plan.look_pitch_max = 90;
    OK(argand_flight_manual(&plan, &(ArgandCameraPose){.position = {0, 0, 0}, .yaw = 0, .pitch = 0, .roll = 0}, &(ArgandCameraPose){.position = {1, 0, 0}, .yaw = 5, .pitch = 100, .roll = 0}));
    OK(argand_flight_pose(&plan, 0, NULL, &pose));
    CHECK(near_vec(pose.position, (ArgandVec3){1, 0, 0}, 0) && near(pose.yaw, -13, 1e-12) && pose.pitch == 90);

    /* Validation. */
    ArgandFlightStep bad = cruise;
    bad.speed = NAN;   /* a step of no duration is a jump, not a refusal: see instants() */
    plan.steps = &bad;
    CHECK(argand_flight_pose(&plan, 0, NULL, &pose) == ARGAND_RESULT_INVALID_ARGUMENT);
    plan.steps = &cruise;
    plan.quadrature = 3;
    plan.profile = ARGAND_FLIGHT_EASED;
    CHECK(argand_flight_pose(&plan, 0, NULL, &pose) == ARGAND_RESULT_INVALID_ARGUMENT);
    return 0;
}

/* ---- Combined manoeuvres and repeating plans, against references built
 * here: the basis from rotation matrices, the path by fine quadrature. */

static const double pi = 3.14159265358979323846;

/* Ry(-yaw) Rx(pitch) Rz(roll) applied to the stock right, up and forward. */
static void reference_basis(double yaw, double pitch, double roll, ArgandVec3 *r, ArgandVec3 *u, ArgandVec3 *f)
{
    const double y = -yaw * pi / 180, p = pitch * pi / 180, q = roll * pi / 180;
    const double Y[3][3] = {{cos(y), 0, sin(y)}, {0, 1, 0}, {-sin(y), 0, cos(y)}};
    const double X[3][3] = {{1, 0, 0}, {0, cos(p), -sin(p)}, {0, sin(p), cos(p)}};
    const double Z[3][3] = {{cos(q), -sin(q), 0}, {sin(q), cos(q), 0}, {0, 0, 1}};
    double YX[3][3], M[3][3];
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) {
        YX[i][j] = 0;
        for (int k = 0; k < 3; ++k) YX[i][j] += Y[i][k] * X[k][j];
    }
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) {
        M[i][j] = 0;
        for (int k = 0; k < 3; ++k) M[i][j] += YX[i][k] * Z[k][j];
    }
    *r = (ArgandVec3){M[0][0], M[1][0], M[2][0]};
    *u = (ArgandVec3){M[0][1], M[1][1], M[2][1]};
    *f = (ArgandVec3){-M[0][2], -M[1][2], -M[2][2]};
}

static bool basis_matches(const ArgandCameraPose *pose, double yaw, double pitch, double roll, double tolerance)
{
    ArgandVec3 r, u, f, er, eu, ef;
    if (argand_camera_pose_basis(pose, NULL, &r, &u, &f) != ARGAND_RESULT_OK) return false;
    reference_basis(yaw, pitch, roll, &er, &eu, &ef);
    return near_vec(r, er, tolerance) && near_vec(u, eu, tolerance) && near_vec(f, ef, tolerance);
}

/* Where speed carries a camera whose yaw and pitch change linearly from
 * (yaw, pitch) by (dy, dp) degrees over seconds: Simpson's rule, 20000 intervals. */
static ArgandVec3 reference_path(ArgandVec3 from, double yaw, double pitch, double dy, double dp, double speed, double seconds)
{
    enum { N = 20000 };
    ArgandVec3 sum = {0, 0, 0};
    for (int i = 0; i <= N; ++i) {
        const double s = (double)i / N, y = (yaw + dy * s) * pi / 180, p = (pitch + dp * s) * pi / 180;
        const double w = i == 0 || i == N ? 1 : (i & 1) ? 4 : 2;
        sum.x += w * sin(y) * cos(p);
        sum.y += w * sin(p);
        sum.z -= w * cos(y) * cos(p);
    }
    const double k = speed * seconds / (3.0 * N);
    return (ArgandVec3){from.x + sum.x * k, from.y + sum.y * k, from.z + sum.z * k};
}

static int combined(void)
{
    ArgandCameraPose pose;
    /* A turn at a fixed climb angle is a helix: two turns of yaw at pitch 20,
     * rolling twice round as it goes. */
    const ArgandFlightStep spiral = {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 8000000, .speed = 10, .yaw = 720, .roll = 720};
    const ArgandCameraPose start = {.position = {3, -1, 2}, .yaw = 25, .pitch = 20, .roll = 0};
    ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = start, .steps = &spiral, .step_count = 1};
    const double w = 720.0 / 8 * pi / 180, vh = 10 * cos(20 * pi / 180), vy = 10 * sin(20 * pi / 180), y0 = 25 * pi / 180;
    for (int i = 0; i <= 16; ++i) {
        const double t = i * .5;
        OK(argand_flight_pose(&plan, (ArgandTimeUs)(t * 1e6), NULL, &pose));
        const ArgandVec3 helix = {3 + vh / w * (cos(y0) - cos(y0 + w * t)), -1 + vy * t, 2 - vh / w * (sin(y0 + w * t) - sin(y0))};
        CHECK(near_vec(pose.position, helix, 1e-12));
        /* On the cylinder about the axis through the turn's centre. */
        CHECK(near(hypot(pose.position.x - (3 + vh / w * cos(y0)), pose.position.z - (2 + vh / w * sin(y0))), vh / w, 1e-12));
        CHECK(near(pose.pitch, 20, 1e-12) && basis_matches(&pose, 25 + 90 * t, 20, 90 * t, 1e-12));
    }
    CHECK(near(pose.position.x, 3, 1e-12) && near(pose.position.z, 2, 1e-12));   /* two whole turns */

    /* A climbing coordinated turn with a 720 degree roll: yaw, pitch, roll
     * and the bank at once. At the quarter points the orientation is
     * Ry Rx Rz of yaw 10 + 90 u, pitch -5 + 30 u and roll 720 u + 25 sin(pi u). */
    const ArgandFlightStep acrobatic = {.kind = ARGAND_FLIGHT_TURN, .duration_us = 12000000, .speed = 9, .degrees = 90, .pitch = 30,
                                        .roll = 720, .bank = 25, .coordinated = true};
    plan = (ArgandFlightPlan){.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {1, 2, 3}, .yaw = 10, .pitch = -5, .roll = 0},
                              .steps = &acrobatic, .step_count = 1};
    ArgandFlightPlan eased = plan;
    eased.profile = ARGAND_FLIGHT_EASED;
    eased.quadrature = 2048;
    for (int q = 0; q <= 4; ++q) {
        const double u = q / 4.0, yaw = 10 + 90 * u, pitch = -5 + 30 * u, roll = 720 * u + 25 * sin(pi * u);
        OK(argand_flight_pose(&plan, (ArgandTimeUs)(12000000 * u), NULL, &pose));
        CHECK(basis_matches(&pose, yaw, pitch, roll, 1e-12));
        CHECK(near_vec(pose.position, reference_path((ArgandVec3){1, 2, 3}, 10, -5, 90 * u, 30 * u, 9, 12 * u), 1e-11));
        CHECK(near(argand_camera_wrap_degrees(pose.roll - roll), 0, 1e-9) && near(pose.yaw, argand_camera_wrap_degrees(yaw), 1e-9));
        /* The eased profile at linear rates is the same flight to quadrature accuracy. */
        ArgandCameraPose approx;
        OK(argand_flight_pose(&eased, (ArgandTimeUs)(12000000 * u), NULL, &approx));
        CHECK(basis_matches(&approx, yaw, pitch, roll, 1e-12) && near(approx.roll, roll, 1e-9));
        CHECK(near_vec(approx.position, pose.position, 1e-9));
    }
    /* The whole roll is there: halfway it is 360 plus the bank, upright. */
    OK(argand_flight_pose(&eased, 6000000, NULL, &pose));
    CHECK(near(pose.roll, 385, 1e-9));
    /* An eased flight shapes all three angles with its easing. */
    eased.easing = ARGAND_SMOOTH;
    OK(argand_flight_pose(&eased, 3000000, NULL, &pose));
    const double s = .25 * .25 * (3 - 2 * .25);
    CHECK(near(pose.yaw, 10 + 90 * s, 1e-9) && near(pose.pitch, -5 + 30 * s, 1e-9) &&
          near(pose.roll, 720 * s + 25 * sin(pi / 4), 1e-9));

    /* Pitch through the vertical is a loop: 360 degrees of pitch at speed
     * 2 pi over 4 s is a vertical circle of radius 4, upside down at the top. */
    const ArgandFlightStep loop = {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 4000000, .speed = 2 * pi, .pitch = 360};
    plan = (ArgandFlightPlan){.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 0, 0}, .yaw = 0, .pitch = 0, .roll = 0},
                              .steps = &loop, .step_count = 1};
    for (int q = 0; q <= 4; ++q) {
        OK(argand_flight_pose(&plan, (ArgandTimeUs)(q * 1000000), NULL, &pose));
        CHECK(near_vec(pose.position, (ArgandVec3){0, 4 * (1 - cos(q * pi / 2)), -4 * sin(q * pi / 2)}, 1e-12));
        CHECK(near(pose.pitch, 90 * q, 1e-12) && basis_matches(&pose, 0, 90 * q, 0, 1e-12));
    }
    OK(argand_flight_pose(&plan, 2000000, NULL, &pose));
    ArgandVec3 r, u, f;
    OK(argand_camera_pose_basis(&pose, NULL, &r, &u, &f));
    CHECK(near_vec(u, (ArgandVec3){0, -1, 0}, 1e-15) && near_vec(f, (ArgandVec3){0, 0, 1}, 1e-15));
    /* An eased plan clamps the pitch, so it cannot loop. */
    plan.profile = ARGAND_FLIGHT_EASED;
    plan.pitch_min = -60;
    plan.pitch_max = 60;
    OK(argand_flight_pose(&plan, 3000000, NULL, &pose));
    CHECK(pose.pitch == 60);

    /* Steps chain with combined angles: each starts where the last ended. */
    const ArgandFlightStep chain[] = {
        {.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 3000000, .speed = 6, .degrees = 20, .yaw = 45, .roll = 90},
        {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 4000000, .speed = 8, .yaw = -60, .pitch = -20, .roll = -90, .bank = 30, .coordinated = true},
        {.kind = ARGAND_FLIGHT_ROLL, .duration_us = 2000000, .speed = 5, .degrees = 360, .yaw = 30, .bank = 15, .coordinated = true}};
    plan = (ArgandFlightPlan){.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 5, 0}, .yaw = 0, .pitch = 0, .roll = 0},
                              .steps = chain, .step_count = 3};
    static const ArgandTimeUs edges[] = {3000000, 7000000};
    static const double at_edge[][3] = {{45, 20, 90}, {-15, 0, 0}};
    for (int profile = 0; profile < 2; ++profile) {
        plan.profile = profile ? ARGAND_FLIGHT_EASED : ARGAND_FLIGHT_CONSTANT_RATE;
        plan.quadrature = 256;
        for (int e = 0; e < 2; ++e) {
            ArgandCameraPose before, edge, after;
            OK(argand_flight_pose(&plan, edges[e] - 1, NULL, &before));
            OK(argand_flight_pose(&plan, edges[e], NULL, &edge));
            OK(argand_flight_pose(&plan, edges[e] + 1, NULL, &after));
            CHECK(near_vec(before.position, edge.position, 1e-5) && near_vec(after.position, edge.position, 1e-5));
            CHECK(basis_matches(&edge, at_edge[e][0], at_edge[e][1], at_edge[e][2], 1e-9));
            CHECK(basis_matches(&before, at_edge[e][0], at_edge[e][1], at_edge[e][2], 1e-4) &&
                  basis_matches(&after, at_edge[e][0], at_edge[e][1], at_edge[e][2], 1e-4));
        }
    }
    /* The first step's path, then the second's from where it ended. */
    plan.profile = ARGAND_FLIGHT_CONSTANT_RATE;
    ArgandCameraPose first;
    OK(argand_flight_pose(&plan, 3000000, NULL, &first));
    CHECK(near_vec(first.position, reference_path((ArgandVec3){0, 5, 0}, 0, 0, 45, 20, 6, 3), 1e-11));
    OK(argand_flight_pose(&plan, 5000000, NULL, &pose));
    CHECK(near_vec(pose.position, reference_path(first.position, 45, 20, -30, -10, 8, 2), 1e-11));
    /* The cruise turns left by its yaw and banks left: roll -45 halfway, less 30 of bank. */
    CHECK(basis_matches(&pose, 15, 10, 45 - 30, 1e-9));
    /* The roll with yaw banks too, on top of its own roll. */
    OK(argand_flight_pose(&plan, 8000000, NULL, &pose));
    CHECK(basis_matches(&pose, 0, 0, 180 + 15, 1e-9));
    /* An eased coordinated step banks by bank as given, whatever way it turns, as in 2.0.2.
     * The golden test pins the whole table; a left turn that leans left takes a negative bank. */
    for (int i = 0; i < 3; ++i) {
        const ArgandFlightStep left = {.kind = ARGAND_FLIGHT_TURN, .duration_us = 8000000, .speed = 4, .degrees = -90,
                                       .bank = i == 2 ? -32 : 32, .coordinated = true};
        ArgandFlightPlan banking = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .steps = &left, .step_count = 1, .profile = ARGAND_FLIGHT_EASED};
        OK(argand_flight_pose(&banking, 4000000, NULL, &pose));
        CHECK(near(pose.roll, i == 2 ? -32 : 32, 1e-9) && near(pose.yaw, -45, 1e-9));
    }

    /* An orbit step takes yaw, pitch and roll too: they turn the view away from
     * the target over the step (a roll rolls the view) and move nothing. */
    ArgandFlightStep orbit = {.kind = ARGAND_FLIGHT_ORBIT, .duration_us = 1000000, .radius = 4, .degrees = 90, .yaw = 20, .pitch = -10, .roll = 40};
    ArgandFlightStep plain = orbit;
    plain.yaw = plain.pitch = plain.roll = 0;
    ArgandFlightPlan around = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 0, 9}}, .steps = &orbit, .step_count = 1,
                               .profile = ARGAND_FLIGHT_EASED};
    ArgandFlightPlan aimed = around;
    aimed.steps = &plain;
    for (int q = 0; q <= 4; ++q) {
        ArgandCameraPose turned, looking;
        OK(argand_flight_pose(&around, q * 250000, NULL, &turned));
        OK(argand_flight_pose(&aimed, q * 250000, NULL, &looking));
        CHECK(same_pose(turned, looking, 1e300) && memcmp(&turned.position, &looking.position, sizeof turned.position) == 0);
        CHECK(near(turned.yaw, looking.yaw + 5 * q, 1e-12) && near(turned.pitch, looking.pitch - 2.5 * q, 1e-12) &&
              near(turned.roll, looking.roll + 10 * q, 1e-12));
    }
    /* The pitch clamp holds the view of an orbit too. */
    around.pitch_min = -5;
    around.pitch_max = 5;
    OK(argand_flight_pose(&around, 1000000, NULL, &pose));
    CHECK(pose.pitch == -5);
    ArgandFlightStep bad = chain[0];
    plan.steps = &bad;
    plan.step_count = 1;
    for (int k = 0; k < 3; ++k) {
        bad = chain[0];
        *(k == 0 ? &bad.yaw : k == 1 ? &bad.pitch : &bad.roll) = INFINITY;
        CHECK(argand_flight_pose(&plan, 0, NULL, &pose) == ARGAND_RESULT_INVALID_ARGUMENT);
        *(k == 0 ? &bad.yaw : k == 1 ? &bad.pitch : &bad.roll) = NAN;
        CHECK(argand_flight_pose(&plan, 0, NULL, &pose) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    return 0;
}

static bool same_flight(ArgandCameraPose a, ArgandCameraPose b, double tolerance)
{
    ArgandVec3 ra, ua, fa, rb, ub, fb;
    argand_camera_pose_basis(&a, NULL, &ra, &ua, &fa);
    argand_camera_pose_basis(&b, NULL, &rb, &ub, &fb);
    const double scale = 1 + length(a.position);
    return near_vec(a.position, b.position, tolerance * scale) && near_vec(ra, rb, tolerance) &&
           near_vec(ua, ub, tolerance) && near_vec(fa, fb, tolerance);
}

/* A pass is a rigid motion; the n-th pass is the first moved n times. This
 * is that, done the slow way: the motion taking the origin's basis to the
 * end's is built as a matrix and applied by multiplying n times, in plain
 * C arithmetic. */
typedef struct Rigid {
    double r[3][3];
    ArgandVec3 t;
} Rigid;

static ArgandVec3 matrix_apply(const double m[3][3], ArgandVec3 v)
{
    return (ArgandVec3){m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
                        m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
}

/* The pose of a plan that repeats at elapsed, from the same plan played once
 * (its last pose holds after the steps) and the rigid motion applied
 * `passes` times. */
static int reference_repeat(const ArgandFlightPlan *plan, ArgandTimeUs period, ArgandTimeUs elapsed, ArgandCameraPose *out, ArgandVec3 basis[3])
{
    ArgandFlightPlan once = *plan;
    once.repeat = false;
    ArgandCameraPose end, c;
    OK(argand_flight_pose(&once, period, NULL, &end));
    OK(argand_flight_pose(&once, elapsed % period, NULL, &c));
    ArgandVec3 b0[3], b1[3], bc[3];
    OK(argand_camera_pose_basis(&once.origin, NULL, &b0[0], &b0[1], &b0[2]));
    OK(argand_camera_pose_basis(&end, NULL, &b1[0], &b1[1], &b1[2]));
    OK(argand_camera_pose_basis(&c, NULL, &bc[0], &bc[1], &bc[2]));
    double q[3][3] = {{0}};
    for (int k = 0; k < 3; ++k) {
        const double u[3] = {b0[k].x, b0[k].y, b0[k].z}, v[3] = {b1[k].x, b1[k].y, b1[k].z};
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) q[i][j] += v[i] * u[j];
    }
    const ArgandVec3 d = sub(end.position, once.origin.position);
    Rigid t = {.r = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, .t = {0, 0, 0}};
    for (ArgandTimeUs k = 0; k < elapsed / period; ++k) {
        const ArgandVec3 moved = matrix_apply(t.r, d);
        t.t = (ArgandVec3){t.t.x + moved.x, t.t.y + moved.y, t.t.z + moved.z};
        double next[3][3];
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) {
            next[i][j] = 0;
            for (int m = 0; m < 3; ++m) next[i][j] += t.r[i][m] * q[m][j];
        }
        memcpy(t.r, next, sizeof next);
    }
    const ArgandVec3 off = matrix_apply(t.r, sub(c.position, once.origin.position));
    *out = c;
    out->position = (ArgandVec3){once.origin.position.x + t.t.x + off.x, once.origin.position.y + t.t.y + off.y,
                                 once.origin.position.z + t.t.z + off.z};
    for (int k = 0; k < 3; ++k) basis[k] = matrix_apply(t.r, bc[k]);
    return 0;
}

/* The pose has the position and orientation of the reference. */
static bool matches_reference(const ArgandCameraPose *pose, const ArgandCameraPose *ref, const ArgandVec3 basis[3], double tolerance)
{
    ArgandVec3 r, u, f;
    if (argand_camera_pose_basis(pose, NULL, &r, &u, &f) != ARGAND_RESULT_OK) return false;
    return near_vec(pose->position, ref->position, tolerance * (1 + length(ref->position))) && near_vec(r, basis[0], tolerance) &&
           near_vec(u, basis[1], tolerance) && near_vec(f, basis[2], tolerance);
}

static bool canonical(const ArgandCameraPose *p)
{
    return p->yaw >= -180 && p->yaw < 180 && p->roll >= -180 && p->roll < 180 && p->pitch >= -90 && p->pitch <= 90;
}

/* A deliberately coarse sine (Bhaskara's rational approximation, 2e-3 off). */
static double coarse_sine(void *user, double degrees)
{
    (void)user;
    double x = fmod(degrees, 360);
    if (x < 0) x += 360;
    const double sign = x >= 180 ? -1 : 1;
    if (x >= 180) x -= 180;
    return sign * 4 * x * (180 - x) / (40500 - x * (180 - x));
}
static double coarse_cosine(void *user, double degrees) { return coarse_sine(user, degrees + 90); }

static int repeating(void)
{
    /* One pass: net yaw 75, net pitch 0, two and a half rolls less a half. */
    const ArgandFlightStep pass[] = {
        {.kind = ARGAND_FLIGHT_TURN, .duration_us = 3000000, .speed = 7, .degrees = 50, .pitch = 25, .roll = 360, .bank = 20, .coordinated = true},
        {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 2500000, .speed = 9, .yaw = 37, .pitch = -25, .roll = 360},
        {.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 1500000, .speed = 6, .degrees = 10, .yaw = -12},
        {.kind = ARGAND_FLIGHT_DIVE, .duration_us = 1000000, .speed = 6, .degrees = 10}};
    enum { PASS = 4, UNROLLED = 2000 };
    static ArgandFlightStep unrolled[PASS * UNROLLED];
    for (size_t i = 0; i < PASS * UNROLLED; ++i) unrolled[i] = pass[i % PASS];
    const ArgandTimeUs period = 8000000;
    const ArgandCameraPose origin = {.position = {2, 3, -4}, .yaw = 15, .pitch = 5, .roll = -10};
    for (int profile = 0; profile < 2; ++profile) {
        ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = origin, .steps = pass, .step_count = PASS, .repeat = true,
                                 .profile = profile ? ARGAND_FLIGHT_EASED : ARGAND_FLIGHT_CONSTANT_RATE, .easing = ARGAND_SMOOTH,
                                 .quadrature = 64, .pitch_min = -70, .pitch_max = 70};
        /* This pass ends level and upright (a whole number of rolls), so playing the
         * steps again from where they ended is the same flight as moving the pass. */
        ArgandFlightPlan brute = plan;
        brute.repeat = false;
        brute.steps = unrolled;
        brute.step_count = PASS * UNROLLED;
        ArgandTimeUs d;
        OK(argand_flight_duration(&plan, &d));
        CHECK(d == period);
        for (ArgandTimeUs k = 0; k < 60; ++k) {
            static const ArgandTimeUs within[] = {0, 1, 2777777, 5500000, 7999999};
            for (size_t i = 0; i < 5; ++i) {
                ArgandCameraPose a, b;
                OK(argand_flight_pose(&plan, k * period + within[i], NULL, &a));
                OK(argand_flight_pose(&brute, k * period + within[i], NULL, &b));
                CHECK(same_flight(a, b, 1e-9) && canonical(&a));
            }
        }
        /* Far on: 1999 passes and a bit. */
        ArgandCameraPose a, b;
        OK(argand_flight_pose(&plan, 1999 * period + 1234567, NULL, &a));
        OK(argand_flight_pose(&brute, 1999 * period + 1234567, NULL, &b));
        CHECK(same_flight(a, b, 1e-9));
        /* Continuous across a seam, so a trail an exposure long crosses it smoothly. */
        ArgandCameraPose before, after;
        OK(argand_flight_pose(&plan, 37 * period - 1, NULL, &before));
        OK(argand_flight_pose(&plan, 37 * period + 1, NULL, &after));
        CHECK(same_flight(before, after, 1e-5));
        /* Eleven days on the pose is still a pose of the flight, its angles in range. */
        OK(argand_flight_pose(&plan, 1000000000000u, NULL, &a));
        CHECK(isfinite(a.position.x) && isfinite(a.position.y) && isfinite(a.position.z) && canonical(&a));
        /* Without repeat the last pose holds. */
        plan.repeat = false;
        OK(argand_flight_pose(&plan, period, NULL, &a));
        OK(argand_flight_pose(&plan, 5 * period, NULL, &b));
        CHECK(same_pose(a, b, 0));
    }

    /* A loop a pass: the angles the flight reports are the orientation's own,
     * in range, and the orientation is continuous across every seam. */
    const ArgandFlightStep looping[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 2000000, .speed = 5, .pitch = 360, .roll = 90},
                                        {.kind = ARGAND_FLIGHT_TURN, .duration_us = 2000000, .speed = 5, .degrees = 120}};
    ArgandFlightStep looped[2 * 20];
    for (size_t i = 0; i < 40; ++i) looped[i] = looping[i % 2];
    for (int profile = 0; profile < 2; ++profile) {
        ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = origin, .steps = looping, .step_count = 2, .repeat = true,
                                 .profile = profile ? ARGAND_FLIGHT_EASED : ARGAND_FLIGHT_CONSTANT_RATE};
        for (ArgandTimeUs t = 0; t < 80000000; t += 1300000) {
            ArgandCameraPose a, ref;
            ArgandVec3 basis[3];
            OK(argand_flight_pose(&plan, t, NULL, &a));
            CHECK(reference_repeat(&plan, 4000000, t, &ref, basis) == 0 && matches_reference(&a, &ref, basis, 1e-9));
            CHECK(canonical(&a));
            if (t) {   /* no jump in the orientation or the position over a microsecond, anywhere */
                ArgandCameraPose before;
                OK(argand_flight_pose(&plan, t - 1, NULL, &before));
                CHECK(same_flight(before, a, 1e-4));
            }
        }
    }
    /* With no net yaw the passes line up along a straight line. */
    const ArgandFlightStep straight[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 1000000, .speed = 3, .yaw = 40},
                                         {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 1000000, .speed = 3, .yaw = -40}};
    ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = origin, .steps = straight, .step_count = 2, .repeat = true};
    ArgandCameraPose one, many;
    OK(argand_flight_pose(&plan, 2000000, NULL, &one));
    OK(argand_flight_pose(&plan, 2000000000, NULL, &many));
    const ArgandVec3 step = sub(one.position, origin.position);
    CHECK(near_vec(sub(many.position, origin.position), (ArgandVec3){step.x * 1000, step.y * 1000, step.z * 1000}, 1e-9));

    /* A pass need not end at the pitch it began with. A pass that climbs 10
     * degrees at speed 3 for a second, again and again, is a vertical circle of
     * radius 3 / (10 degrees a second) in the plane of its heading. */
    const ArgandFlightStep climbing[] = {{.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 1000000, .speed = 3, .degrees = 10}};
    ArgandCameraPose pose;
    plan = (ArgandFlightPlan){.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = origin, .steps = climbing, .step_count = 1, .repeat = true};
    for (int profile = 0; profile < 2; ++profile) {
        plan.profile = profile ? ARGAND_FLIGHT_EASED : ARGAND_FLIGHT_CONSTANT_RATE;
        plan.quadrature = 256;
        for (ArgandTimeUs t = 0; t < 400000000; t += 31700000) {
            OK(argand_flight_pose(&plan, t, NULL, &pose));
            const double radius = 3 / (10 * pi / 180), angle = (5 + 10 * (t / 1e6)) * pi / 180;
            const double along = radius * (sin(angle) - sin(5 * pi / 180)), up = radius * (cos(5 * pi / 180) - cos(angle));
            const double yaw = 15 * pi / 180;
            CHECK(near_vec(pose.position, (ArgandVec3){2 + along * sin(yaw), 3 + up, -4 - along * cos(yaw)}, 1e-7 * (1 + t / 1e6)) &&
                  canonical(&pose));
            /* The pitch reported is the angle of the heading over the horizon, whichever way up the camera is. */
            const double turned = argand_camera_wrap_degrees(5 + 10 * (t / 1e6));
            CHECK(near(pose.pitch, fabs(turned) > 90 ? (turned > 0 ? 180 - turned : -180 - turned) : turned, 1e-6));
        }
    }
    plan.repeat = false;   /* once, the pitch goes on and the last pose holds */
    OK(argand_flight_pose(&plan, 5000000, NULL, &pose));
    CHECK(near(pose.pitch, 15, 1e-9));

    /* Any pass, against the motion applied pass by pass: one that ends rolled and nose
     * up, one a half turn about an axis (the reference's worst case for an axis taken from the
     * skew part), one turning about nearly nothing, and a pass of eased orbit steps whose target
     * the motion carries. Over two thousand passes, which for a pass this short is hours. */
    const ArgandFlightStep rolled[] = {
        {.kind = ARGAND_FLIGHT_TURN, .duration_us = 2000000, .speed = 8, .degrees = 60, .pitch = 14, .roll = 90, .bank = 25, .coordinated = true},
        {.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 1000000, .speed = 5, .degrees = 8}};
    const ArgandFlightStep half_turn[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 3000000, .speed = 4, .yaw = 180}};
    const ArgandFlightStep half_loop[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 3000000, .speed = 4, .pitch = 180}};
    const ArgandFlightStep nearly[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 3000000, .speed = 4, .yaw = 1e-7, .pitch = 2e-7, .roll = 1e-7}};
    const ArgandFlightStep orbiting[] = {
        {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 1000000, .speed = 5},
        {.kind = ARGAND_FLIGHT_ORBIT, .duration_us = 3000000, .target = {0, 3, -20}, .radius = 12, .approach_rate = 1, .aim_rate = 2,
         .degrees = 100, .yaw = 20, .pitch = -10, .roll = 40}};
    const ArgandFlightStep half_roll[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 3000000, .speed = 4, .roll = 180}};
    /* A pass whose rotation is a half turn about each of the three world axes takes each of the
     * quaternion's four cases; with the origin turned, about slanted axes. */
    const struct { const ArgandFlightStep *steps; size_t count; ArgandTimeUs period; int eased; int upright; } cases[] = {
        {rolled, 2, 3000000, 0, 0}, {rolled, 2, 3000000, 1, 0}, {half_turn, 1, 3000000, 0, 0}, {half_loop, 1, 3000000, 0, 0},
        {half_loop, 1, 3000000, 1, 0}, {nearly, 1, 3000000, 0, 0}, {orbiting, 2, 4000000, 1, 0},
        {half_turn, 1, 3000000, 0, 1}, {half_loop, 1, 3000000, 0, 1}, {half_roll, 1, 3000000, 0, 1}, {half_roll, 1, 3000000, 1, 0},
        {nearly, 1, 3000000, 1, 1}};
    for (size_t c = 0; c < sizeof cases / sizeof *cases; ++c) {
        plan = (ArgandFlightPlan){.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {1, -2, 3}, .yaw = -40, .pitch = 12, .roll = 30},
                                  .steps = cases[c].steps, .step_count = cases[c].count, .repeat = true,
                                  .profile = cases[c].eased ? ARGAND_FLIGHT_EASED : ARGAND_FLIGHT_CONSTANT_RATE, .easing = ARGAND_SMOOTH, .quadrature = 64};
        if (cases[c].upright) plan.origin = (ArgandCameraPose){.position = {1, -2, 3}};
        for (ArgandTimeUs k = 0; k < 2000; k += k < 30 ? 1 : 97) {
            for (ArgandTimeUs within = 0; within < cases[c].period; within += cases[c].period / 3 + 1) {
                const ArgandTimeUs t = k * cases[c].period + within;
                ArgandCameraPose a, ref;
                ArgandVec3 basis[3];
                OK(argand_flight_pose(&plan, t, NULL, &a));
                CHECK(reference_repeat(&plan, cases[c].period, t, &ref, basis) == 0);
                if (!matches_reference(&a, &ref, basis, 1e-9)) {
                    fprintf(stderr, "camera rig: case %zu pass %llu +%llu differs from the passes played in turn\n", c,
                            (unsigned long long)k, (unsigned long long)within);
                    return 1;
                }
                CHECK(canonical(&a));
            }
        }
        /* A pass is one period long, however far on. */
        ArgandTimeUs d;
        OK(argand_flight_duration(&plan, &d));
        CHECK(d == cases[c].period);
    }

    /* Hours of an eased pass that turns 360 degrees and rolls twice: the angles stay in
     * range, where they used to grow without bound, and the pose is the first pass's moved. */
    const ArgandFlightStep spin[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 17000000, .speed = 6, .yaw = 360, .roll = 720, .pitch = 0}};
    plan = (ArgandFlightPlan){.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = origin, .steps = spin, .step_count = 1, .repeat = true,
                              .profile = ARGAND_FLIGHT_EASED, .easing = ARGAND_SMOOTH, .quadrature = 128};
    for (ArgandTimeUs hour = 0; hour <= 300; hour += 100) {
        OK(argand_flight_pose(&plan, hour * 211 * 17000000u + 8500000, NULL, &pose));  /* an hour is 211 passes */
        CHECK(canonical(&pose));
        ArgandCameraPose first;
        plan.repeat = false;
        OK(argand_flight_pose(&plan, 8500000, NULL, &first));
        plan.repeat = true;
        CHECK(near(argand_camera_wrap_degrees(pose.yaw - first.yaw), 0, 1e-6) && near(argand_camera_wrap_degrees(pose.roll - first.roll), 0, 1e-6));
    }

    /* A cruise or orbit plan goes on for ever; repeat adds nothing, and is no mistake. */
    ArgandFlightPlan cruise = {.kind = ARGAND_FLIGHT_PLAN_CRUISE, .origin = origin, .cruise_speed = 4, .repeat = true};
    ArgandCameraPose other;
    OK(argand_flight_pose(&cruise, 7000000, NULL, &pose));
    cruise.repeat = false;
    OK(argand_flight_pose(&cruise, 7000000, NULL, &other));
    CHECK(same_pose(pose, other, 0));
    ArgandFlightPlan orbit = {.kind = ARGAND_FLIGHT_PLAN_ORBIT, .origin = {.position = {0, 0, 30}}, .repeat = true,
                              .orbit = {.target = {0, 0, 0}, .period_seconds = 10}};
    OK(argand_flight_pose(&orbit, 3000000, NULL, &pose));
    orbit.repeat = false;
    OK(argand_flight_pose(&orbit, 3000000, NULL, &other));
    CHECK(same_pose(pose, other, 0));

    /* A coarse math, 1.6e-3 off in its sine and cosine, in the pass and the bases the
     * composition is read from. The seam between two passes has no more of a jump in
     * position than a microsecond of flight (the composition agrees with itself), and
     * none in orientation beyond the math's own error. */
    const ArgandMath coarse = {.sine = coarse_sine, .cosine = coarse_cosine, .user = NULL};
    double error = 0;
    for (int x = 0; x < 720; ++x) error = fmax(error, fabs(coarse_sine(NULL, x) - sin(x * pi / 180)));
    CHECK(error > 1e-3 && error < 2e-3);
    const ArgandFlightStep arc[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 4000000, .speed = 10, .yaw = 100, .pitch = 30, .roll = 90}};
    plan = (ArgandFlightPlan){.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = origin, .steps = arc, .step_count = 1, .repeat = true};
    for (ArgandTimeUs k = 1; k < 4000; k += 331) {
        ArgandCameraPose before, after;
        OK(argand_flight_pose(&plan, k * 4000000 - 1, &coarse, &before));
        OK(argand_flight_pose(&plan, k * 4000000, &coarse, &after));
        CHECK(length(sub(before.position, after.position)) < 2e-5);
        ArgandVec3 r, u, f, r2, u2, f2;
        OK(argand_camera_pose_basis(&before, &coarse, &r, &u, &f));
        OK(argand_camera_pose_basis(&after, &coarse, &r2, &u2, &f2));
        CHECK(length(sub(f, f2)) < error && length(sub(r, r2)) < error && length(sub(u, u2)) < error);
    }
    return 0;
}

/* No size of angle changes the answer: a yaw before an orbit step reduces to the pose of the
 * same yaw a whole number of turns smaller, in either profile, and a yaw too big to carry a
 * fraction of a degree is left as it is. */
static int huge_angles(void)
{
    for (int profile = 0; profile < 2; ++profile) {
        for (int k = 0; k < 4; ++k) {
            const double turns = k == 0 ? 3 : k == 1 ? 1e5 : k == 2 ? 1e6 + 7 : -2777777;
            const ArgandFlightStep orbit[] = {{.kind = ARGAND_FLIGHT_ORBIT, .duration_us = 2000000, .target = {0, 0, 0}, .radius = 6}};
            ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {7, 3, 20}}, .steps = orbit, .step_count = 1,
                                     .profile = profile ? ARGAND_FLIGHT_EASED : ARGAND_FLIGHT_CONSTANT_RATE};
            ArgandCameraPose reduced, big;
            OK(argand_flight_pose(&plan, 700000, NULL, &reduced));
            plan.origin.yaw = 360 * turns;
            OK(argand_flight_pose(&plan, 700000, NULL, &big));
            CHECK(near(argand_camera_wrap_degrees(big.yaw - reduced.yaw), 0, 1e-5) && near_vec(big.position, reduced.position, 1e-9) &&
                  near(big.pitch, reduced.pitch, 0) && near(big.roll, reduced.roll, 0));
        }
        /* 1e300 has no fraction of a degree: the turn off the target is lost in it, and the answer is that yaw. */
        const ArgandFlightStep orbit[] = {{.kind = ARGAND_FLIGHT_ORBIT, .duration_us = 2000000, .target = {0, 0, 0}, .radius = 6}};
        ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 0, 20}, .yaw = 1e300}, .steps = orbit, .step_count = 1,
                                 .profile = profile ? ARGAND_FLIGHT_EASED : ARGAND_FLIGHT_CONSTANT_RATE};
        ArgandCameraPose pose;
        OK(argand_flight_pose(&plan, 1000000, NULL, &pose));
        CHECK(profile ? pose.yaw == 1e300 : fabs(pose.yaw) <= 180);
        plan.origin.yaw = 1.7e308;
        const ArgandResult r = argand_flight_pose(&plan, 1000000, NULL, &pose);
        CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_OUT_OF_RANGE);
    }
    /* The turn of exactly half a circle is 180, not -180, at a magnitude the loops took one turn at a time. */
    const ArgandFlightStep behind[] = {{.kind = ARGAND_FLIGHT_ORBIT, .duration_us = 1000000, .target = {0, 0, 0}, .radius = 6}};
    for (int profile = 0; profile < 2; ++profile) {
        const ArgandFlightPlan opposite = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 0, -6}, .yaw = 0}, .steps = behind, .step_count = 1,
                                           .profile = profile ? ARGAND_FLIGHT_EASED : ARGAND_FLIGHT_CONSTANT_RATE};
        ArgandCameraPose pose;
        OK(argand_flight_pose(&opposite, 1000000, NULL, &pose));
        CHECK(near(fabs(pose.yaw), 180, 1e-6));
    }
    return 0;
}

/* The largest step of the forward vector between samples of a plan, dt microseconds apart. */
static double forward_jump(const ArgandFlightPlan *plan, ArgandTimeUs from, ArgandTimeUs to, ArgandTimeUs dt)
{
    double worst = 0;
    ArgandVec3 last = {0, 0, 0};
    for (ArgandTimeUs t = from; t <= to; t += dt) {
        ArgandCameraPose pose;
        ArgandVec3 r, u, f;
        if (argand_flight_pose(plan, t, NULL, &pose) != ARGAND_RESULT_OK || argand_camera_pose_basis(&pose, NULL, &r, &u, &f) != ARGAND_RESULT_OK) return 1e9;
        if (t != from) worst = fmax(worst, length(sub(f, last)));
        last = f;
    }
    return worst;
}

/* The head offset of a repeating plan turns the composed orientation about the camera's own
 * axes, so the view is continuous through the pole and across every seam, for a pass that ends
 * level and one that ends tilted, and for the offset manual control makes. */
static int looking(void)
{
    const ArgandFlightStep level[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 2000000, .speed = 5, .pitch = 360, .yaw = 50},
                                      {.kind = ARGAND_FLIGHT_TURN, .duration_us = 2000000, .speed = 5, .degrees = 70}};
    const ArgandFlightStep tilted[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 3000000, .speed = 5, .pitch = 40, .yaw = 30, .roll = 20}};
    const struct { const ArgandFlightStep *steps; size_t count; ArgandTimeUs span; } passes[] = {{level, 2, 21000000}, {tilted, 1, 30000000}};
    for (size_t i = 0; i < 2; ++i) {
        for (int with = 0; with < 2; ++with) {
            ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {1, 2, 3}, .yaw = 10, .pitch = 5, .roll = -5},
                                     .steps = passes[i].steps, .step_count = passes[i].count, .repeat = true,
                                     .look = with ? (ArgandVec3){20, 15, 10} : (ArgandVec3){0, 0, 0}};
            /* Angular speed is at most 360 degrees in 2 s: 3 mrad a millisecond. */
            CHECK(forward_jump(&plan, 0, passes[i].span, 1000) < .01);
            plan.profile = ARGAND_FLIGHT_EASED;
            plan.easing = ARGAND_SMOOTH;
            CHECK(forward_jump(&plan, 0, passes[i].span, 2000) < .02);
        }
    }
    /* The offset is a turn about the camera's own axes: a pure yaw look turns the forward vector by that
     * angle about the camera's up, a pure roll look leaves it alone, and a pitch look tilts it about its right. */
    ArgandFlightPlan base = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 0, 0}, .yaw = 30, .pitch = 70, .roll = 25},
                             .steps = tilted, .step_count = 1, .repeat = true};
    ArgandCameraPose o;
    ArgandVec3 r, u, f, r2, u2, f2;
    OK(argand_flight_pose(&base, 1000000, NULL, &o));
    OK(argand_camera_pose_basis(&o, NULL, &r, &u, &f));
    for (int axis = 0; axis < 3; ++axis) {
        ArgandFlightPlan looked = base;
        (axis == 0 ? &looked.look.x : axis == 1 ? &looked.look.y : &looked.look.z)[0] = 30;
        ArgandCameraPose p;
        OK(argand_flight_pose(&looked, 1000000, NULL, &p));
        OK(argand_camera_pose_basis(&p, NULL, &r2, &u2, &f2));
        const double c = cos(30 * pi / 180), s = sin(30 * pi / 180);
        const ArgandVec3 expected_f = axis == 0 ? (ArgandVec3){f.x * c + r.x * s, f.y * c + r.y * s, f.z * c + r.z * s}
                                : axis == 1 ? (ArgandVec3){f.x * c + u.x * s, f.y * c + u.y * s, f.z * c + u.z * s} : f;
        CHECK(near_vec(f2, expected_f, 1e-12) && near(length(f2), 1, 1e-12) && near(dot(r2, f2), 0, 1e-12));
        CHECK(near_vec(p.position, o.position, 0));
    }
    /* Manual control writes into look: the offset it makes is continuous too, and is the offset a plan gets
     * by being given that look directly. */
    ArgandFlightPlan manual = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {1, 2, 3}, .yaw = 10, .pitch = 5, .roll = -5},
                               .steps = level, .step_count = 2, .repeat = true};
    OK(argand_flight_manual(&manual, &(ArgandCameraPose){.position = {0, 0, 0}}, &(ArgandCameraPose){.position = {0, 0, 4}, .yaw = 20, .pitch = 15, .roll = 10}));
    CHECK(near_vec(manual.look, (ArgandVec3){20, 15, 10}, 1e-9) && near_vec(manual.origin.position, (ArgandVec3){1, 2, 7}, 0));
    CHECK(forward_jump(&manual, 0, 21000000, 1000) < .01);

    /* A look clamp narrower than +-90 limits the pitch of the view, and with it the continuity. */
    ArgandFlightPlan clamped = manual;
    clamped.look_pitch_min = -60;
    clamped.look_pitch_max = 60;
    for (ArgandTimeUs t = 0; t < 8000000; t += 100000) {
        ArgandCameraPose p;
        OK(argand_flight_pose(&clamped, t, NULL, &p));
        CHECK(p.pitch >= -60 && p.pitch <= 60);
    }

    /* A pass that ends at exactly +90 or -90 of pitch (straight up, straight down), against the passes
     * played one after another, and its seams. */
    for (int sign = -1; sign <= 1; sign += 2) {
        const ArgandFlightStep vertical[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 1000000, .speed = 4, .pitch = 90.0 * sign, .yaw = 30}};
        ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {1, 2, 3}, .yaw = 20}, .steps = vertical, .step_count = 1,
                                 .repeat = true};
        for (ArgandTimeUs t = 0; t < 40000000; t += 777777) {
            ArgandCameraPose a, ref;
            ArgandVec3 basis[3];
            OK(argand_flight_pose(&plan, t, NULL, &a));
            CHECK(reference_repeat(&plan, 1000000, t, &ref, basis) == 0 && matches_reference(&a, &ref, basis, 1e-9) && canonical(&a));
        }
        CHECK(forward_jump(&plan, 0, 12000000, 1000) < .01);
    }

    /* A pass that does not fit in the clock has no end to repeat from: the pose and the duration say so alike. */
    const ArgandFlightStep forever[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = UINT64_MAX / 2 + 1, .speed = 1},
                                        {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = UINT64_MAX / 2 + 1, .speed = 1}};
    ArgandFlightPlan overflow = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .steps = forever, .step_count = 2, .repeat = true};
    ArgandCameraPose pose;
    ArgandTimeUs d;
    CHECK(argand_flight_pose(&overflow, 0, NULL, &pose) == ARGAND_RESULT_OUT_OF_RANGE && argand_flight_duration(&overflow, &d) == ARGAND_RESULT_OUT_OF_RANGE);
    return 0;
}

/* A step of no duration is a jump: its whole change at once, no motion, taking effect just after
 * the instant it is at (the pose at that instant is the one before it). */
static int instants(void)
{
    for (int profile = 0; profile < 2; ++profile) {
        const ArgandFlightStep steps[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 1000000, .speed = 4},
                                          {.kind = ARGAND_FLIGHT_TURN, .degrees = 90, .pitch = 10, .roll = 20},
                                          {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 1000000, .speed = 4}};
        ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 0, 0}}, .steps = steps, .step_count = 3,
                                 .profile = profile ? ARGAND_FLIGHT_EASED : ARGAND_FLIGHT_CONSTANT_RATE};
        ArgandCameraPose a, b, c;
        OK(argand_flight_pose(&plan, 1000000, NULL, &a));
        OK(argand_flight_pose(&plan, 1000001, NULL, &b));
        OK(argand_flight_pose(&plan, 2000000, NULL, &c));
        CHECK(near_vec(a.position, (ArgandVec3){0, 0, -4}, 1e-9) && near(a.yaw, 0, 1e-12) && near(a.roll, 0, 1e-12));
        CHECK(near_vec(b.position, (ArgandVec3){0, 0, -4}, 1e-4) && near(b.yaw, 90, 1e-6) && near(b.pitch, 10, 1e-6) && near(b.roll, 20, 1e-6));
        /* Then it flies on at the new heading, pitched 10 degrees up. */
        CHECK(near_vec(c.position, (ArgandVec3){4 * cos(10 * pi / 180), 4 * sin(10 * pi / 180), -4}, 1e-9));
        ArgandTimeUs d;
        OK(argand_flight_duration(&plan, &d));
        CHECK(d == 2000000);
        /* First, it is not the pose at time zero. */
        ArgandFlightPlan first = plan;
        first.steps = steps + 1;
        first.step_count = 2;
        OK(argand_flight_pose(&first, 0, NULL, &a));
        OK(argand_flight_pose(&first, 1, NULL, &b));
        CHECK(near(a.yaw, 0, 0) && near(b.yaw, 90, 1e-6));
        /* A plan of nothing but jumps has a duration of zero, and nothing to repeat in. */
        first.step_count = 1;
        OK(argand_flight_duration(&first, &d));
        CHECK(d == 0);
        first.repeat = true;
        CHECK(argand_flight_pose(&first, 5, NULL, &a) == ARGAND_RESULT_OUT_OF_RANGE && argand_flight_duration(&first, &d) == ARGAND_RESULT_OUT_OF_RANGE);
        /* A jump at the end of a repeating pass turns the next pass: four of them make a square. */
        const ArgandFlightStep square[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 1000000, .speed = 4},
                                           {.kind = ARGAND_FLIGHT_TURN, .degrees = 90}};
        ArgandFlightPlan lap = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 0, 0}}, .steps = square, .step_count = 2,
                                .repeat = true, .profile = plan.profile};
        OK(argand_flight_pose(&lap, 1500000, NULL, &a));
        CHECK(near_vec(a.position, (ArgandVec3){2, 0, -4}, 1e-9) && near(a.yaw, 90, 1e-9));
        OK(argand_flight_pose(&lap, 4500000, NULL, &a));
        CHECK(near_vec(a.position, (ArgandVec3){0, 0, -2}, 1e-9) && near(a.yaw, 0, 1e-9));
        OK(argand_flight_duration(&lap, &d));
        CHECK(d == 1000000);
    }
    return 0;
}

/* Where a jump falls is decided in whole microseconds: at the end of the step before it the pose is
 * still the one before the jump, a microsecond later the jump is made, whatever the durations are. */
static int boundaries(void)
{
    unsigned long long seed = 12345;
    for (int profile = 0; profile < 2; ++profile) {
        int wrong = 0;
        for (int plan_index = 0; plan_index < 400; ++plan_index) {
            ArgandFlightStep steps[7];
            ArgandTimeUs sum = 0;
            const unsigned count = 2 + plan_index % 4;
            for (unsigned i = 0; i < count; ++i) {
                seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
                steps[i] = (ArgandFlightStep){.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 1 + (seed >> 33) % 2000000, .speed = 3};
                sum += steps[i].duration_us;
            }
            steps[count] = (ArgandFlightStep){.kind = ARGAND_FLIGHT_TURN, .degrees = 90};
            const ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .steps = steps, .step_count = count + 1,
                                           .profile = profile ? ARGAND_FLIGHT_EASED : ARGAND_FLIGHT_CONSTANT_RATE};
            ArgandCameraPose at, after;
            OK(argand_flight_pose(&plan, sum, NULL, &at));
            OK(argand_flight_pose(&plan, sum + 1, NULL, &after));
            if (at.yaw != 0 || after.yaw != 90) ++wrong;
            /* The pass ends on the jump: a repeating plan keeps it in the rotation of every pass. */
            ArgandFlightPlan lap = plan;
            lap.repeat = true;
            ArgandCameraPose seam, next;
            OK(argand_flight_pose(&lap, 3 * sum + 1, NULL, &next));
            OK(argand_flight_pose(&lap, sum, NULL, &seam));
            CHECK(near(seam.yaw, 0, 1e-9) && near(next.yaw, -90, 1e-3));
        }
        CHECK(wrong == 0);
    }
    return 0;
}

/* A repeating plan and a plain plan agree at the instant a pass ends, jump or no jump, in both profiles: at
 * that instant the jump is not yet made. */
static int seams(void)
{
    for (int profile = 0; profile < 2; ++profile) {
        const ArgandFlightStep steps[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 1000000, .speed = 4},
                                          {.kind = ARGAND_FLIGHT_TURN, .degrees = 90}};
        ArgandFlightPlan plain = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .steps = steps, .step_count = 2, .profile = profile ? ARGAND_FLIGHT_EASED : ARGAND_FLIGHT_CONSTANT_RATE};
        ArgandFlightPlan lap = plain;
        lap.repeat = true;
        ArgandCameraPose a, b;
        for (ArgandTimeUs t = 0; t <= 1000001; t += 250000 + (t == 1000000)) {
            OK(argand_flight_pose(&plain, t, NULL, &a));
            OK(argand_flight_pose(&lap, t, NULL, &b));
            CHECK(near_vec(a.position, b.position, 1e-12) && near(a.yaw, b.yaw, 1e-12) && near(a.pitch, b.pitch, 1e-12) && near(a.roll, b.roll, 1e-12));
        }
        OK(argand_flight_pose(&lap, 1000000, NULL, &b));
        CHECK(near(b.yaw, 0, 1e-12));
        OK(argand_flight_pose(&lap, 2000000, NULL, &b));
        CHECK(near(b.yaw, 90, 1e-9) && near_vec(b.position, (ArgandVec3){4, 0, -4}, 1e-9));
        /* A microsecond later the second pass's jump is made, and the third flies on from it. */
        OK(argand_flight_pose(&lap, 2000001, NULL, &b));
        CHECK(near(fabs(b.yaw), 180, 1e-9));
        OK(argand_flight_pose(&lap, 3000000, NULL, &b));
        CHECK(near(fabs(b.yaw), 180, 1e-9) && near_vec(b.position, (ArgandVec3){4, 0, 0}, 1e-9));
        /* An eased jump banks nothing, not even the rounding of a sine at pi. */
        const ArgandFlightStep banked[] = {{.kind = ARGAND_FLIGHT_TURN, .degrees = 90, .bank = 28, .coordinated = true},
                                           {.kind = ARGAND_FLIGHT_ORBIT, .target = {0, 0, 0}, .radius = 6, .bank = 20}};
        for (unsigned k = 0; k < 2; ++k) {
            ArgandFlightPlan jump = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 0, 20}}, .steps = banked + k, .step_count = 1,
                                     .profile = ARGAND_FLIGHT_EASED};
            OK(argand_flight_pose(&jump, 1, NULL, &a));
            CHECK(a.roll == 0);
        }
    }
    return 0;
}

static ArgandVec3 basis_of(const ArgandCameraPose *pose, int which)
{
    ArgandVec3 r, u, f;
    argand_camera_pose_basis(pose, NULL, &r, &u, &f);
    return which == 0 ? r : which == 1 ? u : f;
}

static bool same_attitude(const ArgandCameraPose *a, const ArgandCameraPose *b, double tolerance)
{
    for (int k = 0; k < 3; ++k) if (!near_vec(basis_of(a, k), basis_of(b, k), tolerance)) return false;
    return true;
}

/* Manual control in a repeating plan: the pose after the call is the pose asked for, at any attitude, and
 * two calls are one call. */
static int manual_repeating(void)
{
    static const ArgandCameraPose origins[] = {{.yaw = 10, .pitch = 5, .roll = 45}, {.yaw = 10, .pitch = 5, .roll = 90},
                                               {.yaw = 10, .pitch = 60, .roll = 0}, {.yaw = 10, .pitch = 80, .roll = 20}};
    const ArgandFlightStep pass[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 2000000, .speed = 5, .pitch = 20, .yaw = 30, .roll = 20}};
    for (size_t i = 0; i < 4; ++i) {
        ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = origins[i], .steps = pass, .step_count = 1, .repeat = true};
        for (ArgandTimeUs t = 500000; t < 9000000; t += 3300000) {
            ArgandFlightPlan p = plan, q = plan;
            ArgandCameraPose before, middle, after, now, now2;
            OK(argand_flight_pose(&p, t, NULL, &before));
            middle = before; middle.yaw += 5; middle.pitch = fmin(before.pitch + 2, 89); middle.roll += 3;
            after = middle; after.yaw += 4; after.pitch = fmin(middle.pitch + 1, 89); after.roll -= 6;
            OK(argand_flight_manual(&p, &before, &middle));
            OK(argand_flight_pose(&p, t, NULL, &now));
            CHECK(same_attitude(&now, &middle, 1e-9));
            OK(argand_flight_manual(&p, &middle, &after));
            OK(argand_flight_pose(&p, t, NULL, &now));
            CHECK(same_attitude(&now, &after, 1e-9));
            OK(argand_flight_manual(&q, &before, &after));
            OK(argand_flight_pose(&q, t, NULL, &now2));
            CHECK(same_attitude(&now2, &after, 1e-9) && same_attitude(&now, &now2, 1e-9));
        }
    }
    /* The order of a head offset is yaw about the camera's up, then pitch about its turned right, then roll
     * about its turned forward; with nothing flown it is the pose with those angles, roll sign included. */
    const ArgandFlightStep still[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 1000000, .speed = 0}};
    ArgandFlightPlan head = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .steps = still, .step_count = 1, .repeat = true, .look = {20, 15, 10}};
    ArgandCameraPose pose;
    OK(argand_flight_pose(&head, 400000, NULL, &pose));
    CHECK(near(pose.yaw, 20, 1e-9) && near(pose.pitch, 15, 1e-9) && near(pose.roll, 10, 1e-9));
    head.look = (ArgandVec3){0, 0, 30};
    OK(argand_flight_pose(&head, 400000, NULL, &pose));
    CHECK(near(pose.roll, 30, 1e-9) && near(pose.yaw, 0, 1e-9) && near(pose.pitch, 0, 1e-9));
    return 0;
}

/* The look pitch clamp inside +-90 on a looping repeating plan: the view's pitch is held at the clamp and
 * its yaw turns half a circle where the canonical form crosses the pole (the documented cost). */
static int clamped_loop(void)
{
    const ArgandFlightStep loop[] = {{.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 4000000, .speed = 5, .degrees = 360}};
    ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .steps = loop, .step_count = 1, .repeat = true, .look_pitch_min = -60, .look_pitch_max = 60};
    for (ArgandTimeUs t = 0; t <= 8000000; t += 20000) {
        ArgandCameraPose pose;
        OK(argand_flight_pose(&plan, t, NULL, &pose));
        CHECK(pose.pitch >= -60 && pose.pitch <= 60);
    }
    CHECK(forward_jump(&plan, 0, 8000000, 20000) > 1);   /* the view turns about a half circle at the pole */
    plan.look_pitch_min = plan.look_pitch_max = 0;
    CHECK(forward_jump(&plan, 0, 8000000, 20000) < .1);   /* without the clamp it is continuous */
    return 0;
}

static int autopilot(void)
{
    const ArgandVec3 points[] = {{-6, 2, -6}, {6, 2, -6}, {6, 2, 6}, {-6, 2, 6}};
    ArgandSpatialPath *path;
    OK(argand_spatial_path_create(NULL, &(ArgandSpatialPathOptions){.points = points, .count = 4, .closed = true, .boundary = ARGAND_LOOP}, &path));
    ArgandCameraPose pose = {.position = {0, 0, 0}, .yaw = 3, .pitch = 4, .roll = 5};
    OK(argand_flight_path_pose(path, 3.6, NULL, NULL, &pose));
    CHECK(near_vec(pose.position, (ArgandVec3){-2.4, 2, -6}, 1e-12) && pose.yaw == 3 && pose.roll == 5);
    OK(argand_flight_path_pose(path, 48 + 15, &(ArgandFlightPathOptions){.orient = true, .look_ahead = 0, .bank_gain = 0, .max_bank = 0}, NULL, &pose));
    CHECK(near_vec(pose.position, (ArgandVec3){6, 2, -3}, 1e-12) && near(pose.yaw, -180, 1e-9) && near(pose.pitch, 0, 1e-12));
    OK(argand_flight_path_pose(path, 11, &(ArgandFlightPathOptions){.orient = true, .look_ahead = 2, .bank_gain = .5, .max_bank = 30}, NULL, &pose));
    CHECK(near(pose.yaw, 90, 1e-9) && near(pose.roll, 30, 1e-9));
    argand_spatial_path_destroy(path);
    return 0;
}

/* The closing jumps of a script are made a microsecond after its duration: the pose at the duration is the one before them,
 * and the pose a microsecond later has them. Both profiles, plain and repeating (a repeating pass ends the same way). */
static int closing_jumps(void)
{
    for (int repeat = 0; repeat < 2; ++repeat)
        for (int profile = 0; profile < 2; ++profile) {
            const ArgandFlightStep steps[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 2000000, .speed = 5},
                                              {.kind = ARGAND_FLIGHT_TURN, .degrees = 90}};
            const ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .steps = steps, .step_count = 2, .repeat = repeat != 0,
                                           .profile = profile ? ARGAND_FLIGHT_EASED : ARGAND_FLIGHT_CONSTANT_RATE};
            ArgandTimeUs duration = 0;
            OK(argand_flight_duration(&plan, &duration));
            CHECK(duration == 2000000);
            ArgandCameraPose before, at, after;
            OK(argand_flight_pose(&plan, duration - 1, NULL, &before));
            OK(argand_flight_pose(&plan, duration, NULL, &at));
            OK(argand_flight_pose(&plan, duration + 1, NULL, &after));
            CHECK(near(before.yaw, 0, 1e-12) && near(at.yaw, 0, 1e-12) && near(after.yaw, 90, 1e-9));
        }
    return 0;
}

int main(void)
{
    if (basis_and_orientation() || rigs() || actions() || damping() || flight() || combined() || repeating() || looking() || instants() || boundaries() || seams() || manual_repeating() || clamped_loop() || huge_angles() || autopilot() || closing_jumps())
        return 1;
    puts("camera rig: ok");
    return 0;
}
