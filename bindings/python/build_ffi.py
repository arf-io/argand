from pathlib import Path
import os
import re
import subprocess
import sys
import tempfile

from cffi import FFI


COMPONENTS = ("posix_host", "gpu", "graph", "spatial", "simulation")
OPTIONAL_HEADERS = {
    "gpu.h": "gpu",
    "posix_host.h": "posix_host",
    "web_host.h": "web_host",
    "gtk_host.h": "gtk_host",
    "windows_host.h": "windows_host",
    "graph.h": "graph",
    "scene_graph.h": "graph",
    "spatial.h": "spatial",
    "spatial_mesh.h": "spatial",
    "spatial_surface.h": "spatial",
    "model_view.h": "spatial",
    "pins.h": "spatial",
    "camera_rig.h": "spatial",
    "backdrop.h": "spatial",
    "layer_raster.h": "spatial",
    "spatial_ribbon.h": "spatial",
    "graph_spatial.h": "spatial",
    "layer_view.h": "spatial",
    "scene_spatial.h": "spatial",
    "window_background_warp.h": "spatial",
    "weather.h": "spatial",
    "sky.h": "spatial",
    "stage_background.h": "spatial",
    "simulation.h": "simulation",
    "scene_simulation.h": "simulation",
    "simulation_view.h": "simulation",
}
OBJECT_MACRO = re.compile(r"^#\s*define\s+(ARGAND_[A-Z0-9_]+)\s+(\S.*?)\s*(?:/\*.*)?$")
FLOAT_LITERAL = re.compile(r"^(?:[0-9]*\.[0-9]+(?:[eE][-+]?[0-9]+)?|[0-9]+[eE][-+]?[0-9]+)$")
C_LINE_MARKER = re.compile(r'^#\s*(?:line\s+)?\d+\s+"([^"]+)"')
# Every callback signature the typed wrappers implement in Python. Each one
# takes the record's `void *` user value first, a handle on the Python
# callables (see argand/_bridge.py), except the component operations,
# whose first argument is the component state that already is one.
BRIDGE = {
    "": """
    ArgandResult argand_py_measure(const void *, ArgandMeasureContext *, ArgandConstraints, ArgandCellSize *);
    ArgandResult argand_py_layout(const void *, ArgandLayoutContext *, ArgandCellSize);
    ArgandResult argand_py_update(void *, ArgandUpdateInfo, ArgandUpdateReply *);
    ArgandResult argand_py_paint(const void *, ArgandPaintContext *, ArgandCellSize);
    ArgandResult argand_py_event(void *, ArgandEventContext *, const ArgandEvent *, ArgandEventReply *);
    void argand_py_dispose(void *);
    ArgandResult argand_py_output(void *, ArgandByteView);
    bool argand_py_focus_reveal(void *, const ArgandFocusReveal *, int32_t *);
    ArgandResult argand_py_hook_glyph(void *, ArgandPaintCell *, bool *);
    ArgandResult argand_py_hook_fill(void *, ArgandPaintFill *, bool *);
    ArgandResult argand_py_hook_before(void *, ArgandPaintContext *, ArgandCellSize);
    ArgandResult argand_py_hook_after(void *, ArgandPaintContext *, ArgandCellSize);
    ArgandResult argand_py_hook_blend(void *, ArgandPaintBlend *);
    ArgandResult argand_py_tap_glyph(void *, ArgandPlacedGlyph *, bool *);
    ArgandResult argand_py_tap_fill(void *, ArgandSurfaceFill *, bool *);
    ArgandResult argand_py_tap_blend(void *, ArgandSurfaceBlend *);
    ArgandResult argand_py_cell_shade(void *, const ArgandShadeSample *, ArgandShadeCell *, bool *);
    ArgandResult argand_py_depth_blend(void *, const ArgandFragmentBlend *, ArgandRgba *);
    ArgandResult argand_py_plot_ink(void *, const ArgandPlotInkAt *, ArgandRgba *);
    ArgandResult argand_py_plot_turn(void *, ArgandPoint, double *);
    ArgandResult argand_py_digits_ink(void *, ArgandDigitsSegment, ArgandRgba *);
    ArgandResult argand_py_digits_cell(void *, char, uint32_t, uint32_t, ArgandDigitsCell *);
    ArgandResult argand_py_post_process(void *, ArgandFrame *, ArgandTimeUs, ArgandMotionPolicy);
    ArgandResult argand_py_frame_color_map(void *, const ArgandFrameColor *, ArgandRgba *);
    ArgandGlyphInk argand_py_glyph_ink(void *, ArgandByteView);
    double argand_py_math_sine(void *, double);
    double argand_py_math_cosine(void *, double);
    double argand_py_math_arc_tangent(void *, double, double);
    double argand_py_math_square_root(void *, double);
    double argand_py_math_length(void *, double, double, double);
    ArgandRgba argand_py_mix_fn(void *, ArgandRgba, ArgandRgba, double);
    ArgandResult argand_py_caret_style(void *, ArgandCaretState *);
    ArgandResult argand_py_prompt_ink(void *, size_t, ArgandTimeUs, ArgandRgba *);
    bool argand_py_particle_birth(void *, uint64_t, ArgandTimeUs *);
    ArgandResult argand_py_particle_spawn(void *, const ArgandParticleContext *, ArgandParticleState *);
    ArgandResult argand_py_particle_integrate(void *, const ArgandParticleContext *, ArgandParticleState *, bool *);
    bool argand_py_cell_place(void *, ArgandCellPoint, ArgandCellPoint *);
    ArgandResult argand_py_paint_sampler(void *, ArgandPaintSample, double, ArgandColor *);
    ArgandResult argand_py_status_ink(void *, uint64_t, size_t, ArgandCellPoint, ArgandTimeUs, ArgandTint *);
    ArgandResult argand_py_text_transform(void *, const ArgandTextEffectSample *, ArgandTextPose *);
    ArgandResult argand_py_text_schedule(void *, const ArgandTextEffectSample *, ArgandTextSlot *);
    ArgandResult argand_py_scene_check(ArgandSceneContext *, const ArgandSceneArgs *, void *);
    ArgandResult argand_py_scene_apply(ArgandSceneContext *, const ArgandSceneArgs *, void *);
    ArgandResult argand_py_scene_collect(ArgandSceneContext *, const ArgandSceneArgs *, void *);
    ArgandResult argand_py_scene_save(ArgandSceneContext *, ArgandJsonWriter *, void *);
    ArgandResult argand_py_scene_load(ArgandSceneContext *, const ArgandJson *, uint32_t, void *);
    void argand_py_scene_destroy(void *);
    ArgandResult argand_py_scene_make(void *, const ArgandSceneArgs *, const ArgandJson *, uint32_t, void **);
    void argand_py_scene_release(void *, void *);
    ArgandResult argand_py_project_prepare(void *, ArgandScene *, const char *);
""",
    "spatial": """
    ArgandResult argand_py_fragment_shade(void *, const ArgandSpatialFragment *, ArgandRgba *);
    ArgandResult argand_py_backdrop_scalar(void *, const ArgandBackdropView *, ArgandBackdropSample, double *);
    ArgandResult argand_py_backdrop_color(void *, const ArgandBackdropView *, double, ArgandRgba *);
    ArgandResult argand_py_backdrop_threshold(void *, int32_t, int32_t, unsigned, double *);
    ArgandResult argand_py_backdrop_contrast(void *, const ArgandRgba[8], unsigned *);
""",
}


def bridge(selected):
    body = "".join(text for name, text in BRIDGE.items() if not name or name in selected)
    return f'\nextern "Python" {{\n{body}}}\n'


def components():
    selected = {name.strip() for name in os.environ.get("ARGAND_PYTHON_COMPONENTS", "").split(",")}
    selected.discard("")
    unknown = selected.difference(COMPONENTS)
    if unknown:
        raise ValueError(f"unknown Argand components: {', '.join(sorted(unknown))}")
    if "simulation" in selected:
        selected.add("spatial")
    return tuple(name for name in COMPONENTS if name in selected)


def resolve_sdk(root, selected):
    prefix = os.environ.get("ARGAND_SDK_PREFIX")
    if not prefix:
        raise ValueError("set ARGAND_SDK_PREFIX to the installed Argand C SDK")
    with tempfile.TemporaryDirectory(prefix="argand-python-sdk-") as temporary:
        path = Path(temporary)
        subprocess.run(
            ["cmake", "-S", str(root / "native"), "-B", str(path), "-DCMAKE_BUILD_TYPE=Release",
             f"-DARGAND_SDK_PREFIX={Path(prefix).resolve(strict=True)}",
             f"-DARGAND_PYTHON_COMPONENTS={';'.join(selected)}"],
            check=True,
        )
        result = path / "Release"
        include_dirs = (result / "include-dirs").read_text().splitlines()
        archives = (result / "archives").read_text().splitlines()
        link_options = [line for line in (result / "link-options").read_text().splitlines() if line]
        compiler = (result / "compiler").read_text().strip()
        frontend = (result / "compiler-frontend").read_text().strip()
    return compiler, frontend, include_dirs, archives, link_options


def preprocess(compiler, frontend, includes, source):
    if frontend == "MSVC":
        with tempfile.TemporaryDirectory(prefix="argand-python-headers-") as temporary:
            translation_unit = Path(temporary) / "api.c"
            translation_unit.write_text(source, encoding="utf-8")
            return subprocess.run(
                [compiler, "/nologo", "/E", "/TC", "/std:c11",
                 *(f"/I{directory}" for directory in includes), str(translation_unit)],
                capture_output=True, text=True, check=True,
            ).stdout
    return subprocess.run(
        [compiler, "-E", "-std=c99", "-x", "c", *(f"-I{directory}" for directory in includes), "-"],
        input=source, capture_output=True, text=True, check=True,
    ).stdout


def installed_api(compiler, frontend, includes, selected):
    public = {(Path(directory) / "argand").resolve() for directory in includes}
    names = sorted({
        header.name for directory in public for header in directory.glob("*.h")
        if header.name not in OPTIONAL_HEADERS or OPTIONAL_HEADERS[header.name] in selected
    })
    source = "".join(f"#include <argand/{name}>\n" for name in names)
    output = preprocess(compiler, frontend, includes, source)
    declarations = []
    header = None
    for line in output.splitlines():
        location = C_LINE_MARKER.match(line)
        if location:
            header = Path(location[1]).parent.resolve() in public
        elif header:
            declarations.append(line)
    return source, "\n".join(declarations)


def object_macros(includes, names):
    """The integer and floating constants the public headers define as macros."""
    public = [(Path(directory) / "argand").resolve() for directory in includes]
    integers, floats = [], []
    for name in names:
        for directory in public:
            header = directory / name
            if not header.is_file():
                continue
            for line in header.read_text(encoding="utf-8").splitlines():
                macro = OBJECT_MACRO.match(line)
                if macro is None:
                    continue
                (floats if FLOAT_LITERAL.match(macro[2]) else integers).append(macro[1])
            break
    return sorted(set(integers)), sorted(set(floats))


def make_builder():
    selected = components()
    compiler, frontend, includes, archives, link_options = resolve_sdk(Path(__file__).resolve().parent, selected)
    source, declarations = installed_api(compiler, frontend, includes, selected)
    names = re.findall(r"<argand/([^>]+)>", source)
    integers, floats = object_macros(includes, names)
    flags = sum(1 << bit for bit, name in enumerate(COMPONENTS) if name in selected)
    source += f"\n#define ARGAND_PYTHON_COMPONENTS_MASK {flags}\n"
    builder = FFI()
    # A floating macro cannot be a cdef constant, so it is a const variable.
    source += "".join(f"\nstatic const double argand_const_{name} = {name};\n" for name in floats)
    constants = "\n" + "".join(f"#define {name} ...\n" for name in integers) + "#define ARGAND_PYTHON_COMPONENTS_MASK ...\n"
    constants += "".join(f"const double argand_const_{name};\n" for name in floats)
    builder.cdef(declarations + constants + bridge(selected))
    linker = list(link_options)
    if sys.platform == "darwin":
        linker.append("-Wl,-exported_symbol,_PyInit__native")
    elif sys.platform.startswith("linux"):
        linker.append("-Wl,--exclude-libs,ALL")
    builder.set_source(
        "argand._native", source,
        include_dirs=includes, extra_objects=archives, extra_link_args=linker,
        libraries=[] if os.name == "nt" else ["m", "dl"] if sys.platform.startswith("linux") else ["m"],
    )
    return builder


builder = make_builder()
