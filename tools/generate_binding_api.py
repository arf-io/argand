#!/usr/bin/env python3
"""Generate the C ABI bridge used by the Go and WebAssembly packages."""

import argparse
import json
from pathlib import Path
import re
import subprocess


ROOT = Path(__file__).resolve().parents[1]
HEADERS = ROOT / "include" / "argand"
OPTIONAL = {
    "graph": ("graph.h", "scene_graph.h"),
    "spatial": ("spatial.h", "spatial_mesh.h", "spatial_surface.h", "model_view.h", "pins.h", "camera_rig.h",
                "backdrop.h", "layer_raster.h", "spatial_ribbon.h", "graph_spatial.h", "layer_view.h",
                "scene_spatial.h", "window_background_warp.h", "weather.h", "sky.h", "stage_background.h"),
    "simulation": ("simulation.h", "simulation_view.h", "scene_simulation.h"),
    "gpu": ("gpu.h",),
    "posix_host": ("posix_host.h",),
    "web_host": ("web_host.h",),
    "gtk_host": ("gtk_host.h",),
    "windows_host": ("windows_host.h",),
}
# Optional modules whose headers include another optional module's headers.
DEPENDENCIES = {"simulation": ("spatial",)}
PRIMITIVES = {
    "_Bool", "char", "int", "unsigned int", "float", "double", "size_t", "ptrdiff_t",
    "uintptr_t", *(f"{sign}int{bits}_t" for sign in ("", "u") for bits in (8, 16, 32, 64)),
}
MACROS = {"ARGAND_ABI_VERSION", "ARGAND_FINGER_PIXELS", "ARGAND_CHOICE_NONE", "ARGAND_MENU_NONE", "ARGAND_TABS_NONE", "ARGAND_BREADCRUMB_NONE",
          "ARGAND_SPLIT_NONE", "ARGAND_TABLE_NONE", "ARGAND_LANES_NONE", "ARGAND_DIFF_NONE", "ARGAND_TERMINAL_NO_SCROLLBACK", "ARGAND_TERMINAL_END", "ARGAND_BIDI_REMOVED_LEVEL", "ARGAND_JSON_NONE", "ARGAND_FORM_NONE", "ARGAND_DATA_NUMBER_LIMIT",
          "ARGAND_GLASS_FROST_MAX"}
OUTPUTS = ("bindings/go/raw_api.inc", "bindings/typescript/native/raw_api.inc")


def declarations(clang, headers):
    source = "".join(f"#include <argand/{name}>\n" for name in headers)
    command = [clang, "-I", str(HEADERS.parent), "-std=c99", "-x", "c", "-",
               "-Xclang", "-ast-dump=json", "-fsyntax-only"]
    return json.loads(subprocess.check_output(command, input=source.encode()))["inner"]


def normalize(name):
    if "(unnamed " in name:
        return "aggregate"
    return name


def fields(record, prefix=""):
    anonymous = None
    for member in record.get("inner", []):
        if member["kind"] == "RecordDecl":
            anonymous = member
        if member["kind"] != "FieldDecl":
            continue
        name = prefix + member["name"]
        kind = normalize(member["type"]["qualType"])
        yield name, kind
        if kind == "aggregate":
            if anonymous is None:
                raise ValueError(f"Missing declaration for {name}")
            yield from fields(anonymous, name + ".")
        anonymous = None


def public_declarations(decls):
    functions, types, constants, callbacks = {}, {}, set(), {}
    records = {item["id"]: item for item in decls if item["kind"] == "RecordDecl"}
    named_records = {f"{record['tagUsed']} {record['name']}": record
                     for record in records.values()
                     if record.get("name") and record.get("completeDefinition")}
    for item in decls:
        name = item.get("name", "")
        kind = item["kind"]
        if kind == "FunctionDecl" and name.startswith("argand_"):
            if item.get("variadic"):
                raise ValueError(f"Unsupported variadic declaration {name}")
            signature = item["type"]["qualType"]
            result = signature[:signature.index("(")].strip()
            args = [{"name": arg["name"], "type": arg["type"]["qualType"]}
                    for arg in item.get("inner", []) if arg["kind"] == "ParmVarDecl"]
            functions[name] = {"result": result, "args": args}
        if kind == "EnumDecl":
            constants.update(val["name"] for val in item.get("inner", [])
                             if val["kind"] == "EnumConstantDecl" and val["name"].startswith("ARGAND_"))
        if kind != "TypedefDecl" or not name.startswith("Argand"):
            continue
        alias = item["type"]["qualType"]
        if "(*)" in alias:
            callbacks[name] = alias
        record = named_records.get(alias)
        if record is None:
            for part in item.get("inner", []):
                declaration = part.get("ownedTagDecl", part.get("decl", {}))
                if declaration.get("id") in records:
                    record = records[declaration["id"]]
                    break
        if record and record.get("completeDefinition"):
            types[name] = dict(fields(record))
            for field, value in types[name].items():
                if "(*)" in value:
                    callbacks[f"{name}.{field}"] = value
        elif not alias.startswith(("struct ", "union ")):
            types[name] = {}
    return functions, types, constants, callbacks


CONTEXTS = ("void *", "const void *")


def callback_signature(name, declaration):
    """Return the result, the arguments and the index of the opaque context.

    The context is the first argument, or the last when the first is not
    opaque (scene ops take theirs last). A callback without one (a bare
    function address the consumer checks by signature) has no proxy."""
    result, args = declaration.split("(*)", maxsplit=1)
    args = args[1:-1].split(", ")
    if "(" in "".join(args):
        raise ValueError(f"{name} takes a function argument")
    if args and args[0] in CONTEXTS:
        return result.strip(), args, 0
    if len(args) > 1 and args[-1] in CONTEXTS:
        return result.strip(), args, len(args) - 1
    if args == ["void"]:
        return result.strip(), [], None
    raise ValueError(f"{name} does not take an opaque callback context")


class Generator:
    def __init__(self):
        self.sections = []
        self.known_functions = set()
        self.known_types = set()
        self.known_constants = set()
        self.known_callbacks = set()

    def add_module(self, name, headers, declarations):
        functions, types, constants, callbacks = public_declarations(declarations)
        if not self.sections:
            types.update({kind: {} for kind in PRIMITIVES})
            constants.update(MACROS)
        functions = {k: functions[k] for k in sorted(functions.keys() - self.known_functions)}
        types = {k: types[k] for k in sorted(types.keys() - self.known_types)}
        constants = sorted(constants - self.known_constants)
        callbacks = {k: callbacks[k] for k in sorted(callbacks.keys() - self.known_callbacks)}
        self.known_functions.update(functions)
        self.known_types.update(types)
        self.known_constants.update(constants)
        self.known_callbacks.update(callbacks)
        self.sections.append((name, headers, functions, types, constants, callbacks))

    def output(self):
        modules = []
        cases_size, cases_call, cases_constant, cases_callback = [], [], [], []
        lines = [
            "/* Generated by tools/generate_binding_api.py. */",
            "#include <stddef.h>", "#include <stdint.h>", "#include <string.h>",
            "#if defined(__wasm__)",
            "#define ARGAND_BINDING_EXPORT(name) __attribute__((export_name(#name)))",
            '__attribute__((import_module("argand"), import_name("raw_callback")))',
            "extern void argand_binding_host_callback(uintptr_t context, uint32_t id, uintptr_t result,",
            "                                     const uintptr_t *args, uint32_t count);",
            "#else", "#define ARGAND_BINDING_EXPORT(name)",
            "extern void argand_binding_host_callback(uintptr_t context, uint32_t id, uintptr_t result,",
            "                                     uintptr_t *args, uint32_t count);",
            "#endif", "",
        ]
        sizes = {}

        def size_id(expression, new_cases):
            if expression not in sizes:
                sizes[expression] = len(sizes) + 1
                new_cases.append(f"    case {sizes[expression]}: return {expression};")
            return sizes[expression]

        function_id, constant_id, callback_id = 0, 0, 0
        for module_index, (name, headers, functions, types, constants, callbacks) in enumerate(self.sections):
            guard = f"defined(ARGAND_BINDING_{name})" if name != "argand" else None
            includes = [f"#include <argand/{header}>" for header in headers]
            lines.extend(guarded(guard, includes))
            types_json, constants_json, size_cases, call_cases, constant_cases = {}, {}, [], [], []
            for kind, members in types.items():
                types_json[kind] = {
                    "size": size_id(f"sizeof({kind})", size_cases),
                    "fields": {
                        field: {"type": field_type,
                                "offset": size_id(f"offsetof({kind}, {field})", size_cases),
                                "size": size_id(f"sizeof((({kind} *)0)->{field})", size_cases)}
                        for field, field_type in members.items()
                    },
                }
            for function, signature in functions.items():
                function_id += 1
                signature["id"] = function_id
                args = signature["args"]
                result = signature["result"]
                call_cases.extend([f"    case {function_id}: {{",
                                   f"        if (count != {len(args)}) return 0;"])
                for i, arg in enumerate(args):
                    call_cases.append(f"        {declare(arg['type'], f'a{i}')};")
                    call_cases.append(f"        memcpy(&a{i}, (const void *)args[{i}], sizeof(a{i}));")
                call = f"{function}({', '.join(f'a{i}' for i in range(len(args)))})"
                if result == "void":
                    call_cases.append(f"        {call};")
                else:
                    call_cases.extend([f"        {result} value = {call};",
                                       "        memcpy((void *)result, &value, sizeof(value));"])
                call_cases.extend(["        return 1;", "    }"])
            for constant in constants:
                constant_id += 1
                constants_json[constant] = constant_id
                constant_cases.append(f"    case {constant_id}: return (uint64_t){constant};")
            callback_json, callback_defs, callback_cases = {}, [], []
            for callback, declaration in callbacks.items():
                result, args, context = callback_signature(callback, declaration)
                if context is None:
                    continue
                callback_id += 1
                function = f"argand_binding_proxy_{callback_id}"
                others = [index for index in range(len(args)) if index != context]
                callback_json[callback] = {
                    "id": callback_id, "result": result,
                    "args": [{"name": f"arg{index}", "type": args[index]} for index in others],
                }
                if context:
                    callback_json[callback]["context"] = context
                signature = ", ".join(declare(arg, f"a{index}") for index, arg in enumerate(args))
                callback_defs.extend(["", f"static {result} {function}({signature})", "{"])
                if others:
                    slots = ", ".join(f"(uintptr_t)&a{i}" for i in others)
                    callback_defs.append(f"    uintptr_t args[] = {{{slots}}};")
                output = "0"
                if result == "ArgandResult":
                    callback_defs.append(f"    {result} value = ARGAND_RESULT_CALLBACK_FAILED;")
                elif result != "void":
                    callback_defs.extend([f"    {result} value;", "    memset(&value, 0, sizeof(value));"])
                if result != "void":
                    output = "(uintptr_t)&value"
                argument = "args" if others else "NULL"
                callback_defs.append(
                    f"    argand_binding_host_callback((uintptr_t)a{context}, {callback_id}, "
                    f"{output}, {argument}, {len(others)});")
                if result != "void":
                    callback_defs.append("    return value;")
                callback_defs.append("}")
                callback_cases.append(f"    case {callback_id}: return (uintptr_t){function};")
            lines.extend(guarded(guard, callback_defs))
            schema = {"module": name, "headers": list(headers), "types": types_json, "functions": functions,
                      "constants": constants_json, "callbacks": callback_json}
            data = json.dumps(schema, separators=(",", ":"))
            body = [f"static const char schema_{name}[] ="]
            body.extend("    " + json.dumps(data[i:i + 160]) for i in range(0, len(data), 160))
            body[-1] += ";"
            lines.extend(guarded(guard, body))
            modules.extend(guarded(guard, [f"    case {module_index}: return schema_{name};"]))
            cases_size.extend(guarded(guard, size_cases))
            cases_call.extend(guarded(guard, call_cases))
            cases_constant.extend(guarded(guard, constant_cases))
            cases_callback.extend(guarded(guard, callback_cases))
        for signature, cases, missing in (
            ("const char *argand_binding_schema(uint32_t id)", modules, "NULL"),
            ("size_t argand_binding_layout(uint32_t id)", cases_size, "0"),
            ("uint64_t argand_binding_constant(uint32_t id)", cases_constant, "0"),
            ("uintptr_t argand_binding_callback_address(uint32_t id)", cases_callback, "0"),
            ("int argand_binding_call(uint32_t id, uintptr_t result, const uintptr_t *args, uint32_t count)",
             cases_call, "0"),
        ):
            name = re.search(r"argand_binding_\w+", signature)[0]
            lines.extend(["", f"ARGAND_BINDING_EXPORT({name})", signature, "{", "    switch (id) {",
                          *cases, f"    default: return {missing};", "    }", "}"])
        lines.insert(1, f"#define ARGAND_BINDING_MODULE_COUNT {len(self.sections)}")
        lines += ["", "ARGAND_BINDING_EXPORT(argand_binding_module_count)", "uint32_t argand_binding_module_count(void)",
                  "{", "    return ARGAND_BINDING_MODULE_COUNT;", "}", ""]
        return "\n".join(lines)


def declare(kind, name):
    """Declare name with a C type, placing it inside a function pointer declarator."""
    return kind.replace("(*)", f"(*{name})", 1) if "(*)" in kind else f"{kind} {name}"


def guarded(guard, lines):
    return [f"#if {guard}", *lines, "#endif"] if guard and lines else lines


def included(header):
    """Every Argand header a header includes, transitively."""
    seen, pending = set(), [header]
    while pending:
        text = (HEADERS / pending.pop()).read_text()
        for name in re.findall(r"#include <argand/(\w+\.h)>", text):
            if name not in seen:
                seen.add(name)
                pending.append(name)
    return seen


def check_modules(parser):
    """Each optional header must be one the SDK installs with its library, and
    a header may only include its own module, its dependencies and the core."""
    excluded = {header for header in re.findall(r'PATTERN "(\w+\.h)" EXCLUDE', (ROOT / "CMakeLists.txt").read_text())
                if (HEADERS / header).exists()}
    listed = {header for headers in OPTIONAL.values() for header in headers if (HEADERS / header).exists()}
    if excluded != listed:
        parser.error(f"Optional headers differ from the SDK install: missing {sorted(excluded - listed)}, "
                     f"extra {sorted(listed - excluded)}")
    module_of = {header: module for module, headers in OPTIONAL.items() for header in headers}
    for header in sorted(path.name for path in HEADERS.glob("*.h")):
        module = module_of.get(header)
        allowed = {module, *DEPENDENCIES.get(module, ())}
        for name in sorted(included(header)):
            if name in module_of and module_of[name] not in allowed:
                parser.error(f"{header} ({module or 'core'}) includes {name} ({module_of[name]})")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--clang", default="clang")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    check_modules(parser)
    excluded = {filename for group in OPTIONAL.values() for filename in group}
    core = tuple(sorted(header.name for header in HEADERS.glob("*.h") if header.name not in excluded))
    generator = Generator()
    generator.add_module("argand", core, declarations(args.clang, core))
    for module, headers in OPTIONAL.items():
        # A component header lands with its library; list it ahead of time.
        headers = tuple(header for header in headers if (HEADERS / header).exists())
        generator.add_module(module, headers, declarations(args.clang, headers))
    generated = generator.output()
    for filename in OUTPUTS:
        path = ROOT / filename
        if args.check:
            if not path.exists() or path.read_text() != generated:
                parser.error(f"Regenerate {filename} with {Path(__file__).name}")
        else:
            path.write_text(generated)


if __name__ == "__main__":
    main()
