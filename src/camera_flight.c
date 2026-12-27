#include "animation_internal.h"
#include "camera_rig_internal.h"

#include <math.h>
#include "argand_math.h"

static bool step_valid(const ArgandFlightStep *m)
{
    return m->kind >= ARGAND_FLIGHT_CRUISE && m->kind <= ARGAND_FLIGHT_ORBIT &&
           isfinite(m->speed) && isfinite(m->degrees) && isfinite(m->bank) && argand_camera_finite_vec(m->target) &&
           isfinite(m->radius) && isfinite(m->approach_rate) && isfinite(m->aim_rate) &&
           isfinite(m->growth) && isfinite(m->bob) && isfinite(m->yaw) && isfinite(m->pitch) && isfinite(m->roll);
}

static bool plan_valid(const ArgandFlightPlan *p)
{
    if (!p || p->kind < ARGAND_FLIGHT_PLAN_STEPS || p->kind > ARGAND_FLIGHT_PLAN_ORBIT ||
        !argand_camera_pose_valid(&p->origin) || !argand_camera_finite_vec(p->look) ||
        !argand_camera_finite_vec(p->target_offset) || !isfinite(p->look_pitch_min) ||
        !isfinite(p->look_pitch_max) || p->look_pitch_min > p->look_pitch_max)
        return false;
    if (p->kind == ARGAND_FLIGHT_PLAN_STEPS) {
        if (!p->steps || !p->step_count || (p->profile != ARGAND_FLIGHT_CONSTANT_RATE && p->profile != ARGAND_FLIGHT_EASED) ||
            !argand_easing_valid(p->easing) || (p->quadrature & 1) ||
            !isfinite(p->pitch_min) || !isfinite(p->pitch_max) || p->pitch_min > p->pitch_max) return false;
        for (size_t i = 0; i < p->step_count; ++i) if (!step_valid(&p->steps[i])) return false;
        return true;
    }
    if (p->kind == ARGAND_FLIGHT_PLAN_CRUISE)
        return isfinite(p->cruise_speed) && isfinite(p->heading_yaw) && isfinite(p->heading_pitch);
    const ArgandFlightOrbit *o = &p->orbit;
    return o->law >= ARGAND_FLIGHT_ORBIT_STABLE && o->law <= ARGAND_FLIGHT_ORBIT_FALLING &&
           argand_camera_finite_vec(o->target) && isfinite(o->period_seconds) && o->period_seconds > 0 &&
           isfinite(o->radial_rate) && isfinite(o->min_radius) && isfinite(o->bank) &&
           isfinite(o->bank_seconds) && o->bank_seconds >= 0;
}

static ArgandCameraPose wrapped(ArgandCameraPose c)
{
    c.yaw = argand_camera_wrap_degrees(c.yaw);
    c.roll = argand_camera_wrap_degrees(c.roll);
    return c;
}

/* Exact integrals of sin and cos of a + k t over [0, t], radians. Below a rate of 1e-10 radians
 * a second the difference of two cosines over k loses every digit to cancellation, and the
 * integral is the rate-free one, sin a t, to better than 1e-10 t. */
static double int_sin(const ArgandMath *m, double a, double k, double t)
{
    return fabs(k) < 1e-10 ? argand_camera_rsin(m, a) * t : (argand_camera_rcos(m, a) - argand_camera_rcos(m, a + k * t)) / k;
}
static double int_cos(const ArgandMath *m, double a, double k, double t)
{
    return fabs(k) < 1e-10 ? argand_camera_rcos(m, a) * t : (argand_camera_rsin(m, a + k * t) - argand_camera_rsin(m, a)) / k;
}

/* a + b, and a itself when b is zero: a step without combined angles keeps
 * the arithmetic it always had, a negative zero included. */
static double plus(double a, double b)
{
    return b ? a + b : a;
}

/* The yaw and pitch changes of a step: the kind's own and the combined. */
static double step_yaw(const ArgandFlightStep *m)
{
    return plus(m->kind == ARGAND_FLIGHT_TURN ? m->degrees : 0, m->yaw);
}
static double step_pitch(const ArgandFlightStep *m)
{
    return plus(m->kind == ARGAND_FLIGHT_CLIMB ? fabs(m->degrees) : m->kind == ARGAND_FLIGHT_DIVE ? -fabs(m->degrees) : 0, m->pitch);
}

/* Yaw and pitch turn at constant rates, so forward is
 * (sin y cos p, sin p, -cos y cos p) with y and p linear in time; the
 * products become sums of sines and cosines of linear angles, which
 * integrate exactly, whatever the two rates (a climbing turn is a helix). */
static ArgandCameraPose constant_rate(ArgandCameraPose c, const ArgandFlightStep *m, double seconds, const ArgandMath *math)
{
    if (!m->duration_us) {
        /* An instant step: the whole change at once, no motion and no bank (the half sine is zero). */
        c.yaw += step_yaw(m);
        c.pitch += step_pitch(m);
        c.roll += m->kind == ARGAND_FLIGHT_ROLL ? plus(m->degrees, m->roll) : m->roll;
        return c;
    }
    const double duration = m->duration_us / 1e6, t = fmin(fmax(seconds, 0), duration), u = t / duration;
    const double d = m->degrees, rad = ARGAND_CAMERA_PI / 180, y = c.yaw * rad, p = c.pitch * rad, turn = step_yaw(m);
    const double ky = turn * rad / duration;
    const double kp = step_pitch(m) * rad / duration;
    c.position.x += .5 * (int_sin(math, y + p, ky + kp, t) + int_sin(math, y - p, ky - kp, t)) * m->speed;
    c.position.z -= .5 * (int_cos(math, y + p, ky + kp, t) + int_cos(math, y - p, ky - kp, t)) * m->speed;
    c.position.y += int_sin(math, p, kp, t) * m->speed;
    c.yaw += ky * t / rad;
    c.pitch += kp * t / rad;
    /* A turn, or any step with yaw, banks into the total yaw change. */
    const bool banks = m->coordinated && (m->kind == ARGAND_FLIGHT_TURN || m->yaw);
    const double lean = banks ? (turn > 0 ? 1 : turn < 0 ? -1 : 0) * m->bank * argand_camera_rsin(math, ARGAND_CAMERA_PI * u) : 0;
    c.roll += m->kind == ARGAND_FLIGHT_ROLL ? plus(d, m->roll) * u : lean;
    if (m->kind == ARGAND_FLIGHT_ROLL ? banks : m->roll != 0) c.roll += m->kind == ARGAND_FLIGHT_ROLL ? lean : m->roll * u;
    return c;
}

static double ease(ArgandEasing easing, double progress)
{
    double out = 0;
    argand_ease(easing, fmin(fmax(progress, 0), 1), &out);
    return out;
}

static double clamp_pitch(const ArgandFlightPlan *p, double pitch)
{
    return p->pitch_min < p->pitch_max ? fmin(fmax(pitch, p->pitch_min), p->pitch_max) : pitch;
}

static ArgandCameraPose eased(const ArgandFlightPlan *plan, ArgandCameraPose from, const ArgandFlightStep *m, double t,
                              const ArgandMath *math)
{
    ArgandCameraPose result = from;
    const double total = m->duration_us / 1e6, u = total ? fmin(fmax(t / total, 0), 1) : 1;   /* an instant step is all done */
    const ArgandEasing e = plan->easing;
    if (m->kind == ARGAND_FLIGHT_ORBIT) {
        const ArgandVec3 target = v_add(m->target, plan->target_offset);
        const ArgandVec3 d = v_sub(from.position, target);
        double radial = argand_camera_sqrt(math, d.x * d.x + d.z * d.z);
        /* Within .01 of the target's vertical the camera has no horizontal direction from it (atan2 of
         * noise): start from the step's own radius. An orbit plan has no such fallback and refuses
         * a camera on its target, since it has no radius of its own to fall back on. */
        if (radial < .01) radial = m->radius;
        const double start = argand_camera_atan2(math, d.x, d.z), rotation = m->degrees ? m->degrees : 360;
        double r = radial + (m->radius - radial) * ease(e, u * (m->approach_rate ? m->approach_rate : 1));
        if (m->growth) r *= 1 + u * m->growth;
        const double a = start + rotation * u;
        result.position = v_add(target, (ArgandVec3){argand_camera_sin(math, a) * r,
                                                     d.y + argand_camera_sin(math, u * 180) * m->bob,
                                                     argand_camera_cos(math, a) * r});
        const ArgandVec3 f = v_sub(target, result.position);
        double diff = argand_camera_atan2(math, f.x, -f.z) - from.yaw;
        /* Take the whole turns off at once, whatever the size of the angle: fmod is exact and gives
         * bit for bit what taking a turn at a time did (checked on millions of angles up to a million
         * degrees). What is left is within a turn, and exactly half a turn stays 180, not -180. An angle
         * that is not finite becomes NaN, which the pose check refuses. */
        diff = fmod(diff, 360);
        if (diff > 180) diff -= 360;
        if (diff < -180) diff += 360;
        result.yaw = from.yaw + diff * ease(e, u * (m->aim_rate ? m->aim_rate : 1));
        double pitch = argand_camera_atan2(math, f.y, argand_camera_sqrt(math, f.x * f.x + f.z * f.z));
        result.roll = from.roll + (total ? argand_camera_sin(math, u * 180) * m->bank : 0);  /* a jump banks nothing */
        /* yaw, pitch and roll turn the view away from the target over the step. */
        if (m->yaw) result.yaw += m->yaw * ease(e, u);
        if (m->pitch) pitch += m->pitch * ease(e, u);
        if (m->roll) result.roll += m->roll * ease(e, u);
        result.pitch = clamp_pitch(plan, pitch);
        return result;
    }
    const double yaw_delta = step_yaw(m), pitch_delta = step_pitch(m);
    ArgandVec3 distance = {0, 0, 0};
    const unsigned n = plan->quadrature ? plan->quadrature : 32;   /* zero is 32: set quadrature for more */
    for (unsigned i = 0; i <= n; ++i) {
        const double v = u * i / n;
        ArgandCameraPose a = from;
        a.yaw += yaw_delta * ease(e, v);
        a.pitch = clamp_pitch(plan, a.pitch + pitch_delta * ease(e, v));
        ArgandVec3 r, up, f;
        argand_camera_basis(&a, math, &r, &up, &f);
        const double w = (i == 0 || i == n) ? 1 : (i & 1) ? 4 : 2;
        distance = v_add(distance, v_scale(f, w));
    }
    distance = v_scale(distance, total * u * m->speed / (3 * n));
    result.position = v_add(from.position, distance);
    result.yaw = from.yaw + yaw_delta * ease(e, u);
    result.pitch = clamp_pitch(plan, from.pitch + pitch_delta * ease(e, u));
    result.roll = from.roll + (m->kind == ARGAND_FLIGHT_ROLL ? plus(m->degrees, m->roll) * ease(e, u) :
                               m->coordinated ? (total ? m->bank * argand_camera_sin(math, u * 180) : 0) : 0);
    /* A roll step banks too when it turns; other steps add their roll. */
    if (m->kind == ARGAND_FLIGHT_ROLL ? m->coordinated && m->yaw : m->roll != 0)
        result.roll += m->kind == ARGAND_FLIGHT_ROLL ? (total ? m->bank * argand_camera_sin(math, u * 180) : 0) : m->roll * ease(e, u);
    return result;
}

/* The steps from origin, elapsed_us into them; yaw and roll unwrapped. An instant step (no
 * duration) takes effect just after the instant it is at: the pose at that instant is the one
 * before it. With through, a step that ends at elapsed_us is passed, so the instant steps that
 * follow it count: the pose at the very end of the script. */
static ArgandCameraPose pass(const ArgandFlightPlan *p, ArgandTimeUs elapsed_us, const ArgandMath *math, bool through)
{
    ArgandCameraPose c = p->origin;
    if (p->profile == ARGAND_FLIGHT_CONSTANT_RATE) {
        /* Which step an instant falls in is decided in whole microseconds, as the eased profile
         * does: t carries the in-step remainder in seconds, and subtracting step after step from it
         * rounds, so it must not decide where a step ends or a jump begins. */
        double t = elapsed_us / 1e6;
        ArgandTimeUs rem = elapsed_us;
        for (size_t i = 0; i < p->step_count; ++i) {
            const ArgandFlightStep *m = &p->steps[i];
            if (!m->duration_us && !rem && !through) break;
            if (m->kind == ARGAND_FLIGHT_ORBIT) {
                /* An orbit step has no rates to integrate: it is evaluated as it is, at constant rate. */
                ArgandFlightPlan constant = *p;
                constant.easing = ARGAND_LINEAR;
                constant.pitch_min = constant.pitch_max = 0;
                c = eased(&constant, c, m, fmin(t, m->duration_us / 1e6), math);
            } else c = constant_rate(c, m, t, math);
            if (rem < m->duration_us || (rem == m->duration_us && !through && m->duration_us)) break;
            rem -= m->duration_us;
            t -= m->duration_us / 1e6;
        }
        return c;
    }
    ArgandTimeUs elapsed = elapsed_us;
    for (size_t i = 0; i < p->step_count; ++i) {
        const ArgandFlightStep *m = &p->steps[i];
        if (!m->duration_us && !elapsed && !through) break;
        const ArgandTimeUs dt = elapsed < m->duration_us ? elapsed : m->duration_us;
        c = eased(p, c, m, dt / 1e6, math);
        if (elapsed < m->duration_us || (elapsed == m->duration_us && !through && m->duration_us)) break;
        elapsed -= m->duration_us;
    }
    return c;
}

/* One pass's duration; false when it does not fit in ArgandTimeUs (no pass can then end). */
static bool pass_duration(const ArgandFlightPlan *p, ArgandTimeUs *out)
{
    ArgandTimeUs total = 0;
    for (size_t i = 0; i < p->step_count; ++i) {
        if (total > UINT64_MAX - p->steps[i].duration_us) return false;
        total += p->steps[i].duration_us;
    }
    *out = total;
    return true;
}

static ArgandVec3 rotate(const ArgandMath *math, ArgandVec3 axis, double degrees, ArgandVec3 v)
{
    const double c = argand_camera_cos(math, degrees), s = argand_camera_sin(math, degrees);
    return v_add(v_add(v_scale(v, c), v_scale(v_cross(axis, v), s)), v_scale(axis, v_dot(axis, v) * (1 - c)));
}

/* The rotation taking the orientation (r0, u0, f0) to (r1, u1, f1), as a
 * unit quaternion by Shepperd's method (no division by a small number
 * whatever the angle, a half turn included), and from it the axis and half
 * the angle in degrees. A basis from a coarse math is not quite
 * orthonormal, so the quaternion is normalised. */
static double pass_rotation(const ArgandVec3 b0[3], const ArgandVec3 b1[3], ArgandVec3 *axis)
{
    double q[3][3] = {{0}};
    for (int k = 0; k < 3; ++k) {
        const double u[3] = {b0[k].x, b0[k].y, b0[k].z}, v[3] = {b1[k].x, b1[k].y, b1[k].z};
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) q[i][j] += v[i] * u[j];
    }
    const double trace = q[0][0] + q[1][1] + q[2][2];
    double w, x, y, z;
    if (trace >= q[0][0] && trace >= q[1][1] && trace >= q[2][2]) {
        w = argand_camera_sqrt(NULL, 1 + trace) / 2;
        x = (q[2][1] - q[1][2]) / (4 * w);
        y = (q[0][2] - q[2][0]) / (4 * w);
        z = (q[1][0] - q[0][1]) / (4 * w);
    } else if (q[0][0] >= q[1][1] && q[0][0] >= q[2][2]) {
        x = argand_camera_sqrt(NULL, 1 + q[0][0] - q[1][1] - q[2][2]) / 2;
        w = (q[2][1] - q[1][2]) / (4 * x);
        y = (q[0][1] + q[1][0]) / (4 * x);
        z = (q[0][2] + q[2][0]) / (4 * x);
    } else if (q[1][1] >= q[2][2]) {
        y = argand_camera_sqrt(NULL, 1 - q[0][0] + q[1][1] - q[2][2]) / 2;
        w = (q[0][2] - q[2][0]) / (4 * y);
        x = (q[0][1] + q[1][0]) / (4 * y);
        z = (q[1][2] + q[2][1]) / (4 * y);
    } else {
        z = argand_camera_sqrt(NULL, 1 - q[0][0] - q[1][1] + q[2][2]) / 2;
        w = (q[1][0] - q[0][1]) / (4 * z);
        x = (q[0][2] + q[2][0]) / (4 * z);
        y = (q[1][2] + q[2][1]) / (4 * z);
    }
    if (w < 0) { w = -w; x = -x; y = -y; z = -z; }
    const double sine = argand_camera_sqrt(NULL, x * x + y * y + z * z);
    *axis = sine > 0 ? (ArgandVec3){x / sine, y / sine, z / sine} : (ArgandVec3){0, 1, 0};
    return sine > 0 ? argand_camera_atan2(NULL, sine, w) : 0;
}

/* A repeating plan. A pass is a rigid motion from its starting pose: the
 * rotation Q that takes the orientation the pass began with to the one it
 * ended with, and the translation that follows. Pass n is the first pass
 * moved by that motion n times: its pose is Q^n applied to the first
 * pass's pose about the origin's position, plus the sum over k < n of
 * Q^k d for the displacement d. Q is a turn of theta about an axis a, so
 * Q^n is a turn of n theta, and the sum is n times the part of d along a
 * plus the rest of d, turned by (n - 1) theta / 2 and scaled by
 * sin(n theta / 2) / sin(theta / 2) (n when theta is zero). Whatever the
 * pass ends at, and however many passes ago, the cost is one pass.
 *
 * The pass itself, and the bases it is read from, use the caller's math.
 * The composition uses the bundled sine, cosine and arc tangent: with a
 * coarse sine the turn by n theta is not the turn by n - 1 theta and then
 * theta, so a composition in the caller's math makes the seam between two
 * passes step by the math's error times the distance from the axis, while
 * a composition that agrees with itself leaves the seam as continuous as
 * the pass is. The angles reported are the orientation's own, read back
 * with the caller's math: yaw and roll wrapped, pitch within +-90. */
/* The head offset of a repeating plan: the composed orientation turned about its own axes,
 * yaw about its up, then pitch about its (turned) right, then roll about its (turned)
 * forward, each by the look angle in degrees. With a level origin this is the sum of the
 * angles the other plans add, but a sum is not this for a tilted origin; unlike the sum it does
 * not depend on which of the two triples of angles of one orientation the plan reports, so the
 * view is continuous through a pole. */
static void look_about_own_axes(const ArgandMath *math, ArgandVec3 look, ArgandVec3 b[3])
{
    ArgandVec3 r = b[0], u = b[1], f = b[2];
    if (look.x) {
        const double c = argand_camera_cos(math, look.x), s = argand_camera_sin(math, look.x);
        const ArgandVec3 f1 = v_add(v_scale(f, c), v_scale(r, s));
        r = v_sub(v_scale(r, c), v_scale(f, s));
        f = f1;
    }
    if (look.y) {
        const double c = argand_camera_cos(math, look.y), s = argand_camera_sin(math, look.y);
        const ArgandVec3 f1 = v_add(v_scale(f, c), v_scale(u, s));
        u = v_sub(v_scale(u, c), v_scale(f, s));
        f = f1;
    }
    if (look.z) {
        const double c = argand_camera_cos(math, look.z), s = argand_camera_sin(math, look.z);
        const ArgandVec3 r1 = v_add(v_scale(r, c), v_scale(u, s));
        u = v_sub(v_scale(u, c), v_scale(r, s));
        r = r1;
    }
    b[0] = r; b[1] = u; b[2] = f;
}

static void repeated(const ArgandFlightPlan *p, ArgandTimeUs elapsed_us, const ArgandMath *math, ArgandCameraPose *out)
{
    ArgandTimeUs period = 0;
    pass_duration(p, &period);   /* a repeating plan has one: argand_flight_pose has seen to it */
    ArgandTimeUs passes = elapsed_us / period, rem = elapsed_us % period;
    /* At the instant a pass ends its jumps are not yet made, as in a plain plan: the instant belongs
     * to the end of that pass, not to the start of the next. */
    if (passes && !rem) { --passes; rem = period; }
    const ArgandCameraPose o = p->origin, c = pass(p, rem, math, false);
    ArgandVec3 bc[3], b0[3], b1[3];
    argand_camera_basis(&c, math, &bc[0], &bc[1], &bc[2]);
    ArgandVec3 position = c.position;
    if (passes) {
        const ArgandCameraPose end = pass(p, period, math, true);
        argand_camera_basis(&o, math, &b0[0], &b0[1], &b0[2]);
        argand_camera_basis(&end, math, &b1[0], &b1[1], &b1[2]);
        ArgandVec3 axis;
        const double half = pass_rotation(b0, b1, &axis);
        const double n = (double)passes;
        const double all = argand_camera_wrap_degrees(2 * n * half), mid = argand_camera_wrap_degrees((n - 1) * half);
        const ArgandVec3 d = v_sub(end.position, o.position), along = v_scale(axis, v_dot(axis, d));
        const double sine = argand_camera_sin(NULL, half);
        const double gain = sine ? argand_camera_sin(NULL, argand_camera_wrap_degrees(n * half)) / sine : n;
        const ArgandVec3 sum = v_add(v_scale(along, n), v_scale(rotate(NULL, axis, mid, v_sub(d, along)), gain));
        position = v_add(v_add(o.position, sum), rotate(NULL, axis, all, v_sub(c.position, o.position)));
        for (int k = 0; k < 3; ++k) bc[k] = rotate(NULL, axis, all, bc[k]);
    }
    ArgandCameraPose result = c;
    result.position = position;
    look_about_own_axes(math, p->look, bc);
    argand_camera_orient(&result, bc[0], bc[2], math);
    *out = result;
}

static bool plan_pose(const ArgandFlightPlan *p, ArgandTimeUs elapsed_us, const ArgandMath *math, ArgandCameraPose *out)
{
    ArgandCameraPose c = p->origin;
    if (p->kind == ARGAND_FLIGHT_PLAN_STEPS) {
        if (p->repeat) {
            repeated(p, elapsed_us, math, out);
            return true;
        }
        c = pass(p, elapsed_us, math, false);
        *out = p->profile == ARGAND_FLIGHT_CONSTANT_RATE ? wrapped(c) : c;
        return true;
    }
    const double t = elapsed_us / 1e6;
    if (p->kind == ARGAND_FLIGHT_PLAN_CRUISE) {
        ArgandCameraPose travel = c;
        if (p->heading) {
            travel.yaw = p->heading_yaw;
            travel.pitch = p->heading_pitch;
        }
        ArgandVec3 r, u, f;
        argand_camera_basis(&travel, math, &r, &u, &f);
        c.position = v_add(c.position, v_scale(f, p->cruise_speed * t));
        *out = wrapped(c);
        return true;
    }
    const ArgandFlightOrbit *o = &p->orbit;
    const ArgandVec3 d0 = v_sub(c.position, o->target);
    const double radius = argand_camera_sqrt(math, v_dot(d0, d0));
    const ArgandVec3 radial = v_scale(d0, 1 / radius);
    ArgandVec3 tangent = {radial.z, 0, -radial.x};
    double n = argand_camera_sqrt(math, v_dot(tangent, tangent));
    if (n < .01) {   /* straight above or below the target: no horizontal tangent, so take +x */
        tangent = (ArgandVec3){1, 0, 0};
        n = 1;
    }
    tangent = v_scale(tangent, 1 / n);
    const double q = t * 2 * ARGAND_CAMERA_PI / o->period_seconds;
    double r = radius;
    if (o->law == ARGAND_FLIGHT_ORBIT_ESCAPE) r = radius + o->radial_rate * t;
    else if (o->law == ARGAND_FLIGHT_ORBIT_FALLING) r = fmax(radius * argand_exp(-o->radial_rate * t / radius), o->min_radius);
    c.position = v_add(o->target, v_scale(v_add(v_scale(radial, argand_camera_rcos(math, q)),
                                                 v_scale(tangent, argand_camera_rsin(math, q))), r));
    c.position.y = o->target.y + r * radial.y * argand_camera_rcos(math, q);
    const ArgandVec3 d = v_sub(o->target, c.position);
    c.yaw = argand_camera_atan2(math, d.x, -d.z);
    c.pitch = argand_camera_atan2(math, d.y, argand_hypot(d.x, d.z));
    const double ramp = fmin(fmax(t / (o->bank_seconds ? o->bank_seconds : 1), 0), 1);
    c.roll += (o->bank - c.roll) * argand_camera_rsin(math, ramp * ARGAND_CAMERA_PI / 2);
    *out = wrapped(c);
    return true;
}

ArgandResult argand_flight_pose(const ArgandFlightPlan *plan, ArgandTimeUs elapsed_us, const ArgandMath *math,
                                ArgandCameraPose *out)
{
    if (!plan_valid(plan) || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (plan->kind == ARGAND_FLIGHT_PLAN_ORBIT) {
        const ArgandVec3 d = v_sub(plan->origin.position, plan->orbit.target);
        if (!(argand_camera_sqrt(math, v_dot(d, d)) > 0)) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    /* A pass that does not fit in ArgandTimeUs has no end to repeat from; argand_flight_duration says so too. */
    if (plan->kind == ARGAND_FLIGHT_PLAN_STEPS && plan->repeat) {
        ArgandTimeUs period;
        if (!pass_duration(plan, &period) || !period) return ARGAND_RESULT_OUT_OF_RANGE;
    }
    ArgandCameraPose c;
    if (!plan_pose(plan, elapsed_us, math, &c)) return ARGAND_RESULT_INVALID_ARGUMENT;
    /* A repeating plan has turned its orientation by look already (about its own axes). */
    const bool turned = plan->kind == ARGAND_FLIGHT_PLAN_STEPS && plan->repeat;
    if (!turned) c.yaw += plan->look.x;
    if (!turned) c.pitch += plan->look.y;
    if (plan->look_pitch_min < plan->look_pitch_max)
        c.pitch = fmin(fmax(c.pitch, plan->look_pitch_min), plan->look_pitch_max);
    if (!turned) c.roll += plan->look.z;
    if (!argand_camera_pose_valid(&c)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = c;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_flight_duration(const ArgandFlightPlan *plan, ArgandTimeUs *out)
{
    if (!plan_valid(plan) || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandTimeUs total = 0;
    if (plan->kind == ARGAND_FLIGHT_PLAN_STEPS && !pass_duration(plan, &total)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (plan->kind == ARGAND_FLIGHT_PLAN_STEPS && plan->repeat && !total) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = total;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_flight_manual(ArgandFlightPlan *plan, const ArgandCameraPose *before, const ArgandCameraPose *after)
{
    if (!plan_valid(plan) || !argand_camera_pose_valid(before) || !argand_camera_pose_valid(after))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandVec3 delta = v_sub(after->position, before->position);
    plan->origin.position = v_add(plan->origin.position, delta);
    if (plan->kind == ARGAND_FLIGHT_PLAN_ORBIT) plan->orbit.target = v_add(plan->orbit.target, delta);
    plan->target_offset = v_add(plan->target_offset, delta);
    if (plan->kind == ARGAND_FLIGHT_PLAN_STEPS && plan->repeat) {
        /* A repeating plan turns its orientation by look about the camera's own axes, so the change
         * from before to after is a rotation in before's frame and composes onto look the same way:
         * the pose after the call is exactly after, at any attitude, and calls add up. look is
         * the basis of the pose with its angles, in the frame of the plan's own orientation. */
        ArgandVec3 lr, lu, lf, br, bu, bf, ar, au, af;
        const ArgandCameraPose old = {.yaw = plan->look.x, .pitch = plan->look.y, .roll = plan->look.z};
        argand_camera_basis(&old, NULL, &lr, &lu, &lf);
        argand_camera_basis(before, NULL, &br, &bu, &bf);
        argand_camera_basis(after, NULL, &ar, &au, &af);
        const ArgandVec3 from[3] = {lr, lu, lf}, to[3] = {ar, au, af}, was[3] = {br, bu, bf};
        ArgandVec3 turned[3];
        for (int k = 0; k < 3; ++k) {
            /* column k of the new look: the old look's columns weighted by the coordinates of after's
             * vector k in before's frame */
            const ArgandVec3 c = {v_dot(was[0], to[k]), v_dot(was[1], to[k]), v_dot(was[2], to[k])};
            turned[k] = v_add(v_add(v_scale(from[0], c.x), v_scale(from[1], c.y)), v_scale(from[2], c.z));
        }
        ArgandCameraPose look = {0};
        argand_camera_orient(&look, turned[0], turned[2], NULL);
        plan->look = (ArgandVec3){look.yaw, look.pitch, look.roll};
        return ARGAND_RESULT_OK;
    }
    plan->look = v_add(plan->look, (ArgandVec3){after->yaw - before->yaw, after->pitch - before->pitch,
                                                after->roll - before->roll});
    return ARGAND_RESULT_OK;
}

ArgandResult argand_flight_path_pose(const ArgandSpatialPath *path, double distance, const ArgandFlightPathOptions *options,
                                     const ArgandMath *math, ArgandCameraPose *pose)
{
    if (!path || !isfinite(distance) || !argand_camera_pose_valid(pose) ||
        (options && (!isfinite(options->look_ahead) || !isfinite(options->bank_gain) ||
                     !isfinite(options->max_bank) || options->max_bank < 0)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandSpatialPathSample sample;
    ArgandResult result = argand_spatial_path_sample(path, distance, &sample);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandCameraPose c = *pose;
    c.position = sample.position;
    if (options && options->orient) {
        const ArgandVec3 t = sample.tangent;
        c.yaw = argand_camera_wrap_degrees(argand_camera_atan2(math, t.x, -t.z));
        c.pitch = argand_camera_atan2(math, t.y, argand_hypot(t.x, t.z));
        c.roll = 0;
        if (options->look_ahead && options->bank_gain) {
            ArgandSpatialPathSample ahead;
            result = argand_spatial_path_sample(path, distance + options->look_ahead, &ahead);
            if (result != ARGAND_RESULT_OK) return result;
            const double turn = argand_camera_wrap_degrees(argand_camera_atan2(math, ahead.tangent.x, -ahead.tangent.z) - c.yaw);
            c.roll = fmin(fmax(turn * options->bank_gain, -options->max_bank), options->max_bank);
        }
    }
    if (!argand_camera_pose_valid(&c)) return ARGAND_RESULT_OUT_OF_RANGE;
    *pose = c;
    return ARGAND_RESULT_OK;
}
