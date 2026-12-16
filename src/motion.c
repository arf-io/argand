#include <argand/motion.h>
#include <math.h>
#include "argand_math.h"

static double segment_length(ArgandPoint a, ArgandPoint b) {
    return argand_hypot(b.x - a.x, b.y - a.y);
}

ArgandStatus argand_path_length(const ArgandPath *path, double *out) {
    if (!path || !out || !path->points || (path->closed != 0 && path->closed != 1) ||
        path->count < (path->closed ? 3u : 2u) ||
        path->boundary < ARGAND_ONCE || path->boundary > ARGAND_PING_PONG) return ARGAND_INVALID_ARGUMENT;
    for (size_t i = 0; i < path->count; ++i) {
        if (!isfinite(path->points[i].x) || !isfinite(path->points[i].y)) return ARGAND_INVALID_ARGUMENT;
    }
    size_t segments = path->closed ? path->count : path->count - 1;
    double total = 0;
    for (size_t i = 0; i < segments; ++i) {
        ArgandPoint a = path->points[i], b = path->points[(i + 1) % path->count];
        if (a.x == b.x && a.y == b.y) return ARGAND_INVALID_ARGUMENT;
        double length = segment_length(a, b);
        if (!isfinite(length) || length == 0 || !isfinite(total + length) ||
            total + length == total) return ARGAND_OUT_OF_RANGE;
        total += length;
    }
    if (path->boundary == ARGAND_PING_PONG && !isfinite(total * 2)) return ARGAND_OUT_OF_RANGE;
    *out = total;
    return ARGAND_OK;
}

ArgandStatus argand_path_sample(const ArgandPath *path, double distance, ArgandPathSample *out) {
    if (!out || !isfinite(distance)) return ARGAND_INVALID_ARGUMENT;
    double total;
    ArgandStatus status = argand_path_length(path, &total);
    if (status != ARGAND_OK) return status;
    double at = distance, direction = 1;
    if (path->boundary == ARGAND_ONCE) at = fmax(0, fmin(total, at));
    else {
        double period = path->boundary == ARGAND_PING_PONG ? total * 2 : total;
        at = fmod(at, period);
        if (at < 0) at += period;
        if (at >= period) at = 0;
        if (path->boundary == ARGAND_PING_PONG && at >= total) {
            at = period - at;
            direction = -1;
        }
    }
    double local = at;
    size_t segments = path->closed ? path->count : path->count - 1;
    for (size_t i = 0; i < segments; ++i) {
        ArgandPoint a = path->points[i], b = path->points[(i + 1) % path->count];
        double length = segment_length(a, b);
        if (local < length || (direction < 0 && local == length) || i == segments - 1) {
            double t = at == total ? 1 : fmax(0, fmin(1, local / length));
            ArgandPathSample sample;
            sample.position.x = t == 0 ? a.x : t == 1 ? b.x : a.x + (b.x - a.x) * t;
            sample.position.y = t == 0 ? a.y : t == 1 ? b.y : a.y + (b.y - a.y) * t;
            sample.tangent.x = direction * ((b.x - a.x) / length);
            sample.tangent.y = direction * ((b.y - a.y) / length);
            sample.distance = at;
            sample.length = total;
            if (!isfinite(sample.position.x) || !isfinite(sample.position.y)) return ARGAND_OUT_OF_RANGE;
            *out = sample;
            return ARGAND_OK;
        }
        local -= length;
    }
    return ARGAND_OUT_OF_RANGE;
}
