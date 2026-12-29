use std::env;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

const COMPONENTS: [(&str, &str); 5] = [
    ("CARGO_FEATURE_POSIX_HOST", "posix_host"),
    ("CARGO_FEATURE_GPU", "gpu"),
    ("CARGO_FEATURE_GRAPH", "graph"),
    ("CARGO_FEATURE_SPATIAL", "spatial"),
    ("CARGO_FEATURE_SIMULATION", "simulation"),
];

fn header_component(header: &str) -> Option<&'static str> {
    match header {
        "gpu.h" => Some("gpu"),
        "posix_host.h" => Some("posix_host"),
        "web_host.h" => Some("web_host"),
        "gtk_host.h" => Some("gtk_host"),
        "windows_host.h" => Some("windows_host"),
        "graph.h" | "scene_graph.h" => Some("graph"),
        "spatial.h"
        | "spatial_mesh.h"
        | "spatial_surface.h"
        | "model_view.h"
        | "pins.h"
        | "camera_rig.h"
        | "backdrop.h"
        | "layer_raster.h"
        | "spatial_ribbon.h"
        | "graph_spatial.h"
        | "layer_view.h"
        | "scene_spatial.h"
        | "window_background_warp.h"
        | "weather.h"
        | "sky.h"
        | "stage_background.h" => Some("spatial"),
        "simulation.h" | "simulation_view.h" | "scene_simulation.h" => Some("simulation"),
        _ => None,
    }
}

fn read_file(path: &Path) -> String {
    fs::read_to_string(path).unwrap_or_else(|err| panic!("reading {}: {err}", path.display()))
}

fn main() {
    println!("cargo:rerun-if-env-changed=ARGAND_SDK_PREFIX");
    println!("cargo:rerun-if-env-changed=CMAKE_TOOLCHAIN_FILE");
    println!("cargo:rerun-if-env-changed=LIBCLANG_PATH");
    println!("cargo:rerun-if-changed=native/CMakeLists.txt");

    let prefix = PathBuf::from(
        env::var_os("ARGAND_SDK_PREFIX")
            .expect("set ARGAND_SDK_PREFIX to an installed Argand C SDK prefix"),
    )
    .canonicalize()
    .expect("resolve ARGAND_SDK_PREFIX");
    let components: Vec<_> = COMPONENTS
        .iter()
        .filter_map(|&(feature, name)| env::var_os(feature).map(|_| name))
        .collect();
    // The app kit is a package of its own (ArgandKit), not a component of
    // the SDK's: native/CMakeLists.txt finds it in the same prefix.
    let kit = env::var_os("CARGO_FEATURE_KIT").is_some();
    let out = PathBuf::from(env::var_os("OUT_DIR").expect("Cargo OUT_DIR"));
    let source = out.join("native-config");
    fs::create_dir_all(&source).expect("create CMake discovery source directory");
    fs::write(
        source.join("CMakeLists.txt"),
        include_bytes!("native/CMakeLists.txt"),
    )
    .expect("stage CMake discovery project");
    let resolved = out.join("native-resolution");
    let mut cmake = Command::new("cmake");
    cmake
        .arg("-S")
        .arg(&source)
        .arg("-B")
        .arg(&resolved)
        .args(["-U", "Argand_DIR", "-U", "ArgandKit_DIR"])
        .arg("-DCMAKE_BUILD_TYPE=Release")
        .arg(format!("-DARGAND_SDK_PREFIX={}", prefix.display()))
        .arg(format!("-DARGAND_RUST_COMPONENTS={}", components.join(";")))
        .arg(format!(
            "-DARGAND_RUST_KIT={}",
            if kit { "ON" } else { "OFF" }
        ));
    if let Some(toolchain) = env::var_os("CMAKE_TOOLCHAIN_FILE") {
        let toolchain = PathBuf::from(toolchain);
        println!("cargo:rerun-if-changed={}", toolchain.display());
        cmake.arg(format!("-DCMAKE_TOOLCHAIN_FILE={}", toolchain.display()));
    }
    let status = cmake.status().expect("run CMake to find the installed SDK");
    assert!(status.success(), "finding the installed Argand SDK failed");

    let resolved = resolved.join("Release");
    let includes = read_file(&resolved.join("include-dirs"));
    let mut builder = bindgen::Builder::default()
        .allowlist_type("Argand.*")
        .allowlist_function("argand_.*")
        .allowlist_var("ARGAND_.*")
        .prepend_enum_name(false)
        .derive_default(true)
        .derive_partialeq(true)
        .parse_callbacks(Box::new(bindgen::CargoCallbacks::new()));
    if kit {
        builder = builder
            .allowlist_type("Ak.*")
            .allowlist_function("argand_kit_.*")
            .allowlist_var("ARGAND_KIT_.*");
    }
    let mut headers = Vec::new();
    for dir in includes.lines().filter(|line| !line.is_empty()) {
        let namespace = Path::new(dir).join("argand");
        println!("cargo:rerun-if-changed={}", namespace.display());
        builder = builder.clang_arg(format!("-I{dir}"));
        for entry in fs::read_dir(&namespace).expect("read installed Argand headers") {
            let entry = entry.expect("read SDK header directory entry");
            let name = entry
                .file_name()
                .into_string()
                .expect("UTF-8 SDK header name");
            if name.ends_with(".h")
                && header_component(&name).is_none_or(|value| components.contains(&value))
            {
                headers.push(name);
            }
        }
    }
    headers.sort_unstable();
    headers.dedup();
    // The raw coverage test reads exactly the headers this build declared.
    let mut header_paths = Vec::new();
    for dir in includes.lines().filter(|line| !line.is_empty()) {
        for name in &headers {
            let path = Path::new(dir).join("argand").join(name);
            if path.is_file() {
                header_paths.push(path.display().to_string());
            }
        }
    }
    let mut umbrella = headers
        .into_iter()
        .map(|name| format!("#include <argand/{name}>\n"))
        .collect::<String>();
    // The kit's run session and the interface a harness implements; kit_glib.h
    // is left out: it names GLib's types, and an application that owns its loop
    // needs only argand_kit_run_poll_fds, argand_kit_run_next_deadline and argand_kit_run_step.
    if kit {
        let mut found = Vec::new();
        for dir in read_file(&resolved.join("kit-include-dirs"))
            .lines()
            .filter(|line| !line.is_empty())
        {
            println!("cargo:rerun-if-changed={dir}");
            builder = builder.clang_arg(format!("-I{dir}"));
            for name in ["kit_run.h", "kit_harness.h"] {
                let path = Path::new(dir).join(name);
                if path.is_file() && !found.contains(&name) {
                    header_paths.push(path.display().to_string());
                    umbrella.push_str(&format!("#include <{name}>\n"));
                    found.push(name);
                }
            }
        }
        assert!(
            found.len() == 2,
            "the kit's headers kit_run.h and kit_harness.h are not installed beside the SDK \
             (install apps/kit into the SDK prefix: cmake -S apps/kit, then cmake --install)"
        );
        let gtk = read_file(&resolved.join("kit-gtk")).trim().to_owned();
        println!("cargo:rustc-env=ARGAND_KIT_GTK={gtk}");
        // The kit installed again, with or without its window harness, is read again.
        let config = read_file(&resolved.join("kit-config")).trim().to_owned();
        if !config.is_empty() {
            println!("cargo:rerun-if-changed={config}");
        }
    }
    println!(
        "cargo:rustc-env=ARGAND_RAW_HEADERS={}",
        header_paths.join(";")
    );
    // Clang evaluates the installed ABI macro even when bindgen does not
    // emit the UINT32_C expansion as a Rust constant.
    umbrella.push_str("enum { ARGAND_RUST_HEADER_ABI_VERSION = ARGAND_ABI_VERSION };\n");
    builder
        .header_contents("argand-installed.h", &umbrella)
        .generate()
        .expect("generate Rust bindings from installed Argand headers")
        .write_to_file(out.join("raw.rs"))
        .expect("write installed Argand bindgen output");

    for line in read_file(&resolved.join("archives")).lines() {
        let (name, path) = line
            .split_once('\t')
            .expect("malformed SDK archive manifest");
        let archive = Path::new(path);
        assert!(
            archive.is_file(),
            "missing SDK archive {}",
            archive.display()
        );
        println!("cargo:rerun-if-changed={path}");
        println!(
            "cargo:rustc-link-search=native={}",
            archive.parent().unwrap().display()
        );
        let library = if name == "argand" {
            name.to_owned()
        } else {
            format!("argand_{name}")
        };
        println!("cargo:rustc-link-lib=static={library}");
    }
    if kit {
        for library in read_file(&resolved.join("kit-libraries"))
            .lines()
            .filter(|line| !line.is_empty())
        {
            link_kit_library(library);
        }
    }
    // An instrumented SDK needs its sanitizer runtime at the final link. The
    // runtime is named after the archives: rustc passes --as-needed, and GNU ld
    // drops a shared library that no earlier object has asked for, so a runtime
    // named first loses every handler the archives then call. Every crate that
    // depends on this one needs it too, and rustc-link-arg reaches only this
    // package's own targets, so the runtime is named as a library.
    // native/CMakeLists.txt writes the package's Argand_C_COMPILER_ID into this crate's
    // own scratch directory; the install holds only the variable, not a file.
    let compiler_id = read_file(&resolved.join("compiler-id")).trim().to_owned();
    for option in read_file(&resolved.join("link-options")).lines() {
        if let Some(kinds) = option.strip_prefix("-fsanitize=") {
            let kinds: Vec<&str> = kinds.split(',').collect();
            link_sanitizer_runtime(
                &compiler_id,
                kinds.contains(&"address"),
                kinds.contains(&"undefined"),
            );
        }
    }

    if env::var("CARGO_CFG_TARGET_OS").as_deref() != Ok("windows") {
        println!("cargo:rustc-link-lib=m");
    }
    // It finds EGL while the program runs.
    if components.contains(&"gpu") && env::var("CARGO_CFG_TARGET_OS").as_deref() == Ok("linux") {
        println!("cargo:rustc-link-lib=dl");
    }
}

/// One library the kit's package names beyond the SDK's archives: a library
/// found by its full path (GTK 4 and what it needs, through pkg-config), a
/// system library by name, or a framework.
fn link_kit_library(library: &str) {
    if library == "m" {
        // Named for every target below.
        return;
    }
    let path = Path::new(library);
    if path.is_absolute() {
        let file = path
            .file_name()
            .and_then(|name| name.to_str())
            .unwrap_or_else(|| panic!("the kit names a library with no file name: {library}"));
        let (stem, kind) = if let Some(stem) = file.strip_suffix(".a") {
            (stem, "static")
        } else if let Some(stem) = file
            .strip_suffix(".dylib")
            .or_else(|| file.strip_suffix(".tbd"))
        {
            (stem, "dylib")
        } else if let Some(at) = file.find(".so") {
            (&file[..at], "dylib")
        } else {
            panic!("the kit names a library this build cannot link: {library}");
        };
        let name = stem.strip_prefix("lib").unwrap_or(stem);
        println!(
            "cargo:rustc-link-search=native={}",
            path.parent().unwrap().display()
        );
        println!("cargo:rustc-link-lib={kind}={name}");
    } else if let Some(folder) = library.strip_prefix("-L") {
        println!("cargo:rustc-link-search=native={folder}");
    } else if let Some(name) = library.strip_prefix("-framework ") {
        println!("cargo:rustc-link-lib=framework={name}");
    } else if let Some(name) = library.strip_prefix("-l") {
        println!("cargo:rustc-link-lib={name}");
    } else if !library.is_empty()
        && library
            .chars()
            .all(|c| c.is_ascii_alphanumeric() || c == '_' || c == '-' || c == '.')
    {
        println!("cargo:rustc-link-lib={library}");
    } else {
        panic!("the kit names a library this build cannot link: {library}");
    }
}

/// Whether `compiler` is a Clang (any vendor) or a GCC, by what it reports.
fn compiler_family(compiler: &std::ffi::OsStr) -> Option<&'static str> {
    let output = Command::new(compiler).arg("--version").output().ok()?;
    let text = String::from_utf8_lossy(&output.stdout).to_lowercase();
    if text.contains("clang") {
        Some("Clang")
    } else if text.contains("gcc") || text.contains("free software foundation") {
        Some("GNU")
    } else {
        None
    }
}

/// The sanitizer runtime of the compiler family that built the archives
/// (`compiler_id` is CMake's id of the C compiler, the package variable
/// `Argand_C_COMPILER_ID`; an unsanitized SDK never reaches this): Clang's
/// static runtime, which carries the undefined-behaviour handlers with the
/// address sanitizer's, or GCC's two shared ones. The compiler is one of that
/// family, found by asking: CC when it is of the family, else its usual name.
fn link_sanitizer_runtime(compiler_id: &str, address: bool, undefined: bool) {
    println!("cargo:rerun-if-env-changed=CC");
    let family = if compiler_id.contains("Clang") {
        "Clang"
    } else if compiler_id == "GNU" {
        "GNU"
    } else if compiler_id.is_empty() {
        panic!(
            "the installed SDK is built with sanitizers but its package does not set Argand_C_COMPILER_ID, \
             so the sanitizer runtime to link cannot be chosen: it was installed by an older SDK. \
             Build and install the SDK again with this version and point ARGAND_SDK_PREFIX at it"
        );
    } else {
        panic!(
            "the installed SDK is built with sanitizers by a C compiler whose Argand_C_COMPILER_ID is {compiler_id:?}, \
             and this build script knows the sanitizer runtimes of GNU and Clang only: \
             build the SDK with gcc or clang, or use an SDK built without -DARGAND_SANITIZE=ON"
        );
    };
    let arch = env::var("CARGO_CFG_TARGET_ARCH").unwrap_or_else(|_| "x86_64".to_owned());
    let mut candidates: Vec<std::ffi::OsString> = Vec::new();
    if let Some(cc) = env::var_os("CC") {
        candidates.push(cc);
    }
    candidates.push(if family == "Clang" { "clang" } else { "gcc" }.into());
    candidates.push("cc".into());
    let compiler = candidates
        .into_iter()
        .find(|candidate| compiler_family(candidate) == Some(family))
        .unwrap_or_else(|| {
            panic!("the installed SDK was built with {family} and none of CC, its usual name or cc is that compiler")
        });
    let ask = |file: &str| -> PathBuf {
        let output = Command::new(&compiler)
            .arg(format!("-print-file-name={file}"))
            .output()
            .unwrap_or_else(|err| panic!("asking {compiler:?} for {file}: {err}"));
        let path = PathBuf::from(String::from_utf8_lossy(&output.stdout).trim());
        assert!(
            path.is_absolute() && path.exists(),
            "{compiler:?} has no {file}: install its sanitizer runtime"
        );
        path
    };
    let search = |path: &Path| {
        println!(
            "cargo:rustc-link-search=native={}",
            path.parent().unwrap().display()
        );
    };
    if family == "Clang" {
        let name = if address { "asan" } else { "ubsan_standalone" };
        let path = ask(&format!("libclang_rt.{name}-{arch}.a"));
        search(&path);
        println!("cargo:rustc-link-lib=static:+whole-archive=clang_rt.{name}-{arch}");
        for system in ["pthread", "dl", "rt", "m"] {
            println!("cargo:rustc-link-lib={system}");
        }
    } else {
        for (wanted, library) in [(address, "asan"), (undefined, "ubsan")] {
            if wanted {
                search(&ask(&format!("lib{library}.so")));
                println!("cargo:rustc-link-lib=dylib={library}");
            }
        }
    }
}
