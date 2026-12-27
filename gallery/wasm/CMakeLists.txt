cmake_minimum_required(VERSION 3.20)
project(ArgandGalleryWasm LANGUAGES C)

# The Gallery's one WASM module: the SDK (an install of a wasm32-wasi build,
# found as for any consumer), the scene layer, and every stream's named
# callbacks compiled from examples/scene-json where they are.
#
#   cmake -S gallery/wasm -B build-gallery/wasm -DCMAKE_TOOLCHAIN_FILE=tools/wasi/toolchain.cmake \
#         -DCMAKE_PREFIX_PATH=<wasi install> -DCMAKE_BUILD_TYPE=Release
#
# tools/gallery/build.mjs runs these steps. The runner's CMakeLists defines
# one build per family of example sources, because the families define the
# same helper names; it is added here only to read each family's sources and
# include directories, so the lists have one owner. Each family is compiled
# twice: once to list the external symbols it defines, then with a header
# renaming them under a family prefix, so all families link into one module.
find_package(Argand 0.5 CONFIG REQUIRED COMPONENTS spatial graph simulation)
find_program(NODE node REQUIRED)

get_filename_component(REPO "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(RUNNER_DIR "${REPO}/examples/scene-json")
add_subdirectory("${RUNNER_DIR}" scene-json EXCLUDE_FROM_ALL)

# Every runner build there is a family: its SCENE_JSON_<NAME> definition
# selects the streams main.c registers, so a new family needs no change here.
# Glue files beyond <family>.c, as catalog/CMakeLists.txt names them.
list(APPEND CATALOG_GLUE_core text.c)
list(APPEND CATALOG_GLUE_core assets.c)
list(APPEND CATALOG_GLUE_core prompt.c)
list(APPEND CATALOG_GLUE_core stage.c)
get_property(RUNNERS DIRECTORY "${RUNNER_DIR}" PROPERTY BUILDSYSTEM_TARGETS)
set(FAMILY_OBJECTS)
set(FAMILY_DEFINES)
foreach(runner IN LISTS RUNNERS)
    get_target_property(type ${runner} TYPE)
    get_target_property(defines ${runner} COMPILE_DEFINITIONS)
    list(FILTER defines INCLUDE REGEX "^SCENE_JSON_[A-Z0-9_]+$")
    if(NOT type STREQUAL "EXECUTABLE" OR NOT defines)
        continue()
    endif()
    list(GET defines 0 define)
    string(REGEX REPLACE "^SCENE_JSON_" "" family "${define}")
    string(TOLOWER "${family}" family)
    get_target_property(sources ${runner} SOURCES)
    get_target_property(includes ${runner} INCLUDE_DIRECTORIES)
    set(family_sources)
    foreach(source IN LISTS sources)
        get_filename_component(path "${source}" ABSOLUTE BASE_DIR "${RUNNER_DIR}")
        if(NOT path STREQUAL "${RUNNER_DIR}/main.c" AND NOT path STREQUAL "${RUNNER_DIR}/streams/common.c")
            list(APPEND family_sources "${path}")
        endif()
    endforeach()
    # The catalog command vocabulary's glue for this family (catalog/README.md).
    if(EXISTS "${REPO}/catalog/vocabulary/glue/${family}.c")
        list(APPEND family_sources "${REPO}/catalog/vocabulary/glue/${family}.c")
    endif()
    foreach(extra IN LISTS CATALOG_GLUE_${family})
        list(APPEND family_sources "${REPO}/catalog/vocabulary/glue/${extra}")
    endforeach()
    foreach(stage probe family)
        add_library(${stage}_${family} OBJECT ${family_sources})
        target_include_directories(${stage}_${family} PRIVATE ${includes} "${REPO}/catalog/vocabulary" "${RUNNER_DIR}/streams")
        target_link_libraries(${stage}_${family} PRIVATE Argand::argand Argand::spatial Argand::graph Argand::simulation)
        target_compile_definitions(${stage}_${family} PRIVATE ${define})
        set_target_properties(${stage}_${family} PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
        target_compile_options(${stage}_${family} PRIVATE -ffp-contract=off -fno-fast-math -Wno-unused-function)
    endforeach()
    set(header "${CMAKE_CURRENT_BINARY_DIR}/prefix_${family}.h")
    add_custom_command(OUTPUT "${header}"
        COMMAND "${NODE}" "${REPO}/tools/gallery/wasm-symbols.mjs" --prefix "gw_${family}_" --out "${header}"
                --keep "^(register_[a-z0-9_]+_stream|catalog_register_[a-z0-9_]+)$" $<TARGET_OBJECTS:probe_${family}>
        DEPENDS probe_${family} $<TARGET_OBJECTS:probe_${family}> "${REPO}/tools/gallery/wasm-symbols.mjs"
        COMMAND_EXPAND_LISTS VERBATIM)
    add_custom_target(prefix_${family} DEPENDS "${header}")
    add_dependencies(family_${family} prefix_${family})
    target_compile_options(family_${family} PRIVATE "SHELL:-include \"${header}\"")
    list(APPEND FAMILY_OBJECTS $<TARGET_OBJECTS:family_${family}>)
    list(APPEND FAMILY_DEFINES ${define})
    message(STATUS "Gallery module family ${family}: ${runner}")
endforeach()
if(NOT FAMILY_DEFINES)
    message(FATAL_ERROR "examples/scene-json defines no runner builds")
endif()

file(GLOB CATALOG_SOURCES CONFIGURE_DEPENDS "${REPO}/catalog/vocabulary/*.c")
add_executable(argand_gallery gallery.c "${RUNNER_DIR}/screen.c" "${RUNNER_DIR}/streams/common.c" ${CATALOG_SOURCES} ${FAMILY_OBJECTS})
target_include_directories(argand_gallery PRIVATE "${REPO}/catalog/vocabulary" "${RUNNER_DIR}" "${RUNNER_DIR}/streams")
set_target_properties(argand_gallery PROPERTIES OUTPUT_NAME argand SUFFIX .wasm
                      C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_compile_definitions(argand_gallery PRIVATE ${FAMILY_DEFINES})
target_compile_options(argand_gallery PRIVATE -ffp-contract=off -fno-fast-math -Wall -Wextra -Wpedantic)
target_link_libraries(argand_gallery PRIVATE Argand::argand Argand::spatial Argand::graph Argand::simulation)
target_link_options(argand_gallery PRIVATE -mexec-model=reactor -Wl,--export=malloc -Wl,--export=free
                    -Wl,-z,stack-size=1048576 -Wl,--initial-memory=33554432 -Wl,--strip-debug)
