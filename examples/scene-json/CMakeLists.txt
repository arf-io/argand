cmake_minimum_required(VERSION 3.20)
project(ArgandSceneJson LANGUAGES C)

find_package(Argand 0.6 CONFIG REQUIRED COMPONENTS spatial graph)
find_package(Argand 0.6 CONFIG OPTIONAL_COMPONENTS simulation posix_host)

# One runner source. Each stream's formulas come from that stream's example
# sources; examples whose sources define the same helper names cannot link
# into one program, so each such family gets its own build of the runner,
# linked with scene_libraries (each library once, so the linker sees no
# duplicate).
set(scene_libraries Argand::spatial Argand::graph)
# What every build of the runner has apart from its streams: a document as something that can be played, what stays after a
# save, tests of screens and, where there is a terminal host, --watch. A library, because the Galleries read the runners'
# own sources to know their streams.
add_library(scene_json_parts STATIC document.c screen.c check.c carry.c)
target_link_libraries(scene_json_parts PUBLIC ${scene_libraries})
if(TARGET Argand::posix_host)
    target_sources(scene_json_parts PRIVATE watch.c)
    target_compile_definitions(scene_json_parts PUBLIC RUNNER_TERMINAL PRIVATE _XOPEN_SOURCE=700 _DARWIN_C_SOURCE _DEFAULT_SOURCE)
    target_link_libraries(scene_json_parts PUBLIC Argand::posix_host)
endif()
set_target_properties(scene_json_parts PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(scene_json_parts PRIVATE -Wall -Wextra -Wpedantic)
endif()
function(scene_runner name define)
    add_executable(${name} main.c streams/common.c ${ARGN})
    target_compile_definitions(${name} PRIVATE ${define})
    target_include_directories(${name} PRIVATE ../camera-sky ../stage-sheet)
    target_link_libraries(${name} PRIVATE ${scene_libraries})
    target_link_libraries(${name} PRIVATE scene_json_parts)
    set_target_properties(${name} PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

set(CAMERA_SKY ../camera-sky/sky.c)
scene_runner(scene_json SCENE_JSON_CORE
             streams/text.c ../text-transitions/transitions.c
             streams/prompt.c ../prompt-catalog/looks.c
             streams/graph.c ../graph-3d/graph3d_art.c
             streams/stage.c ../stage-sheet/stage_scene.c ${CAMERA_SKY})
set(WINDOW_CATALOG ../window-catalog/look_math.c ../window-catalog/palette.c
    ../window-catalog/atlas.c ../window-catalog/ui.c ../window-catalog/content.c
    ../window-catalog/panel.c ../window-catalog/atelier.c ../window-catalog/application.c)
scene_runner(scene_json_window SCENE_JSON_WINDOW streams/window.c ${WINDOW_CATALOG})
# The sky glue compiles camera-sky's sky.c itself, and its camera math joins it.
scene_runner(scene_json_sky SCENE_JSON_SKY streams/sky.c ../camera-sky/source/look_math.c)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(streams/sky.c ../camera-sky/source/look_math.c PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
endif()

# The weather glue compiles the catalogue's main.c and chrome.c itself.
set(WEATHER_CATALOG ../weather-catalog/scene.c ../weather-catalog/environment.c ../weather-catalog/electrical.c
    ../weather-catalog/atlas.c ../weather-catalog/source/look_math.c)
scene_runner(scene_json_weather SCENE_JSON_WEATHER streams/weather.c ${WEATHER_CATALOG})
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(streams/weather.c ${WEATHER_CATALOG} PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
endif()

# The float glue includes the example's chrome.c for its painters; its main.c
# joins with the entry point renamed.
if(TARGET Argand::simulation)
    set(SURFACE_FLOW_FLOAT ../surface-flow-float/main.c ../surface-flow-float/surfaces.c ../surface-flow-float/weather.c
        ../surface-flow-float/color.c)
    set(scene_libraries Argand::simulation Argand::graph)
    scene_runner(scene_json_float SCENE_JSON_FLOAT streams/float.c ${SURFACE_FLOW_FLOAT})
    set_source_files_properties(../surface-flow-float/main.c PROPERTIES COMPILE_DEFINITIONS main=surface_flow_float_main)
    if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        set_source_files_properties(streams/float.c ${SURFACE_FLOW_FLOAT} PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
    endif()
endif()
