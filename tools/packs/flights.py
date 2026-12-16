"""The camera flights pack (packs/flights.json), called from make_packs.py.

Every flight is a flight plan of the scene vocabulary (docs/SCENE.md, `flight`;
steps, cruise and orbit plans of <argand/camera_rig.h>), nothing more. An
entry flies a star sky on its own and can also be given, with `place` and
`target`, to a backdrop or a layer view that is already on the screen (their
camera takes a flight) or to a model view (which takes azimuth, elevation and
distance, so the entry gives the move as the orbit that matches it).

Speed, sweep and size are parameters where a plan's field is a number.
"""

import copy

from exhibit_packs import knot_obj

SPEED = {"default": 6, "help": "Units a second along the path."}
EXPOSURE = 450000


def steps_plan(steps, origin=None, repeat=True, eased=None, **extra):
    plan = {"kind": "steps", "origin": {"position": [0, 0, 0], "yaw": 0, "pitch": 0, "roll": 0, **(origin or {})},
            "lookPitchMin": -90, "lookPitchMax": 90, "steps": steps}
    if repeat:
        plan["repeat"] = True
    if eased:
        plan.update({"profile": "eased", "easing": eased})
    plan.update(extra)
    return plan


def step(kind, seconds, speed="$(speed)", **fields):
    return {"kind": kind, "durationUs": int(seconds * 1e6), "speed": speed, **fields}


def heading_plan(yaw, pitch):
    """A cruise plan that travels along a heading other than the view's: backwards, sideways, upwards."""
    return {"kind": "cruise", "cruiseSpeed": "$(speed)", "heading": True, "headingYaw": yaw, "headingPitch": pitch,
            "origin": {"position": [0, 0, 0], "yaw": 0, "pitch": 0, "roll": 0}}


def orbit_plan(position, law, period, target=(0, 0, 0), bank=0, **orbit):
    return {"kind": "orbit", "origin": {"position": list(position), "yaw": 0, "pitch": 0, "roll": 0},
            "orbit": {"law": law, "target": list(target), "periodSeconds": period, "bank": bank, **orbit}}


def wave(minimum, maximum, period, shape="sine", phase=0):
    return {"expression": {"wave": {"shape": shape, "periodUs": int(period * 1e6), "min": minimum, "max": maximum, "phase": phase}}}


def track(keys, repeat="loop"):
    return {"expression": {"track": {"keys": [{"atUs": int(t * 1e6), "value": v, **({"easing": e} if e else {})} for t, v, e in keys],
                                     "repeat": repeat}}}


def turning(rate):
    return {"expression": {"multiply": [{"time": "s"}, rate]}}


def flights():
    """name -> (title, description, plan, model-view orbit, params)"""
    p = {}
    p["push-in"] = ("Push in", "Surges forward, eases to a stop, waits, and surges again.",
                    steps_plan([step("cruise", 6, "$(speed)"), step("cruise", 3, 0)], eased="ease-in-out"),
                    {"azimuth": 0.6, "elevation": 0.2, "distance": track([(0, 9, "ease-in-out"), (6, 4, None), (9, 4, "ease-in-out"), (15, 9, None)])},
                    {"speed": {"default": 14, "help": "Units a second at the surge's peak."}})
    p["pull-out"] = ("Pull out", "Backs away at a steady speed while the view stays on what it left: the travel heading is half a turn from the view.",
                     heading_plan(180, 0),
                     {"azimuth": 0.6, "elevation": 0.2, "distance": track([(0, 3.5, "ease-in-out"), (6, 9, None), (9, 9, "ease-in-out"), (15, 3.5, None)])},
                     {"speed": {"default": 14, "help": "Units a second."}})
    p["crane-up"] = ("Crane up", "Rises straight up at a steady speed while the view stays level ahead: the travel heading is a quarter turn above the view.",
                     heading_plan(0, 90),
                     {"azimuth": 0.5, "distance": 6, "elevation": track([(0, -0.35, "smooth"), (7, 1.0, None), (9, 1.0, "smooth"), (16, -0.35, None)])},
                     {"speed": {"default": 12, "help": "Units a second."}})
    p["dolly-sideways"] = ("Dolly sideways", "Slides to the right at a steady speed while the view looks straight ahead.",
                           heading_plan(90, 0),
                           {"distance": 5, "elevation": 0.15, "azimuth": wave(-0.9, 0.9, 12)},
                           {"speed": {"default": 10, "help": "Units a second."}})
    p["orbit-level"] = ("Orbit, level", "Circles a point ahead at its own height, always looking at it.",
                        orbit_plan([0, 0, 30], "stable", "$(period)", bank=6),
                        {"azimuth": turning("$(rate)"), "elevation": 0.0, "distance": 6},
                        {"period": {"default": 30, "help": "Seconds for one circle."}, "rate": {"default": 0.5, "help": "Radians a second of the model's turn."}})
    p["orbit-high"] = ("Orbit, high", "Circles from high above, looking down on the point.",
                       orbit_plan([0, 24, 26], "stable", "$(period)", bank=0),
                       {"azimuth": turning("$(rate)"), "elevation": 1.05, "distance": 6},
                       {"period": {"default": 30, "help": "Seconds for one circle."}, "rate": {"default": 0.5, "help": "Radians a second of the model's turn."}})
    p["orbit-low"] = ("Orbit, low", "Circles from below the point, looking up at it.",
                      orbit_plan([0, -20, 24], "stable", "$(period)", bank=0),
                      {"azimuth": turning("$(rate)"), "elevation": -0.7, "distance": 6},
                      {"period": {"default": 30, "help": "Seconds for one circle."}, "rate": {"default": 0.5, "help": "Radians a second of the model's turn."}})
    p["spiral-in"] = ("Spiral in", "Circles the point and closes on it, faster as it nears.",
                      orbit_plan([0, 4, 36], "falling", 24, radialRate="$(closing)", minRadius=7),
                      {"azimuth": turning(0.6), "elevation": 0.3, "distance": track([(0, 9, "ease-in"), (14, 3.2, None)], "loop")},
                      {"closing": {"default": 2.5, "help": "Units a second of closing at first."}})
    p["spiral-out"] = ("Spiral out", "Starts close to the point and circles away from it.",
                       orbit_plan([0, 4, 9], "escape", 24, radialRate="$(opening)"),
                       {"azimuth": turning(0.6), "elevation": 0.3, "distance": track([(0, 3.2, "ease-out"), (14, 9, None)], "loop")},
                       {"opening": {"default": 2.5, "help": "Units a second of opening."}})
    p["figure-eight"] = ("Figure of eight", "Two banked loops in opposite directions, over and over.",
                         steps_plan([step("turn", 12, "$(speed)", degrees="$(sweep)", bank=24, coordinated=True),
                                     step("turn", 12, "$(speed)", degrees="$(back)", bank=-24, coordinated=True)]),
                         {"distance": 5, "azimuth": wave(-1.3, 1.3, 10), "elevation": wave(-0.15, 0.6, 5)},
                         {"speed": {"default": 7, "help": "Units a second."}, "sweep": {"default": 360, "help": "Degrees of the first loop."}, "back": {"default": -360, "help": "Degrees of the second loop, the other way."}})
    p["slalom"] = ("Slalom", "Fast, weaving left and right between invisible gates.",
                   steps_plan([step("turn", 2, "$(speed)", degrees=40, bank=26, coordinated=True),
                               step("turn", 2, "$(speed)", degrees=-80, bank=-26, coordinated=True),
                               step("turn", 2, "$(speed)", degrees=80, bank=26, coordinated=True),
                               step("turn", 2, "$(speed)", degrees=-40, bank=-26, coordinated=True)]),
                   {"distance": 5, "elevation": 0.2, "azimuth": wave(-0.8, 0.8, 4)},
                   {"speed": {"default": 16, "help": "Units a second."}})
    p["barrel-roll"] = ("Barrel roll", "Flies straight, rolls once about its own axis, flies straight again.",
                        steps_plan([step("roll", 4, "$(speed)", degrees=360), step("cruise", 4, "$(speed)")]),
                        {"azimuth": 0.6, "distance": 5, "elevation": 0.3, "transform": {"rotationAxis": [0, 0, 1],
                                                                                    "rotationRadians": track([(0, 0, "smooth"), (4, 6.283, None), (8, 6.283, None)])}},
                        {"speed": {"default": 7, "help": "Units a second."}})
    p["dive-recover"] = ("Dive and recover", "A steep dive, a hard pull out and a level run.",
                         steps_plan([step("dive", 3.5, "$(speed)", degrees="$(depth)"), step("climb", 4.5, "$(speed)", degrees="$(depth)"), step("cruise", 3, "$(speed)")]),
                         {"azimuth": 0.4, "distance": 5, "elevation": track([(0, 0.5, "ease-in"), (3.5, -0.9, "ease-out"), (8, 0.5, None), (11, 0.5, None)])},
                         {"speed": {"default": 9, "help": "Units a second."}, "depth": {"default": 55, "help": "Degrees of the dive."}})
    p["whip-pan"] = ("Whip pan", "Stands still, snaps the view across, holds, and snaps back.",
                     steps_plan([step("turn", 0.5, 0, degrees="$(sweep)"), step("cruise", 3, 0), step("turn", 0.5, 0, degrees="$(back)"), step("cruise", 3, 0)],
                                eased="ease-in-out"),
                     {"distance": 5, "elevation": 0.2, "azimuth": track([(0, -0.9, "ease-in-out"), (0.5, 0.9, None), (3.5, 0.9, "ease-in-out"), (4, -0.9, None), (7, -0.9, None)])},
                     {"sweep": {"default": 70, "help": "Degrees of the snap across."}, "back": {"default": -70, "help": "Degrees of the snap back."}})
    p["reveal-behind"] = ("Reveal from behind", "Starts facing away, swings round to the scene while moving in, then flies on.",
                          steps_plan([step("turn", 5, "$(speed)", degrees="$(sweep)"), step("cruise", 3600, "$(speed)")], origin={"yaw": 180}, repeat=False, eased="smooth"),
                          {"distance": track([(0, 8, "smooth"), (5, 4, None)], "once"), "elevation": 0.2, "azimuth": track([(0, 3.14, "smooth"), (5, 0.4, None)], "once")},
                          {"speed": {"default": 2.5, "help": "Units a second."}, "sweep": {"default": 180, "help": "Degrees of the swing."}})
    p["slow-drift"] = ("Slow drift", "Floats up and to the side, barely moving, the view held still.",
                       heading_plan(40, 10),
                       {"distance": 6, "elevation": wave(0.1, 0.3, 40), "azimuth": wave(-0.2, 0.2, 50)},
                       {"speed": {"default": 0.6, "help": "Units a second."}})
    p["handheld-sway"] = ("Handheld sway", "Walks forward with the small turns, tilts and rolls of a camera held in the hands.",
                          steps_plan([step("cruise", 2.6, "$(speed)", yaw=2.2, pitch=1.4, roll=1.2), step("cruise", 2.2, "$(speed)", yaw=-3.4, pitch=-2.1, roll=-1.8),
                                      step("cruise", 2.9, "$(speed)", yaw=2.6, pitch=1.2, roll=1.6), step("cruise", 2.3, "$(speed)", yaw=-1.4, pitch=-0.5, roll=-1.0)]),
                          {"distance": 5, "azimuth": {"expression": {"add": [wave(-0.08, 0.08, 2.6)["expression"], wave(-0.05, 0.05, 1.7)["expression"]]}},
                           "elevation": {"expression": {"add": [0.25, wave(-0.05, 0.05, 2.2)["expression"]]}}},
                          {"speed": {"default": 1.5, "help": "Units a second."}})
    p["square-circuit"] = ("Square circuit", "Straight legs and square corners: a route through four points.",
                           steps_plan([s for _ in range(4) for s in (step("cruise", 4, "$(speed)"), step("turn", 1.6, "$(speed)", degrees="$(corner)", bank=14, coordinated=True))]),
                           {"distance": 5, "elevation": 0.25, "azimuth": track([(0, 0, "smooth"), (4, 0, "smooth"), (5.6, 1.57, None), (9.6, 1.57, "smooth"), (11.2, 3.14, None),
                                                                                 (15.2, 3.14, "smooth"), (16.8, 4.71, None), (20.8, 4.71, "smooth"), (22.4, 6.28, None)])},
                           {"speed": {"default": 8, "help": "Units a second."}, "corner": {"default": 90, "help": "Degrees of each corner; its sign is the direction."}})
    p["landing-approach"] = ("Landing approach", "A shallow glide down, a flare, and a slow roll-out.",
                             steps_plan([step("dive", 1, "$(speed)", degrees=5), step("cruise", 10, "$(speed)"), step("climb", 2, "$(speed)", degrees=5), step("cruise", 3600, "$(rollout)")],
                                        origin={"position": [0, 25, -40]}, repeat=False),
                             {"azimuth": 0.4, "distance": track([(0, 9, "ease-out"), (13, 3.5, None)], "once"), "elevation": track([(0, 0.45, "ease-in-out"), (13, 0.05, None)], "once")},
                             {"speed": {"default": 12, "help": "Units a second on the glide."}, "rollout": {"default": 1, "help": "Units a second after the flare."}})
    return p


# The moment a flight reads best in a still, and an exposure long enough to draw its trails there.
PREVIEW_AT = {"push-in": 2.5, "barrel-roll": 2.0, "whip-pan": 0.25, "reveal-behind": 2.0, "landing-approach": 4.0}
EXPOSURE_OF = {"push-in": 1000000, "pull-out": 1000000, "landing-approach": 1200000, "crane-up": 700000, "slow-drift": 2500000, "handheld-sway": 1500000, "whip-pan": 120000, "barrel-roll": 600000, "reveal-behind": 700000}


def build(el, component):
    out = []
    for name, (title, description, plan, orbit, params) in flights().items():
        camera = {"flight": plan, "exposureUs": EXPOSURE_OF.get(name, EXPOSURE)}
        out.append(component(
            name, title, description + " Flies a star sky on its own; dropped on a backdrop, a layer view or a model view, it flies that camera.",
            (60, 16),
            [el("backdrop", "$id", frameUs=33000, layers=[{"kind": "field", "field": {"sky": "solid", "skyOptions": {"background": "$ink"}}},
                                                        {"kind": "stars", "stars": {"sky": "source"}}],
                view={"background": "$ink", "fovDegrees": 70, "nearDepth": 0.1, "farDepth": 1000, "camera": camera})],
            params=params, targets={"backdrop": {"view": {"camera": camera}}, "layer-view": {"view": {"camera": {"flight": plan}}}, "model-view": orbit},
            preview={"size": [60, 16], "atUs": int(PREVIEW_AT.get(name, 6.0) * 1e6)}))
    return out
