// The night behind the front page: dunes under a sun that has only just gone, lanterns going up, and what the camera
// meets on its way. The program moves the camera with the page (story.c, Shot) and gives it the colours of the story.
uniform vec3 ink, hot, red, pink, purple, violet;  // the ground of the page, and the colours of the story
uniform vec4 camera;                               // height over the sand, pitch, yaw, how far it has gone
uniform vec4 sun;                                  // where it stands, as the window has it (x, y), its radius, and how much of its surface is seen
uniform vec4 mood;                                 // sand, curtains of light, the passage, all of the light
uniform vec4 quiet;                                // a place that words stand on: its middle and half its size, in parts of the window
uniform vec4 moon;                                 // what goes before the sun: its middle, its radius, and how bright the edge of the light is behind it
uniform float hush;                                // how quiet it is there
uniform vec2 hem;                                  // how far it goes on outside of the place, in parts of the window; none: an ellipse, soft all over

float hash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3. - 2. * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
float cloud(vec2 p) {
    float sum = 0., part = .5;
    for (int i = 0; i < 4; ++i) { sum += part * noise(p); p = mat2(1.6, 1.2, -1.2, 1.6) * p + 3.1; part *= .5; }
    return sum;
}
// Sand that the wind has drawn to one side: long backs, with an edge at the top of each.
float sand(vec2 p) {
    float far = noise(p * .11) * 3.2;
    vec2 q = vec2(p.x * .16 + noise(p * .07) * 2.6, p.y * .27 + noise(p * .05 + 7.) * 2.);
    float back = abs(fract(q.y + .35 * sin(q.x)) - .5) * 2.;
    return far + 1.5 * (1. - back) * (1. - back) + .5 * noise(p * .5);
}
vec3 ramp(float t) {
    t = clamp(t, 0., 1.) * 4.;
    vec3 c = mix(hot, red, clamp(t, 0., 1.));
    c = mix(c, pink, clamp(t - 1., 0., 1.));
    c = mix(c, purple, clamp(t - 2., 0., 1.));
    return mix(c, violet, clamp(t - 3., 0., 1.));
}
// The face of the sun: grains that turn over, brightest in their middle, and darker to the edge.
vec3 face(vec2 p, float r) {
    float z = sqrt(max(0., 1. - r * r));
    vec2 q = p / (1. + z) * 2.6;
    float t = iTime * .09;
    float swirl = cloud(q * 1.7 + vec2(t, -t * .6) + cloud(q * 2.3 - t) * 1.9);
    float fine = cloud(q * 5. + swirl * 2.4 - vec2(t * 2., 0.));
    float heat = mix(.62, .25 + .55 * swirl + .42 * fine, sun.w) * (.45 + .55 * z);
    vec3 c = mix(red * .55, hot, smoothstep(.22, .62, heat));
    c = mix(c, mix(hot, vec3(1., .95, .84), .75), smoothstep(.6, .95, heat));
    return mix(c, pink, .35 * (1. - z));
}
void mainImage(out vec4 color, in vec2 at) {
    vec2 size = iResolution.xy, uv = at / size, p = (at - .5 * size) / size.y;
    float tip = camera.y;
    vec3 night = mix(ink * .55, mix(ink, purple, .2), smoothstep(.9, -.1, uv.y));

    // The sky: what the sun has left of itself over the ground, and stars where it is dark.
    vec2 from = p - sun.xy;
    float away = length(from), level = p.y - tip;
    vec3 c = night;
    float dusk = exp(-max(level, 0.) * 3.4);
    c += ramp(.12 + level * 1.25) * dusk * .5 * mood.x * (.55 + .45 * exp(-abs(from.x) * 1.5));
    float glow = sun.z / max(away, sun.z * .5);
    c += mix(red, hot, clamp(glow, 0., 1.)) * .34 * glow * glow * step(.001, sun.z);
    c += pink * .12 * exp(-away * 2.2) * step(.001, sun.z);

    // Where words stand it is quiet, and neither a star nor a lantern is behind them: one as large as a letter would hide it.
    vec2 edge = uv - vec2(quiet.x, 1. - quiet.y);
    float here = hem.x > 0. ? smoothstep(1., 0., length(max(abs(edge) - quiet.zw, 0.) / hem)) : smoothstep(2.1, .55, length(pow(abs(edge / max(quiet.zw, vec2(.001))), vec2(1.5))));
    float dark = hem.x > 0. ? here * smoothstep(0., .2, hush) : 0.;

    vec2 grid = vec2(p.x + camera.z * .6, p.y - tip * .5) * 34.;
    vec2 cell = floor(grid), in_cell = fract(grid) - .5;
    float lot = hash(cell);
    if (lot > .86) {
        vec2 place = (vec2(hash(cell + 3.), hash(cell + 9.)) - .5) * .7;
        float lit = .55 + .45 * sin(iTime * (1. + 2. * hash(cell + 5.)) + lot * 60.);
        c += mix(vec3(1., .94, .9), ramp(hash(cell + 2.)), .4) * smoothstep(.16, .0, length(in_cell - place)) * lit * smoothstep(-.02, .35, level) * (1. - .8 * mood.x * dusk) * smoothstep(.95, .9, uv.y) * (1. - dark);
    }

    // Curtains of light.
    if (mood.y > .001) {
        float sway = p.x * 1.5 + camera.z + .5 * sin(p.x * 2.1 + iTime * .13);
        float fold = cloud(vec2(sway * 1.8 + iTime * .05, iTime * .07));
        float low = -.12 + .42 * fold, up = p.y - low;
        float ray = .35 + .65 * noise(vec2(sway * 21. + fold * 9., iTime * .5));
        float light = smoothstep(-.02, .05, up) * exp(-max(up, 0.) * (2.6 + 2. * ray)) * ray;
        c += ramp(.2 + .75 * clamp(up * 1.7, 0., 1.) + .2 * fold) * light * 1.15 * mood.y;
    }

    // The sun itself.
    if (sun.z > .001 && away < sun.z) c = mix(c, face(from / sun.z, away / sun.z), smoothstep(sun.z, sun.z - 2.5 / size.y, away));

    if (moon.z > .001) {
        float d = length(p - moon.xy), behind = 1. - smoothstep(0., sun.z * 1.2 + .001, length(moon.xy - sun.xy));
        float crown = cloud(vec2(atan(p.y - moon.y, p.x - moon.x) * 2.4, iTime * .12));
        c += mix(hot, vec3(1., .93, .86), .6) * moon.w * behind * pow(moon.z / max(d, moon.z), 3.2) * (.45 + 1.1 * crown);
        c = mix(c, ink * .35 + violet * .05 * cloud((p - moon.xy) * 9.), smoothstep(moon.z, moon.z - 2.5 / size.y, d));
    }

    // The passage: light that comes from the middle and goes by.
    if (mood.z > .001) {
        vec2 q = p + .06 * vec2(sin(iTime * .31), cos(iTime * .23));
        float deep = .22 / max(length(q), .02), turn = atan(q.y, q.x) / 6.2832;
        float lane = floor((turn + .012 * deep) * 46.);
        float run = fract(deep * .55 + hash(vec2(lane, 1.)) * 7. - iTime * (.16 + .22 * hash(vec2(lane, 4.))) - camera.w * .05);
        float thread = smoothstep(.5, .1, abs(fract((turn + .012 * deep) * 46.) - .5)) * step(.45, hash(vec2(lane, 8.)));
        vec3 light = ramp(hash(vec2(lane, 6.))) * thread * pow(run, 7.) * 1.5 * smoothstep(.04, .3, length(q));
        c = mix(c, night * .7 + light + ramp(.5 + .5 * sin(deep + iTime * .1)) * .11 * cloud(vec2(turn * 8., deep * 2. - iTime * .3)), mood.z);
    }

    // The sand, under the horizon: a ray that goes out until it is in it.
    if (mood.x > .001 && level < .2) {
        vec3 eye = vec3(camera.z * 6., camera.x + 3.6, camera.w), ray = normalize(vec3(p.x, level, 1.));
        float t = .6, over = 0.;
        bool met = false;
        for (int i = 0; i < 54; ++i) {
            vec3 q = eye + ray * t;
            over = q.y - sand(q.xz);
            if (over < .012 * t) { met = true; break; }
            if (t > 70.) break;
            t += max(.12, over * .42);
        }
        if (met) {
            vec2 q = (eye + ray * t).xz;
            float e = .08 + .012 * t, h = sand(q);
            vec3 n = normalize(vec3(h - sand(q + vec2(e, 0.)), e, h - sand(q + vec2(0., e))));
            vec3 to = normalize(vec3(sun.x * 1.2, .16, 1.));
            float lit = max(dot(n, to), 0.), rim = pow(1. - max(dot(n, -ray), 0.), 3.), drift = .5 + .5 * sin(q.y * 9. + noise(q * 1.4) * 5.);
            vec3 ground = mix(ink * .5, violet * .2, .5 + .5 * n.x) + mix(red, hot, lit) * lit * lit * .85 * (.86 + .14 * drift) + pink * rim * .16;
            float haze = 1. - exp(-t * .042);
            vec3 horizon = mix(night, ramp(.12), .42 * (.55 + .45 * exp(-abs(from.x) * 1.5)));
            c = mix(c, mix(ground, horizon, haze), mood.x * smoothstep(70., 50., t));
        }
    }

    // Lanterns, going up.
    for (int layer = 0; layer < 3; ++layer) {
        float near = 1. + float(layer) * .8;
        vec2 q = vec2(p.x + camera.z * .4 * near, p.y - iTime * .018 * near - camera.w * .012 * near) * (7.5 / near);
        vec2 box = floor(q);
        if (hash(box + float(layer) * 17.) < .8) continue;
        vec2 place = .5 + .28 * vec2(sin(iTime * .4 + hash(box) * 40.), cos(iTime * .3 + hash(box + 4.) * 40.));
        float d = length((fract(q) - place) * vec2(1.15, 1.));
        float flicker = .8 + .2 * sin(iTime * 5. + hash(box) * 90.);
        c += (mix(hot, vec3(1., .86, .62), .5) * smoothstep(.07, .03, d) + mix(red, hot, .6) * .05 / (d * 9. + .25)) * flicker * (.35 + .22 * near) * (1. - mood.z) * smoothstep(.5, .25, abs(p.y)) * (1. - dark);
    }

    c *= mood.w;
    float calm = max(hush * here, .45 * smoothstep(.93, .97, uv.y));
    c = mix(c, ink * .8, calm);
    color = vec4(pow(clamp(c, 0., 1.), vec3(.94)), 1.);
}
