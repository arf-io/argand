/* Flight plans that existed before combined manoeuvres and repeating plans
 * give the same poses, bit for bit. The expected values were printed by
 * this file built with -DARGAND_FLIGHT_GOLDEN_PRINT against the SDK without
 * those; built that way it prints the table again for comparison. The stock
 * math is the bundled one, so the values are the same on every platform. */
#include <argand/camera_rig.h>

#include <stdio.h>
#include <string.h>

/* The pose most plans start from. A macro and not an object: an object's value is not a constant expression in C,
 * so it cannot initialize the static table below, and Clang before 17 refuses it there. */
#define OBLIQUE {.position = {0, 0, 0}, .yaw = -18, .pitch = 8, .roll = 12}

static const ArgandFlightStep cruise[] = {{.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 4000000, .speed = 5}};
static const ArgandFlightStep banked[] = {{.kind = ARGAND_FLIGHT_TURN, .duration_us = 18000000, .speed = 9, .degrees = -90, .bank = 32, .coordinated = true}};
static const ArgandFlightStep flat[] = {{.kind = ARGAND_FLIGHT_TURN, .duration_us = 18000000, .speed = 9, .degrees = 90, .bank = 32}};
static const ArgandFlightStep climb_roll_dive[] = {
    {.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 9000000, .speed = 9, .degrees = 22, .bank = 28, .coordinated = true},
    {.kind = ARGAND_FLIGHT_ROLL, .duration_us = 6000000, .speed = 9, .degrees = 60, .bank = 28, .coordinated = true},
    {.kind = ARGAND_FLIGHT_DIVE, .duration_us = 12000000, .speed = 9, .degrees = 35, .bank = 28, .coordinated = true}};
static const ArgandFlightStep eased_recipe[] = {
    {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 7000000, .speed = 12},
    {.kind = ARGAND_FLIGHT_TURN, .duration_us = 14000000, .speed = 12, .degrees = 90, .bank = 26, .coordinated = true},
    {.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 12000000, .speed = 8, .degrees = 25},
    {.kind = ARGAND_FLIGHT_TURN, .duration_us = 15000000, .speed = 10, .degrees = -110}};
/* The catalog's projects-flight-deck script as catalog_camera_pose translated it (with its view clamped at +-90, as here). */
static const ArgandFlightStep deck[] = {
    {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 8000000, .speed = 8, .bank = 28, .coordinated = true},
    {.kind = ARGAND_FLIGHT_TURN, .duration_us = 8000000, .speed = 8, .degrees = -28, .bank = 18, .coordinated = true},
    {.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 6000000, .speed = 6, .degrees = 12, .bank = 28, .coordinated = true},
    {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 10000000, .speed = 6, .bank = 28, .coordinated = true}};
static const ArgandFlightStep signs[] = {
    {.kind = ARGAND_FLIGHT_TURN, .duration_us = 1000000, .speed = -3, .degrees = -0.0, .bank = -15, .coordinated = true},
    {.kind = ARGAND_FLIGHT_DIVE, .duration_us = 2500000, .speed = 4, .degrees = -40, .bank = -15, .coordinated = true},
    {.kind = ARGAND_FLIGHT_ROLL, .duration_us = 1500000, .speed = 0, .degrees = -0.0},
    {.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 3000000, .speed = 7, .degrees = 400, .bank = 10, .coordinated = true},
    {.kind = ARGAND_FLIGHT_TURN, .duration_us = 2000000, .speed = 5, .degrees = 720, .bank = 40, .coordinated = true}};
static const ArgandFlightStep orbit_steps[] = {
    {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 3000000, .speed = 4},
    {.kind = ARGAND_FLIGHT_ORBIT, .duration_us = 10000000, .target = {0, 0, 0}, .radius = 6, .approach_rate = 5, .aim_rate = 8,
     .bank = 12, .bob = 7},
    {.kind = ARGAND_FLIGHT_ORBIT, .duration_us = 6000000, .target = {2, 1, -3}, .degrees = 120, .radius = 9, .growth = .5}};

/* One of every kind, each easing the plan can take (the others are in the plans above). */
static const ArgandFlightStep every_kind[] = {
    {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 4000000, .speed = 6},
    {.kind = ARGAND_FLIGHT_TURN, .duration_us = 9000000, .speed = 7, .degrees = 75, .bank = 24, .coordinated = true},
    {.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 6000000, .speed = 5, .degrees = 30, .bank = 14, .coordinated = true},
    {.kind = ARGAND_FLIGHT_ROLL, .duration_us = 5000000, .speed = 4, .degrees = 200, .bank = 20, .coordinated = true},
    {.kind = ARGAND_FLIGHT_TURN, .duration_us = 7000000, .speed = 6, .degrees = -130},
    {.kind = ARGAND_FLIGHT_DIVE, .duration_us = 6000000, .speed = 5, .degrees = 45, .bank = 10},
    {.kind = ARGAND_FLIGHT_ORBIT, .duration_us = 8000000, .target = {3, 0, -4}, .radius = 8, .approach_rate = 2, .aim_rate = 3,
     .degrees = 200, .bank = 9, .bob = 2}};

#define STEPS(list) .steps = list, .step_count = sizeof list / sizeof *list

static const ArgandFlightPlan plans[] = {
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = OBLIQUE, STEPS(cruise)},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = OBLIQUE, STEPS(banked), .look_pitch_min = -90, .look_pitch_max = 90},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = OBLIQUE, STEPS(banked), .profile = ARGAND_FLIGHT_EASED, .quadrature = 512},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = OBLIQUE, STEPS(flat), .look_pitch_min = -90, .look_pitch_max = 90},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = OBLIQUE, STEPS(climb_roll_dive), .look_pitch_min = -90, .look_pitch_max = 90},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = OBLIQUE, STEPS(climb_roll_dive), .profile = ARGAND_FLIGHT_EASED, .easing = ARGAND_EASE_IN_OUT},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 10, 46}, .yaw = -24, .pitch = 4, .roll = 0}, STEPS(eased_recipe),
     .profile = ARGAND_FLIGHT_EASED, .easing = ARGAND_SMOOTH, .pitch_min = -89, .pitch_max = 89, .look_pitch_min = -90, .look_pitch_max = 90},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 10, 48}, .yaw = 0, .pitch = -8, .roll = 0}, STEPS(deck),
     .look_pitch_min = -90, .look_pitch_max = 90},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {1, -2, 3}, .yaw = -0.0, .pitch = -0.0, .roll = -0.0}, STEPS(signs)},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {1, -2, 3}, .yaw = -0.0, .pitch = -0.0, .roll = -0.0}, STEPS(signs),
     .profile = ARGAND_FLIGHT_EASED, .easing = ARGAND_SINE, .quadrature = 8, .pitch_min = -30, .pitch_max = 60, .look = {5, -4, 3}},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 0, 20}, .yaw = 10, .pitch = 0, .roll = 0}, STEPS(orbit_steps),
     .profile = ARGAND_FLIGHT_EASED, .easing = ARGAND_SMOOTH, .target_offset = {1, 0, -1}, .pitch_min = -80, .pitch_max = 80},
    {.kind = ARGAND_FLIGHT_PLAN_CRUISE, .origin = OBLIQUE, .cruise_speed = 14, .heading = true, .heading_yaw = 28, .heading_pitch = 12,
     .look_pitch_min = -90, .look_pitch_max = 90},
    {.kind = ARGAND_FLIGHT_PLAN_CRUISE, .origin = {.position = {3, 4, 5}, .yaw = 200, .pitch = 30, .roll = -190}, .cruise_speed = -9},
    {.kind = ARGAND_FLIGHT_PLAN_ORBIT, .origin = {.position = {0, 0, 30}, .yaw = 0, .pitch = 0, .roll = 0},
     .orbit = {.law = ARGAND_FLIGHT_ORBIT_STABLE, .target = {0, 0, 0}, .period_seconds = 24, .bank = 20}},
    {.kind = ARGAND_FLIGHT_PLAN_ORBIT, .origin = {.position = {4, 6, 30}, .yaw = 0, .pitch = 0, .roll = 5},
     .orbit = {.law = ARGAND_FLIGHT_ORBIT_ESCAPE, .target = {1, 2, 3}, .period_seconds = 10, .radial_rate = 1.5, .bank = -30, .bank_seconds = 2}},
    {.kind = ARGAND_FLIGHT_PLAN_ORBIT, .origin = {.position = {0, 0, 30}, .yaw = 0, .pitch = 0, .roll = 0},
     .orbit = {.law = ARGAND_FLIGHT_ORBIT_FALLING, .target = {0, 0, 0}, .period_seconds = 24, .radial_rate = 30, .min_radius = 2},
     .look = {3, 50, 0}, .look_pitch_min = -45, .look_pitch_max = 45},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = OBLIQUE, STEPS(every_kind), .profile = ARGAND_FLIGHT_EASED, .easing = ARGAND_EASE_IN},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = OBLIQUE, STEPS(every_kind), .profile = ARGAND_FLIGHT_EASED, .easing = ARGAND_EASE_OUT, .quadrature = 16},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = OBLIQUE, STEPS(every_kind), .profile = ARGAND_FLIGHT_EASED, .easing = ARGAND_SMOOTHER, .pitch_min = -60, .pitch_max = 60},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = OBLIQUE, STEPS(every_kind), .profile = ARGAND_FLIGHT_EASED, .easing = ARGAND_STEP_START},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = OBLIQUE, STEPS(every_kind), .profile = ARGAND_FLIGHT_EASED, .easing = ARGAND_STEP_END, .quadrature = 64},
    {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = OBLIQUE, STEPS(every_kind), .profile = ARGAND_FLIGHT_EASED, .easing = ARGAND_LINEAR},
};
enum { PLANS = sizeof plans / sizeof *plans };

static const ArgandTimeUs times[] = {0, 1, 500000, 999999, 1000000, 1000001, 2000000, 3499999, 3500000, 4000000, 5000000,
                                     8000000, 9000000, 9000001, 13000000, 15000000, 16000000, 18000000, 18000001, 22000000,
                                     27000000, 33000000, 48000000, 60000000, 3600000000u, 1000000000000u};
enum { TIMES = sizeof times / sizeof *times };

#ifdef ARGAND_FLIGHT_GOLDEN_PRINT
int main(void)
{
    puts("static const double expected[PLANS][TIMES][6] = {");
    for (size_t p = 0; p < PLANS; ++p) {
        printf("    {");
        for (size_t t = 0; t < TIMES; ++t) {
            ArgandCameraPose c;
            if (argand_flight_pose(&plans[p], times[t], NULL, &c) != ARGAND_RESULT_OK) return 1;
            printf("%s{%a, %a, %a, %a, %a, %a}", t ? ",\n     " : "", c.position.x, c.position.y, c.position.z, c.yaw, c.pitch, c.roll);
        }
        printf("}%s\n", p + 1 < PLANS ? "," : "");
    }
    puts("};");
    puts("static const ArgandTimeUs expected_duration[PLANS] = {");
    for (size_t p = 0; p < PLANS; ++p) {
        ArgandTimeUs d;
        if (argand_flight_duration(&plans[p], &d) != ARGAND_RESULT_OK) return 1;
        printf("    %llu%s\n", (unsigned long long)d, p + 1 < PLANS ? "," : "");
    }
    puts("};");
    return 0;
}
#else
#include "camera_flight_golden.inc"

int main(void)
{
    int failures = 0;
    for (size_t p = 0; p < PLANS; ++p) {
        for (size_t t = 0; t < TIMES; ++t) {
            ArgandCameraPose c;
            if (argand_flight_pose(&plans[p], times[t], NULL, &c) != ARGAND_RESULT_OK) {
                fprintf(stderr, "flight golden: plan %zu at %llu us refused\n", p, (unsigned long long)times[t]);
                ++failures;
                continue;
            }
            const double got[6] = {c.position.x, c.position.y, c.position.z, c.yaw, c.pitch, c.roll};
            if (memcmp(got, expected[p][t], sizeof got)) {
                fprintf(stderr, "flight golden: plan %zu at %llu us: %a %a %a %a %a %a, recorded %a %a %a %a %a %a\n", p,
                        (unsigned long long)times[t], got[0], got[1], got[2], got[3], got[4], got[5], expected[p][t][0],
                        expected[p][t][1], expected[p][t][2], expected[p][t][3], expected[p][t][4], expected[p][t][5]);
                ++failures;
            }
        }
        ArgandTimeUs d;
        if (argand_flight_duration(&plans[p], &d) != ARGAND_RESULT_OK || d != expected_duration[p]) {
            fprintf(stderr, "flight golden: plan %zu duration differs\n", p);
            ++failures;
        }
    }
    if (failures) return 1;
    printf("flight golden: %d plans at %d times, bit-identical to the recorded poses\n", (int)PLANS, (int)TIMES);
    return 0;
}
#endif
