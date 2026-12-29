/// The scene of the example: what a program would keep in a file of its own.
let bay = #"""
[
 {"op": "define", "path": "/tide", "value": 62},
 {"op": "paint", "id": "haze", "kind": "palette", "field": {"pattern": "aurora", "scaleX": 90, "scaleY": 30, "rotation": "swing", "rotationPeriodUs": 24000000, "swingDegrees": 20},
  "palette": {"colors": ["#0b1220", "#15304a", "#2a1f4a", "#0b1220"], "address": "reflect"}},
 {"op": "material", "id": "haze-mat", "fill": "haze", "repaintUs": 33333},
 {"op": "panel", "id": "screen", "fill": "#0b1220", "material": "haze-mat"},
 {"op": "box", "id": "page", "parent": "screen", "kind": "column", "padding": {"left": 3, "top": 1, "right": 3, "bottom": 1}, "gap": 1, "item": {"growColumns": true},
  "items": [{"rows": {"min": 1, "max": 1, "bounded": true}, "growColumns": true}, {"growColumns": true, "growRows": true}, {"rows": {"min": 1, "max": 1, "bounded": true}, "growColumns": true}, {"rows": {"min": 1, "max": 1, "bounded": true}, "growColumns": true}]},
 {"op": "label", "id": "title", "parent": "page", "text": "T H E   B A Y ,   I N S I D E   S W I F T", "foreground": "#fff1da"},
 {"op": "panel", "id": "tide-panel", "parent": "page", "framed": true, "glyphs": {"style": "rounded"}, "border": {"foreground": "#3f6286"}, "fill": "#0d1a2ccc",
  "title": {"text": " TIDE ", "style": {"foreground": "#8fc7ff"}}, "padding": {"left": 2, "top": 1, "right": 2, "bottom": 1}},
 {"op": "box", "id": "tide-row", "parent": "tide-panel", "kind": "row", "gap": 3, "items": [{"columns": {"min": 18, "max": 18, "bounded": true}, "growRows": true}, {"growColumns": true, "growRows": true}]},
 {"op": "digits", "id": "tide", "parent": "tide-row", "value": {"expression": {"path": "/tide"}}, "face": "segments", "sampling": "octant", "foreground": "#ffb86b", "stroke": 4},
 {"op": "plot", "id": "day", "parent": "tide-row", "kind": "line", "sampling": "braille", "foreground": "#4f8fd0", "domain": {"x": {"min": 0, "max": 24}, "y": {"min": 0, "max": 100}}, "data": [{"x": 0, "y": 50.1}, {"x": 1, "y": 68.5}, {"x": 2, "y": 82.4}, {"x": 3, "y": 88.4}, {"x": 4, "y": 85.2}, {"x": 5, "y": 73.9}, {"x": 6, "y": 57.3}, {"x": 7, "y": 39.9}, {"x": 8, "y": 25.9}, {"x": 9, "y": 18.8}, {"x": 10, "y": 20.1}, {"x": 11, "y": 29.3}, {"x": 12, "y": 43.8}, {"x": 13, "y": 60.0}, {"x": 14, "y": 73.8}, {"x": 15, "y": 81.7}, {"x": 16, "y": 82.1}, {"x": 17, "y": 75.0}, {"x": 18, "y": 62.3}, {"x": 19, "y": 47.6}, {"x": 20, "y": 34.3}, {"x": 21, "y": 25.9}, {"x": 22, "y": 24.2}, {"x": 23, "y": 29.4}, {"x": 24, "y": 40.1}]},
 {"op": "progress", "id": "level", "parent": "page", "value": {"expression": {"path": "/tide"}}, "maximum": 100, "filled": {"foreground": "#8fc7ff", "background": "#16283d"}, "remaining": {"foreground": "#24415f", "background": "#16283d"}, "ramp": {"kind": "eighths-right"}},
 {"op": "box", "id": "row", "parent": "page", "kind": "row", "gap": 2},
 {"op": "button", "id": "throw", "parent": "row", "label": " Throw a bottle ", "focusable": true, "hitTestable": true,
  "style": {"normal": {"foreground": "#fff1da", "background": "#2f4f7a"}, "focused": {"foreground": "#ffffff", "background": "#42699e"}, "engaged": {"foreground": "#0b1220", "background": "#ffb86b"}, "marks": {}}},
 {"op": "checkbox", "id": "lamp", "parent": "row", "label": "Lighthouse", "checked": true, "focusable": true, "hitTestable": true,
  "style": {"normal": {"foreground": "#cfe3ff", "background": "#0b1220"}, "focused": {"foreground": "#ffffff", "background": "#1d3350"}, "engaged": {"foreground": "#0b1220", "background": "#ffb86b"},
   "marks": {"checkboxOff": "○ ", "checkboxOn": "● ", "radioOff": "", "radioOn": "", "listOff": "", "listOn": "", "choiceDisabled": ""}}},
 {"op": "trigger", "id": 1, "source": "/tide", "threshold": 0, "event": "/element/throw/button-activated", "commands": [{"op": "throw-bottle"}]}
]
"""#
