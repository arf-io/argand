cmake_minimum_required(VERSION 3.20)
project(Argand VERSION 0.6.0 LANGUAGES C)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CTest)
option(ARGAND_BUILD_EXAMPLES "Build the SDK consumer example" ON)
option(ARGAND_BUILD_GRAPH "Build the graph layout and view extension" ON)
option(ARGAND_BUILD_SPATIAL "Build the spatial geometry extension" ON)
include(CMakeDependentOption)
cmake_dependent_option(ARGAND_BUILD_SIMULATION "Build the surface simulation extension"
                       ON "ARGAND_BUILD_SPATIAL" OFF)
option(ARGAND_SANITIZE "Enable address and undefined behavior sanitizers" OFF)
set(ARGAND_POSIX_AVAILABLE OFF)
if(UNIX AND NOT CMAKE_SYSTEM_NAME MATCHES "^(Emscripten|WASI)$")
    set(ARGAND_POSIX_AVAILABLE ON)
endif()
# It finds OpenGL while a program runs (ES through EGL, or that of macOS), so building it needs none; where the platform has none it opens none.
option(ARGAND_BUILD_GPU "Build the painter that draws shaders on the graphics processor" ON)
option(ARGAND_BUILD_POSIX_HOST "Build the POSIX terminal adapter" ${ARGAND_POSIX_AVAILABLE})
option(ARGAND_BUILD_WINDOWS_HOST "Build the Windows console adapter" ${WIN32})
# The web host's page is generated at build time by a Python script.
find_package(Python3 QUIET COMPONENTS Interpreter)
set(ARGAND_WEB_HOST_DEFAULT OFF)
if(ARGAND_POSIX_AVAILABLE AND Python3_Interpreter_FOUND)
    set(ARGAND_WEB_HOST_DEFAULT ON)
endif()
option(ARGAND_BUILD_WEB_HOST "Build the loopback browser host" ${ARGAND_WEB_HOST_DEFAULT})
# The GTK 4 window host: on by default when GTK 4 is found, an error when
# asked for and not found. Only this component links GTK.
find_package(PkgConfig QUIET)
set(ARGAND_GTK_HOST_DEFAULT OFF)
if(ARGAND_POSIX_AVAILABLE AND PKG_CONFIG_FOUND)
    pkg_check_modules(ArgandGtk4 QUIET IMPORTED_TARGET GLOBAL gtk4)
    if(ArgandGtk4_FOUND)
        set(ARGAND_GTK_HOST_DEFAULT ON)
    endif()
endif()
option(ARGAND_BUILD_GTK_HOST "Build the GTK 4 window host" ${ARGAND_GTK_HOST_DEFAULT})

add_library(argand STATIC
    src/abi.c
    src/animation.c
    src/spring.c
    src/spring_range.c
    src/track.c
    src/timeline.c
    src/motion.c
    src/utf8.c
    src/grapheme.c
    src/text.c
    src/glyph_width.c
    src/linebreak.c
    src/bidi.c
    src/script_runs.c
    src/text_layout.c
    src/editor.c
    src/editor_input.c
    src/frame.c
    src/color.c
    src/color_apart.c
    src/color_effect.c
    src/color_map.c
    src/color_text.c
    src/color_picker.c
    src/color_picker_model.c
    src/color_picker_paint.c
    src/color_picker_view.c
    src/tree_view.c
    src/twinkle.c
    src/paint_sample.c
    src/panel_transform.c
    src/panel_mesh.c
    src/shade.c
    src/shader.c
    src/cell_fit.c
    src/cell_shape.c
    src/cell_shapes.c
    src/cell_glow.c
    src/surface.c
    src/blend.c
    src/mix.c
    src/sampling.c
    src/canvas.c
    src/content.c
    src/picture.c
    src/picture_cells.c
    src/picture_draw.c
    src/picture_gif.c
    src/picture_inflate.c
    src/picture_jpeg.c
    src/picture_png.c
    src/picture_view.c
    src/frame_pictures.c
    src/picture_write.c
    src/present_direct.c
    src/sixel.c
    src/present_pictures.c
    src/color_ask.c
    src/picture_ask.c
    src/text_paint.c
    src/text_effect.c
    src/text_path.c
    src/text_transition.c src/text_transition_path.c
    src/window_transition.c src/part_move.c
    src/window_background.c
    src/present.c
    src/present_diff.c
    src/component.c
    src/property.c
    src/schedule.c
    src/state.c
    src/plot_geometry.c
    src/plot.c
    src/digits.c
    src/binding.c
    src/style.c
    src/component_layout.c
    src/render_cpu.c
    src/component_input.c
    src/component_focus.c
    src/key_hints.c
    src/reading.c
    src/fingers.c
    src/finger_wheel.c
    src/key_hold.c
    src/key_place.c
    src/component_intent.c
    src/clipboard.c
    src/links.c
    src/event.c
    src/event_rules.c
    src/input.c
    src/input_sequences.c
    src/box_layout.c
    src/viewport.c
    src/window.c
    src/modal.c
    src/menu.c
    src/tabs.c
    src/slider.c
    src/split.c
    src/tooltip.c
    src/accordion.c
    src/flow.c
    src/code.c
    src/code_language.c
    src/markdown.c
    src/markdown_blocks.c
    src/markdown_inline.c
    src/breadcrumb.c
    src/pages.c
    src/toasts.c
    src/palette_command.c
    src/form.c
    src/cell_blend.c
    src/gradient_fill.c
    src/gradient_view.c
    src/glass.c
    src/placement.c
    src/window_chrome.c
    src/notification.c
    src/panel_content.c
    src/particle.c
    src/deposit.c
    src/particle_effect.c
    src/particle_view.c
    src/particle_layer.c
    src/particle_step.c
    src/cell_layer.c
    src/numeric.c
    src/visual_branch.c
    src/field.c
    src/widgets.c
    src/skin.c
    src/controls.c
    src/choices.c
    src/row_rank.c
    src/row_sorter.c
    src/rows.c
    src/diff.c
    src/diff_view.c
    src/lanes.c
    src/terminal.c
    src/terminal_keys.c
    src/terminal_read.c
    src/terminal_view.c
    src/table.c
    src/table_cells.c
    src/indicators.c
    src/editor_view.c
    src/paint_mix.c
    src/prompt.c
    src/prompt_material.c
    src/prompt_surface.c
    src/pattern_material.c
    src/color_reduction.c
    src/stage_look.c
    src/widget_look.c
    src/status_area.c
    src/modal_edit.c
    src/json.c
    src/json_number.c
    src/expression.c
    src/scene.c
    src/scene_gradient.c
    src/scene_help_text.c
    src/scene_pack.c
    src/scene_import.c
    src/scene_picture.c
    src/scene_blank.c
    src/scene_feed.c
    src/scene_formulas.c
    src/scene_rows.c
    src/scene_terminal.c
    src/scene_values.c src/scene_events.c src/scene_shown.c src/scene_drive.c src/scene_words.c
    src/scene_project.c src/scene_project_read.c src/scene_project_data.c src/scene_project_source.c src/scene_project_mock.c src/scene_project_script.c
    src/scene_stock.c
    src/scene_views.c src/scene_shader.c src/scene_text_path.c src/scene_picker.c
    src/scene_assets.c
    src/paint_view.c)
add_library(Argand::argand ALIAS argand)
target_compile_features(argand PUBLIC c_std_99)
set_target_properties(argand PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF
                      POSITION_INDEPENDENT_CODE ON)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    # Deterministic numerics and the weather painters: no fused multiply-add.
    set_property(SOURCE src/numeric.c src/cell_layer.c src/particle_layer.c src/particle_step.c src/deposit.c
                 APPEND PROPERTY COMPILE_OPTIONS -ffp-contract=off)
endif()
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
    set_property(SOURCE src/field.c src/panel_transform.c src/numeric.c src/cell_layer.c src/particle_layer.c src/particle_step.c src/panel_mesh.c src/window_transition.c src/window_background.c src/particle.c src/particle_effect.c src/particle_view.c src/plot_geometry.c src/spring.c src/spring_range.c src/surface.c
                 APPEND PROPERTY COMPILE_OPTIONS -frounding-math)
endif()
target_include_directories(argand PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
if(NOT WIN32)
    target_link_libraries(argand PUBLIC m)
endif()
if(NOT MSVC)
    target_compile_options(argand PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
if(ARGAND_SANITIZE AND CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(argand PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(argand PUBLIC -fsanitize=address,undefined)
endif()

if(ARGAND_BUILD_GPU)
    add_library(argand_gpu STATIC src/gpu_gl.c)
    add_library(Argand::gpu ALIAS argand_gpu)
    target_link_libraries(argand_gpu PUBLIC Argand::argand PRIVATE ${CMAKE_DL_LIBS})
    target_include_directories(argand_gpu PRIVATE src)
    if(NOT MSVC)
        target_compile_options(argand_gpu PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    set_target_properties(argand_gpu PROPERTIES EXPORT_NAME gpu
                          C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF
                          POSITION_INDEPENDENT_CODE ON)
    install(TARGETS argand_gpu EXPORT ArgandTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(FILES include/argand/gpu.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/argand)
endif()

if(ARGAND_BUILD_POSIX_HOST)
    if(NOT ARGAND_POSIX_AVAILABLE)
        message(FATAL_ERROR "ARGAND_BUILD_POSIX_HOST requires a POSIX terminal platform")
    endif()
    add_library(argand_posix_host STATIC src/posix_host.c)
    add_library(Argand::posix_host ALIAS argand_posix_host)
    target_link_libraries(argand_posix_host PUBLIC Argand::argand)
    target_compile_options(argand_posix_host PRIVATE -Wall -Wextra -Wpedantic -Werror)
    set_target_properties(argand_posix_host PROPERTIES EXPORT_NAME posix_host
                          C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF
                          POSITION_INDEPENDENT_CODE ON)
    install(TARGETS argand_posix_host EXPORT ArgandTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(FILES include/argand/posix_host.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/argand)

    # What ./build-argand-now shows the build with (tools/build-argand-now).
    add_executable(build-argand-now tools/build-argand-now/main.c tools/build-argand-now/run.c tools/build-argand-now/lines.c
                   tools/build-argand-now/screen.c tools/build-argand-now/word.c
                   tools/build-argand-now/source.c tools/build-argand-now/diff.c tools/build-argand-now/review.c)
    target_link_libraries(build-argand-now PRIVATE Argand::posix_host)
    target_compile_definitions(build-argand-now PRIVATE _XOPEN_SOURCE=700 _DARWIN_C_SOURCE)
    target_compile_options(build-argand-now PRIVATE -Wall -Wextra -Wpedantic -Werror)
    set_target_properties(build-argand-now PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    if(BUILD_TESTING)
        find_package(Python3 QUIET COMPONENTS Interpreter)
        if(Python3_Interpreter_FOUND)
            add_test(NAME build_argand_now COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/tools/build-argand-now/test_build.py"
                     $<TARGET_FILE:build-argand-now> "${CMAKE_CURRENT_SOURCE_DIR}")
            set_tests_properties(build_argand_now PROPERTIES TIMEOUT 600)
        endif()
        add_executable(argand_build_stop tools/build-argand-now/test_stop.c tools/build-argand-now/run.c tools/build-argand-now/lines.c)
        target_compile_definitions(argand_build_stop PRIVATE _XOPEN_SOURCE=700 _DARWIN_C_SOURCE)
        target_link_libraries(argand_build_stop PRIVATE Argand::posix_host)
        set_target_properties(argand_build_stop PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
        add_test(NAME build_stop COMMAND argand_build_stop)
    endif()
endif()

if(ARGAND_BUILD_WEB_HOST)
    if(NOT ARGAND_POSIX_AVAILABLE)
        message(FATAL_ERROR "ARGAND_BUILD_WEB_HOST requires a POSIX platform")
    endif()
    if(NOT Python3_Interpreter_FOUND)
        message(FATAL_ERROR "ARGAND_BUILD_WEB_HOST needs Python 3 to generate its page; "
                            "install it or configure with -DARGAND_BUILD_WEB_HOST=OFF")
    endif()
    set(argand_web_host_page "${CMAKE_CURRENT_BINARY_DIR}/web_host_page.c")
    add_custom_command(OUTPUT "${argand_web_host_page}"
        COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/tools/web_host_page.py"
                --c "${argand_web_host_page}"
        DEPENDS tools/web_host_page.py src/web_host_page.in.html gallery/web/glyph-geometry.mjs gallery/web/glyphs.mjs gallery/web/canvas.mjs gallery/web/clipboard.mjs gallery/web/keys.mjs gallery/web/links.mjs gallery/web/pointers.mjs
        COMMENT "Generating the web host page" VERBATIM)
    include(CheckSymbolExists)
    # glibc and macOS declare getentropy in sys/random.h, musl in unistd.h.
    check_symbol_exists(getentropy "sys/types.h;sys/random.h" ARGAND_HAVE_GETENTROPY)
    if(NOT ARGAND_HAVE_GETENTROPY)
        check_symbol_exists(getentropy "unistd.h" ARGAND_HAVE_GETENTROPY_UNISTD)
        set(ARGAND_HAVE_GETENTROPY ${ARGAND_HAVE_GETENTROPY_UNISTD})
    endif()
    # The installed library, and a test build of the same sources with
    # hooks for entropy failure, small queue limits and counters.
    foreach(argand_web_target IN ITEMS argand_web_host argand_web_host_test)
        # web_host.c includes web_host_crypto.c, so its helpers stay private.
        add_library(${argand_web_target} STATIC src/web_host.c src/web_host_platform.c "${argand_web_host_page}")
        target_link_libraries(${argand_web_target} PUBLIC Argand::argand)
        target_include_directories(${argand_web_target} PRIVATE src)
        target_compile_options(${argand_web_target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
        if(ARGAND_HAVE_GETENTROPY)
            target_compile_definitions(${argand_web_target} PRIVATE ARGAND_WEB_HAVE_GETENTROPY)
        endif()
        set_target_properties(${argand_web_target} PROPERTIES
                              C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF
                              POSITION_INDEPENDENT_CODE ON)
    endforeach()
    target_compile_definitions(argand_web_host_test PUBLIC ARGAND_WEB_HOST_TESTING)
    set_target_properties(argand_web_host_test PROPERTIES EXCLUDE_FROM_ALL ON)
    add_library(Argand::web_host ALIAS argand_web_host)
    set_target_properties(argand_web_host PROPERTIES EXPORT_NAME web_host)
    install(TARGETS argand_web_host EXPORT ArgandTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(FILES include/argand/web_host.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/argand)
endif()

if(ARGAND_BUILD_GTK_HOST)
    if(NOT ARGAND_POSIX_AVAILABLE)
        message(FATAL_ERROR "ARGAND_BUILD_GTK_HOST requires a POSIX platform")
    endif()
    if(NOT PKG_CONFIG_FOUND)
        message(FATAL_ERROR "ARGAND_BUILD_GTK_HOST needs pkg-config to find GTK 4; "
                            "install it or configure with -DARGAND_BUILD_GTK_HOST=OFF")
    endif()
    if(NOT ArgandGtk4_FOUND)
        pkg_check_modules(ArgandGtk4 REQUIRED IMPORTED_TARGET GLOBAL gtk4)
    endif()
    add_library(argand_gtk_host STATIC src/gtk_host.c src/gtk_host_paint.c)
    add_library(Argand::gtk_host ALIAS argand_gtk_host)
    target_link_libraries(argand_gtk_host PUBLIC Argand::argand PkgConfig::ArgandGtk4)
    target_include_directories(argand_gtk_host PRIVATE src)
    target_compile_options(argand_gtk_host PRIVATE -Wall -Wextra -Wpedantic -Werror)
    # GLib macros used by the GTK host can expand to C11 static assertions.
    set_target_properties(argand_gtk_host PROPERTIES EXPORT_NAME gtk_host
                          C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF
                          POSITION_INDEPENDENT_CODE ON)
    install(TARGETS argand_gtk_host EXPORT ArgandTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(FILES include/argand/gtk_host.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/argand)
endif()

if(ARGAND_BUILD_WINDOWS_HOST)
    if(NOT WIN32)
        message(FATAL_ERROR "ARGAND_BUILD_WINDOWS_HOST requires Windows")
    endif()
    add_library(argand_windows_host STATIC src/windows_host.c)
    add_library(Argand::windows_host ALIAS argand_windows_host)
    target_link_libraries(argand_windows_host PUBLIC Argand::argand)
    if(NOT MSVC)
        target_compile_options(argand_windows_host PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    set_target_properties(argand_windows_host PROPERTIES EXPORT_NAME windows_host
                          C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    install(TARGETS argand_windows_host EXPORT ArgandTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(FILES include/argand/windows_host.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/argand)
endif()

if(ARGAND_BUILD_GRAPH)
    add_library(argand_graph STATIC src/graph_layout.c src/graph_view.c src/scene_graph.c)
    add_library(Argand::graph ALIAS argand_graph)
    target_link_libraries(argand_graph PUBLIC Argand::argand)
    set_target_properties(argand_graph PROPERTIES EXPORT_NAME graph
                          C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF
                          POSITION_INDEPENDENT_CODE ON)
    if(NOT MSVC)
        target_compile_options(argand_graph PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    install(TARGETS argand_graph EXPORT ArgandTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(FILES include/argand/graph.h include/argand/scene_graph.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/argand)
endif()

if(ARGAND_BUILD_SPATIAL)
    add_library(argand_spatial STATIC src/spatial.c src/spatial_path.c src/spatial_exact.c
                src/spatial_projection.c src/spatial_clip.c src/spatial_pick.c
                src/spatial_mesh.c src/spatial_obj.c src/spatial_polygon.c src/spatial_raster.c src/model_view.c src/model_shapes.c src/model_painter.c src/model_mirror.c
                src/spatial_surface_pose.c src/spatial_contact.c
                src/camera_rig.c src/camera_flight.c src/backdrop.c src/backdrop_view.c src/layer_raster.c src/spatial_ribbon.c
                src/window_background_warp.c src/weather.c src/weather_kinetic.c src/weather_atelier.c
                src/weather_observatory.c src/weather_studio.c src/weather_world.c src/weather_thermal.c
                src/weather_volume.c src/weather_field.c src/weather_arc.c src/sky.c src/stage_background.c
                src/graph_spatial_layout.c src/graph_spatial_view.c src/pins.c src/layer_view.c src/scene_spatial.c)
    add_library(Argand::spatial ALIAS argand_spatial)
    target_link_libraries(argand_spatial PUBLIC Argand::argand)
    set_target_properties(argand_spatial PROPERTIES EXPORT_NAME spatial
                          C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF
                          POSITION_INDEPENDENT_CODE ON)
    if(NOT MSVC)
        target_compile_options(argand_spatial PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        target_compile_options(argand_spatial PRIVATE -frounding-math)
    endif()
    if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        # Camera poses, backdrop cells, mirrors and weather must not depend on FMA contraction.
        set_property(SOURCE src/camera_rig.c src/camera_flight.c src/backdrop.c src/window_background_warp.c
                     src/weather.c src/weather_kinetic.c src/weather_atelier.c src/weather_observatory.c
                     src/weather_studio.c src/weather_world.c src/weather_thermal.c src/weather_volume.c
                     src/weather_field.c src/weather_arc.c src/sky.c src/stage_background.c src/model_mirror.c
                     APPEND PROPERTY COMPILE_OPTIONS -ffp-contract=off)
    endif()
    install(TARGETS argand_spatial EXPORT ArgandTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(FILES include/argand/spatial.h include/argand/spatial_mesh.h include/argand/spatial_surface.h
            include/argand/model_view.h include/argand/pins.h include/argand/camera_rig.h include/argand/backdrop.h
            include/argand/layer_raster.h include/argand/spatial_ribbon.h include/argand/graph_spatial.h
            include/argand/layer_view.h include/argand/scene_spatial.h include/argand/window_background_warp.h
            include/argand/weather.h include/argand/sky.h include/argand/stage_background.h
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/argand)
endif()

if(ARGAND_BUILD_SIMULATION)
    add_library(argand_simulation STATIC src/simulation_wave.c src/simulation_flow.c src/simulation_contact.c src/simulation_spray.c
                src/simulation_transport.c src/simulation_hull.c src/simulation_immersion.c
                src/simulation_hull_measure.c src/simulation_response.c src/simulation_coupling.c
                src/simulation_body.c src/simulation_wide.c src/simulation_surface.c
                src/simulation_view.c src/simulation_view_draw.c src/simulation_view_capture.c src/scene_simulation.c)
    add_library(Argand::simulation ALIAS argand_simulation)
    target_link_libraries(argand_simulation PUBLIC Argand::spatial)
    set_target_properties(argand_simulation PROPERTIES EXPORT_NAME simulation
                          C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF
                          POSITION_INDEPENDENT_CODE ON)
    if(NOT MSVC)
        target_compile_options(argand_simulation PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        target_compile_options(argand_simulation PRIVATE -frounding-math)
    endif()
    install(TARGETS argand_simulation EXPORT ArgandTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(FILES include/argand/simulation.h include/argand/simulation_view.h include/argand/scene_simulation.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/argand)
endif()

# Assets, materials and deterministic math. The bundled fdlibm makes the
# transcendental functions identical on every platform; contraction off
# and no fast-math keep every other expression rounding the same way.
set(ARGAND_FDLIBM_SOURCES
    src/fdlibm/k_sin.c src/fdlibm/k_cos.c src/fdlibm/k_tan.c src/fdlibm/e_rem_pio2.c
    src/fdlibm/k_rem_pio2.c src/fdlibm/s_sin.c src/fdlibm/s_cos.c src/fdlibm/s_tan.c
    src/fdlibm/s_atan.c src/fdlibm/e_atan2.c src/fdlibm/e_exp.c src/fdlibm/s_expm1.c
    src/fdlibm/e_log.c src/fdlibm/s_log1p.c src/fdlibm/e_pow.c src/fdlibm/e_hypot.c
    src/fdlibm/s_cbrt.c)
target_sources(argand PRIVATE ${ARGAND_FDLIBM_SOURCES} src/cell_art.c src/cell_art_ansi.c
               src/paint_material.c src/palette.c src/shipped_palettes.c src/page_palette.c src/tdf.c src/outline_font.c src/outline_cff.c)
if(NOT MSVC)
    set_property(SOURCE ${ARGAND_FDLIBM_SOURCES} APPEND PROPERTY COMPILE_OPTIONS
                 -Wno-parentheses -Wno-sign-compare -Wno-unused-variable -Wno-unused-but-set-variable)
endif()
foreach(argand_library IN ITEMS argand argand_graph argand_spatial argand_simulation)
    if(TARGET ${argand_library})
        if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
            target_compile_options(${argand_library} PRIVATE -ffp-contract=off -fno-fast-math)
        elseif(MSVC)
            target_compile_options(${argand_library} PRIVATE /fp:precise)
        endif()
    endif()
endforeach()
install(FILES src/fdlibm/NOTICE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/argand RENAME fdlibm-NOTICE.txt)
if(BUILD_TESTING)
    add_executable(argand_numeric tests/consumer/numeric.c)
    target_link_libraries(argand_numeric PRIVATE Argand::argand)
    add_test(NAME numeric COMMAND argand_numeric)
    add_executable(argand_cell_art tests/consumer/cell_art.c)
    target_link_libraries(argand_cell_art PRIVATE Argand::argand)
    add_test(NAME cell_art COMMAND argand_cell_art)
    add_executable(argand_material tests/consumer/material.c)
    target_link_libraries(argand_material PRIVATE Argand::argand)
    add_test(NAME material COMMAND argand_material)
    add_executable(argand_component_color tests/consumer/component_color.c)
    target_link_libraries(argand_component_color PRIVATE Argand::argand)
    add_test(NAME component_color COMMAND argand_component_color)
    add_executable(argand_reading tests/consumer/reading.c)
    target_link_libraries(argand_reading PRIVATE Argand::argand)
    add_test(NAME reading COMMAND argand_reading)
    add_executable(argand_color_apart tests/consumer/color_apart.c)
    target_link_libraries(argand_color_apart PRIVATE Argand::argand)
    add_test(NAME color_apart COMMAND argand_color_apart)
    add_executable(argand_prompt_material tests/consumer/prompt_material.c)
    target_link_libraries(argand_prompt_material PRIVATE Argand::argand)
    add_test(NAME prompt_material COMMAND argand_prompt_material)
    add_executable(argand_pattern_material tests/consumer/pattern_material.c)
    target_link_libraries(argand_pattern_material PRIVATE Argand::argand)
    add_test(NAME pattern_material COMMAND argand_pattern_material)
    add_executable(argand_color_reduction tests/consumer/color_reduction.c)
    target_link_libraries(argand_color_reduction PRIVATE Argand::argand)
    add_test(NAME color_reduction COMMAND argand_color_reduction)
    add_executable(argand_stage_look tests/consumer/stage_look.c)
    target_link_libraries(argand_stage_look PRIVATE Argand::argand)
    add_test(NAME stage_look COMMAND argand_stage_look)
    add_executable(argand_widget_look tests/consumer/widget_look.c)
    target_link_libraries(argand_widget_look PRIVATE Argand::argand)
    add_test(NAME widget_look COMMAND argand_widget_look)
    add_executable(argand_clipboard tests/consumer/clipboard.c)
    target_link_libraries(argand_clipboard PRIVATE Argand::argand)
    add_test(NAME clipboard COMMAND argand_clipboard)
    add_executable(argand_focus_stops tests/consumer/focus_stops.c)
    target_link_libraries(argand_focus_stops PRIVATE Argand::argand)
    add_test(NAME focus_stops COMMAND argand_focus_stops)
    add_executable(argand_key_hints_test tests/consumer/key_hints.c)
    target_link_libraries(argand_key_hints_test PRIVATE Argand::argand)
    add_test(NAME key_hints COMMAND argand_key_hints_test)
    add_executable(argand_key_stops tests/consumer/key_stops.c)
    target_link_libraries(argand_key_stops PRIVATE Argand::argand)
    add_test(NAME key_stops COMMAND argand_key_stops)
    add_executable(argand_links tests/consumer/links.c)
    target_link_libraries(argand_links PRIVATE Argand::argand)
    add_test(NAME links COMMAND argand_links)
    add_executable(argand_letters tests/consumer/letters.c)
    target_link_libraries(argand_letters PRIVATE Argand::argand)
    add_test(NAME letters COMMAND argand_letters)
    add_executable(argand_prompt_pointer tests/consumer/prompt_pointer.c)
    target_link_libraries(argand_prompt_pointer PRIVATE Argand::argand)
    add_test(NAME prompt_pointer COMMAND argand_prompt_pointer)
    add_executable(argand_prompt_words tests/consumer/prompt_words.c)
    target_link_libraries(argand_prompt_words PRIVATE Argand::argand)
    add_test(NAME prompt_words COMMAND argand_prompt_words)
    add_executable(argand_scene_input tests/consumer/scene_input.c)
    target_link_libraries(argand_scene_input PRIVATE Argand::argand)
    add_test(NAME scene_input COMMAND argand_scene_input)
    add_executable(argand_scene_color_picker tests/consumer/scene_color_picker.c)
    target_link_libraries(argand_scene_color_picker PRIVATE Argand::argand)
    add_test(NAME scene_color_picker COMMAND argand_scene_color_picker)
    add_executable(argand_scene_menu tests/consumer/scene_menu.c)
    target_link_libraries(argand_scene_menu PRIVATE Argand::argand)
    add_test(NAME scene_menu COMMAND argand_scene_menu)
    add_executable(argand_scene_tabs tests/consumer/scene_tabs.c)
    target_link_libraries(argand_scene_tabs PRIVATE Argand::argand)
    add_test(NAME scene_tabs COMMAND argand_scene_tabs)
    add_executable(argand_scene_slider tests/consumer/scene_slider.c)
    target_link_libraries(argand_scene_slider PRIVATE Argand::argand)
    add_test(NAME scene_slider COMMAND argand_scene_slider)
    add_executable(argand_scene_split tests/consumer/scene_split.c)
    target_link_libraries(argand_scene_split PRIVATE Argand::argand)
    add_test(NAME scene_split COMMAND argand_scene_split)
    add_executable(argand_scene_tooltip tests/consumer/scene_tooltip.c)
    target_link_libraries(argand_scene_tooltip PRIVATE Argand::argand)
    add_test(NAME scene_tooltip COMMAND argand_scene_tooltip)
    add_executable(argand_scene_blank tests/consumer/scene_blank.c)
    target_link_libraries(argand_scene_blank PRIVATE Argand::argand)
    add_test(NAME scene_blank COMMAND argand_scene_blank)
    add_executable(argand_scene_ink tests/consumer/scene_ink.c)
    target_link_libraries(argand_scene_ink PRIVATE Argand::argand)
    add_test(NAME scene_ink COMMAND argand_scene_ink)
    add_executable(argand_scene_plot_places tests/consumer/scene_plot_places.c)
    target_link_libraries(argand_scene_plot_places PRIVATE Argand::argand)
    add_test(NAME scene_plot_places COMMAND argand_scene_plot_places)
    add_executable(argand_scene_popover tests/consumer/scene_popover.c)
    target_link_libraries(argand_scene_popover PRIVATE Argand::argand)
    add_test(NAME scene_popover COMMAND argand_scene_popover)
    add_executable(argand_scene_accordion tests/consumer/scene_accordion.c)
    target_link_libraries(argand_scene_accordion PRIVATE Argand::argand)
    add_test(NAME scene_accordion COMMAND argand_scene_accordion)
    add_executable(argand_scene_markdown tests/consumer/scene_markdown.c)
    target_link_libraries(argand_scene_markdown PRIVATE Argand::argand)
    add_test(NAME scene_markdown COMMAND argand_scene_markdown)
    add_executable(argand_scene_many tests/consumer/scene_many.c)
    target_link_libraries(argand_scene_many PRIVATE Argand::argand)
    add_test(NAME scene_many COMMAND argand_scene_many)
    add_executable(argand_scene_breadcrumb tests/consumer/scene_breadcrumb.c)
    target_link_libraries(argand_scene_breadcrumb PRIVATE Argand::argand)
    add_test(NAME scene_breadcrumb COMMAND argand_scene_breadcrumb)
    add_executable(argand_scene_page_numbers tests/consumer/scene_page_numbers.c)
    target_link_libraries(argand_scene_page_numbers PRIVATE Argand::argand)
    add_test(NAME scene_page_numbers COMMAND argand_scene_page_numbers)
    add_executable(argand_scene_toasts tests/consumer/scene_toasts.c)
    target_link_libraries(argand_scene_toasts PRIVATE Argand::argand)
    add_test(NAME scene_toasts COMMAND argand_scene_toasts)
    add_executable(argand_scene_palette_command tests/consumer/scene_palette_command.c)
    target_link_libraries(argand_scene_palette_command PRIVATE Argand::argand)
    add_test(NAME scene_palette_command COMMAND argand_scene_palette_command)
    add_executable(argand_scene_rows tests/consumer/scene_rows.c)
    target_link_libraries(argand_scene_rows PRIVATE Argand::argand)
    add_test(NAME scene_rows COMMAND argand_scene_rows)
    add_executable(argand_scene_diff tests/consumer/scene_diff.c)
    target_link_libraries(argand_scene_diff PRIVATE Argand::argand)
    add_test(NAME scene_diff COMMAND argand_scene_diff)
    add_executable(argand_scene_lanes tests/consumer/scene_lanes.c)
    target_link_libraries(argand_scene_lanes PRIVATE Argand::argand)
    add_test(NAME scene_lanes COMMAND argand_scene_lanes)
    add_executable(argand_scene_collect tests/consumer/scene_collect.c)
    target_link_libraries(argand_scene_collect PRIVATE Argand::argand)
    add_test(NAME scene_collect COMMAND argand_scene_collect)
    add_executable(argand_scene_terminal tests/consumer/scene_terminal.c)
    target_link_libraries(argand_scene_terminal PRIVATE Argand::argand)
    add_test(NAME scene_terminal COMMAND argand_scene_terminal)
    add_executable(argand_scene_form tests/consumer/scene_form.c)
    target_link_libraries(argand_scene_form PRIVATE Argand::argand)
    add_test(NAME scene_form COMMAND argand_scene_form)
    add_executable(argand_scene_gradients tests/consumer/scene_gradients.c)
    target_link_libraries(argand_scene_gradients PRIVATE Argand::argand)
    add_test(NAME scene_gradients COMMAND argand_scene_gradients)
    add_test(NAME gradients_pack COMMAND argand_scene_gradients "${CMAKE_CURRENT_SOURCE_DIR}/packs/gradients.json")
    add_executable(argand_scene_pages tests/consumer/scene_pages.c)
    target_link_libraries(argand_scene_pages PRIVATE Argand::argand)
    add_test(NAME scene_pages COMMAND argand_scene_pages)
    add_executable(argand_scene_schedule tests/consumer/scene_schedule.c)
    target_link_libraries(argand_scene_schedule PRIVATE Argand::argand)
    add_test(NAME scene_schedule COMMAND argand_scene_schedule)
    add_executable(argand_scene_undo tests/consumer/scene_undo.c)
    target_link_libraries(argand_scene_undo PRIVATE Argand::argand)
    add_test(NAME scene_undo COMMAND argand_scene_undo)
    add_executable(argand_palette tests/consumer/palette.c)
    target_link_libraries(argand_palette PRIVATE Argand::argand)
    add_test(NAME palette COMMAND argand_palette)
    add_test(NAME palettes_shipped COMMAND argand_palette --shipped "${CMAKE_CURRENT_SOURCE_DIR}/palettes/argand.json")
    add_executable(argand_page_palette tests/consumer/page_palette.c)
    target_link_libraries(argand_page_palette PRIVATE Argand::argand)
    add_test(NAME page_palette COMMAND argand_page_palette ${CMAKE_CURRENT_SOURCE_DIR}/palettes/argand.json)
    add_executable(argand_tdf tests/consumer/tdf.c)
    target_link_libraries(argand_tdf PRIVATE Argand::argand)
    add_test(NAME tdf COMMAND argand_tdf)
    add_executable(argand_picture tests/consumer/picture.c)
    target_link_libraries(argand_picture PRIVATE Argand::argand)
    add_test(NAME picture COMMAND argand_picture)
    add_test(NAME picture_fuzz COMMAND argand_picture --fuzz)
    # Small files that ask for a lot of work are refused or cut short; one that is not shows as a test that does not end.
    set_tests_properties(picture picture_fuzz PROPERTIES TIMEOUT 300)
    add_executable(argand_picture_view tests/consumer/picture_view.c)
    target_link_libraries(argand_picture_view PRIVATE Argand::argand)
    add_test(NAME picture_view COMMAND argand_picture_view)
    add_executable(argand_frame_pictures tests/frame_pictures.c)
    target_link_libraries(argand_frame_pictures PRIVATE Argand::argand)
    target_include_directories(argand_frame_pictures PRIVATE src)
    add_test(NAME frame_pictures COMMAND argand_frame_pictures)
    add_executable(argand_picture_write tests/picture_write.c)
    target_link_libraries(argand_picture_write PRIVATE Argand::argand)
    target_include_directories(argand_picture_write PRIVATE src)
    add_test(NAME picture_write COMMAND argand_picture_write)
    add_executable(argand_sixel tests/sixel.c)
    target_link_libraries(argand_sixel PRIVATE Argand::argand)
    target_include_directories(argand_sixel PRIVATE src)
    add_test(NAME sixel COMMAND argand_sixel)
    add_executable(argand_present_pictures tests/consumer/present_pictures.c)
    target_link_libraries(argand_present_pictures PRIVATE Argand::argand)
    add_test(NAME present_pictures COMMAND argand_present_pictures)
    add_executable(argand_picture_ask tests/consumer/picture_ask.c)
    target_link_libraries(argand_picture_ask PRIVATE Argand::argand)
    add_test(NAME picture_ask COMMAND argand_picture_ask)
    add_executable(argand_scene_picture tests/consumer/scene_picture.c)
    target_link_libraries(argand_scene_picture PRIVATE Argand::argand)
    if(ARGAND_BUILD_SPATIAL)
        target_link_libraries(argand_scene_picture PRIVATE Argand::spatial)
        target_compile_definitions(argand_scene_picture PRIVATE ARGAND_TEST_SPATIAL=1)
    endif()
    add_test(NAME scene_picture COMMAND argand_scene_picture)
    add_executable(argand_outline_font tests/consumer/outline_font.c)
    target_link_libraries(argand_outline_font PRIVATE Argand::argand)
    add_test(NAME outline_font COMMAND argand_outline_font)
endif()

if(BUILD_TESTING)
    find_package(Threads QUIET)
    add_executable(argand_abi_conformance tests/consumer/abi_conformance.c)
    target_compile_definitions(argand_abi_conformance PRIVATE ARGAND_ABI_TEST_MAIN)
    set_target_properties(argand_abi_conformance PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    target_link_libraries(argand_abi_conformance PRIVATE Argand::argand)
    add_test(NAME abi_conformance COMMAND argand_abi_conformance)
    add_executable(argand_damage tests/consumer/damage.c)
    target_link_libraries(argand_damage PRIVATE Argand::argand)
    add_test(NAME damage COMMAND argand_damage)
    if(TARGET Argand::simulation)
        add_executable(argand_surface_flow_contract tests/consumer/surface_flow.c)
        target_link_libraries(argand_surface_flow_contract PRIVATE Argand::simulation)
        add_test(NAME surface_flow COMMAND argand_surface_flow_contract)
        add_executable(argand_surface_transport_contract tests/consumer/surface_transport.c)
        target_link_libraries(argand_surface_transport_contract PRIVATE Argand::simulation)
        add_test(NAME surface_transport COMMAND argand_surface_transport_contract)
        add_executable(argand_hull_immersion_contract tests/consumer/hull_immersion.c)
        target_link_libraries(argand_hull_immersion_contract PRIVATE Argand::simulation)
        add_test(NAME hull_immersion COMMAND argand_hull_immersion_contract)
        add_executable(argand_fluid_coupling_contract tests/consumer/fluid_coupling.c)
        target_link_libraries(argand_fluid_coupling_contract PRIVATE Argand::simulation)
        add_test(NAME fluid_coupling COMMAND argand_fluid_coupling_contract)
        add_executable(argand_surface_response_contract tests/consumer/surface_response.c)
        target_link_libraries(argand_surface_response_contract PRIVATE Argand::simulation)
        add_test(NAME surface_response COMMAND argand_surface_response_contract)
        add_executable(argand_simulation_view tests/consumer/simulation_view.c)
        target_link_libraries(argand_simulation_view PRIVATE Argand::simulation Argand::spatial)
        add_test(NAME simulation_view COMMAND argand_simulation_view)
        if(TARGET Argand::graph)
            add_executable(argand_glyph_style tests/consumer/glyph_style.c)
            target_link_libraries(argand_glyph_style PRIVATE Argand::simulation Argand::spatial Argand::graph)
            add_test(NAME glyph_style COMMAND argand_glyph_style)
        endif()
        add_executable(argand_surface_contact_contract tests/consumer/surface_contact.c)
        target_link_libraries(argand_surface_contact_contract PRIVATE Argand::simulation Argand::spatial)
        add_test(NAME surface_contact COMMAND argand_surface_contact_contract)
        if(Threads_FOUND AND CMAKE_USE_PTHREADS_INIT)
            foreach(contract IN ITEMS surface_transport hull_immersion fluid_coupling)
                target_compile_definitions(argand_${contract}_contract PRIVATE ARGAND_TEST_PTHREAD)
                target_link_libraries(argand_${contract}_contract PRIVATE Threads::Threads)
            endforeach()
        endif()
    endif()
    if(TARGET Argand::spatial)
        add_executable(argand_spatial_contract tests/consumer/spatial.c)
        target_link_libraries(argand_spatial_contract PRIVATE Argand::spatial)
        add_test(NAME spatial COMMAND argand_spatial_contract)
        add_executable(argand_spatial_projection_contract tests/consumer/spatial_projection.c)
        target_link_libraries(argand_spatial_projection_contract PRIVATE Argand::spatial)
        add_test(NAME spatial_projection COMMAND argand_spatial_projection_contract)
        add_executable(argand_spatial_mesh_contract tests/consumer/spatial_mesh.c)
        target_link_libraries(argand_spatial_mesh_contract PRIVATE Argand::spatial)
        add_test(NAME spatial_mesh COMMAND argand_spatial_mesh_contract)
        add_executable(argand_layer_raster_contract tests/consumer/layer_raster.c)
        target_link_libraries(argand_layer_raster_contract PRIVATE Argand::spatial)
        add_test(NAME layer_raster COMMAND argand_layer_raster_contract)
        add_executable(argand_spatial_quick tests/consumer/spatial_quick.c)
        target_link_libraries(argand_spatial_quick PRIVATE Argand::spatial)
        add_test(NAME spatial_quick COMMAND argand_spatial_quick)
        add_executable(argand_spatial_ribbon_contract tests/consumer/spatial_ribbon.c)
        target_link_libraries(argand_spatial_ribbon_contract PRIVATE Argand::spatial)
        add_test(NAME spatial_ribbon COMMAND argand_spatial_ribbon_contract)
        add_executable(argand_spatial_surface_contract tests/consumer/spatial_surface.c)
        target_link_libraries(argand_spatial_surface_contract PRIVATE Argand::spatial)
        add_test(NAME spatial_surface COMMAND argand_spatial_surface_contract)
        add_executable(argand_model_view tests/consumer/model_view.c)
        target_link_libraries(argand_model_view PRIVATE Argand::spatial)
        add_test(NAME model_view COMMAND argand_model_view)
        add_executable(argand_model_mirror tests/consumer/model_mirror.c)
        target_link_libraries(argand_model_mirror PRIVATE Argand::spatial)
        add_test(NAME model_mirror COMMAND argand_model_mirror)
        add_executable(argand_pins tests/consumer/pins.c)
        target_link_libraries(argand_pins PRIVATE Argand::spatial)
        add_test(NAME pins COMMAND argand_pins)
        add_executable(argand_scene_pins tests/consumer/scene_pins.c)
        target_link_libraries(argand_scene_pins PRIVATE Argand::spatial)
        add_test(NAME scene_pins COMMAND argand_scene_pins)
        add_executable(argand_model_shapes tests/consumer/model_shapes.c)
        target_link_libraries(argand_model_shapes PRIVATE Argand::spatial)
        add_test(NAME model_shapes COMMAND argand_model_shapes)
        add_executable(argand_camera_rig_contract tests/consumer/camera_rig.c)
        target_link_libraries(argand_camera_rig_contract PRIVATE Argand::spatial)
        add_test(NAME camera_rig COMMAND argand_camera_rig_contract)
        add_executable(argand_camera_flight_golden tests/consumer/camera_flight_golden.c)
        target_link_libraries(argand_camera_flight_golden PRIVATE Argand::spatial)
        add_test(NAME camera_flight_golden COMMAND argand_camera_flight_golden)
        add_executable(argand_backdrop_view tests/consumer/backdrop_view.c)
        target_link_libraries(argand_backdrop_view PRIVATE Argand::spatial)
        add_test(NAME backdrop_view COMMAND argand_backdrop_view)
        add_executable(argand_backdrop_contract tests/consumer/backdrop.c)
        target_link_libraries(argand_backdrop_contract PRIVATE Argand::spatial)
        add_test(NAME backdrop COMMAND argand_backdrop_contract)
        add_executable(argand_own_names tests/consumer/own_names.c)
        target_link_libraries(argand_own_names PRIVATE Argand::spatial)
        add_test(NAME own_names COMMAND argand_own_names)
        add_executable(argand_window_background tests/consumer/window_background.c)
        target_link_libraries(argand_window_background PRIVATE Argand::spatial)
        add_test(NAME window_background COMMAND argand_window_background)
        add_executable(argand_weather tests/consumer/weather.c)
        target_link_libraries(argand_weather PRIVATE Argand::spatial)
        add_test(NAME weather COMMAND argand_weather)
        find_package(Python3 QUIET COMPONENTS Interpreter)
        if(Python3_Interpreter_FOUND)
            add_test(NAME packs_current COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/packs/make_packs.py" --check)
            # docs/DESCRIPTIONS.md: every description of the product in one file, the same as the sources.
            add_test(NAME descriptions_current COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/descriptions.py" check)
            add_test(NAME descriptions_tool COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_descriptions.py")
            # The Swift package compiles every source of the library.
            add_test(NAME swift_sources_current COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/swift_sources.py" --check)
            # One idea, one type: no two public records or lists say the same thing.
            add_test(NAME duplicate_types COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/duplicate_types.py" check)
            add_test(NAME duplicate_types_tool COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_duplicate_types.py")
            # A static library shares its names with the program: every name begins with argand_, or the program could take it.
            if(CMAKE_NM AND NOT WIN32)
                add_test(NAME inner_names_tool COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_inner_names.py")
                set(argand_name_libraries $<TARGET_FILE:argand>)
                foreach(library argand_gpu argand_graph argand_spatial argand_simulation argand_posix_host argand_gtk_host argand_web_host argand_integer)
                    if(TARGET ${library})
                        list(APPEND argand_name_libraries $<TARGET_FILE:${library}>)
                    endif()
                endforeach()
                add_test(NAME inner_names COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/inner_names.py" "${CMAKE_NM}" ${argand_name_libraries})
            endif()
            add_test(NAME coverage_tool COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_coverage.py")
            add_test(NAME release_tool COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_release.py")
            add_test(NAME name_tool COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_name.py")
            # No sprintf or vsprintf in a C source: with the address sanitizer one call stops a build on a Mac.
            add_test(NAME unbounded_prints COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/unbounded_prints.py" check)
            add_test(NAME unbounded_prints_tool COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_unbounded_prints.py")
            # The README's line for each language names a program that is there; CI's bindings job runs them.
            add_test(NAME readme_lines COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/readme_lines.py" check)
            add_test(NAME readme_lines_tool COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_readme_lines.py")
            # The agent skills: frontmatter, links and the index (skills/README.md). Their example
            # documents are rendered by the same script with --runner, once the scene runner is built.
            add_test(NAME skills_current COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/skills/check_skills.py")
        endif()
        add_executable(argand_scene_vocabulary_dump tests/consumer/scene_vocabulary_dump.c)
        target_link_libraries(argand_scene_vocabulary_dump PRIVATE Argand::spatial)
        if(Python3_Interpreter_FOUND)
            # docs/PACK-CONTENTS.md is generated by tools/packs/contents.py from the packs and the library's own vocabulary.
            add_test(NAME pack_vocabulary COMMAND argand_scene_vocabulary_dump "${CMAKE_CURRENT_BINARY_DIR}/scene-vocabulary.json")
            add_test(NAME pack_contents_current COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/packs/contents.py"
                     --vocabulary "${CMAKE_CURRENT_BINARY_DIR}/scene-vocabulary.json" --markdown "${CMAKE_CURRENT_SOURCE_DIR}/docs/PACK-CONTENTS.md" --check)
            set_tests_properties(pack_vocabulary PROPERTIES FIXTURES_SETUP pack_vocabulary)
            set_tests_properties(pack_contents_current PROPERTIES FIXTURES_REQUIRED pack_vocabulary)
        endif()
        add_executable(argand_scene_pack_shipped tests/consumer/scene_pack_shipped.c)
        target_link_libraries(argand_scene_pack_shipped PRIVATE Argand::spatial)
        target_compile_definitions(argand_scene_pack_shipped PRIVATE ARGAND_PACKS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/packs")
        add_test(NAME scene_pack_shipped COMMAND argand_scene_pack_shipped)
        add_executable(argand_sky tests/consumer/sky.c)
        target_link_libraries(argand_sky PRIVATE Argand::spatial)
        add_test(NAME sky COMMAND argand_sky)
        add_executable(argand_stage_background tests/consumer/stage_background.c)
        target_link_libraries(argand_stage_background PRIVATE Argand::spatial)
        add_test(NAME stage_background COMMAND argand_stage_background)
        add_executable(argand_graph_spatial tests/consumer/graph_spatial.c)
        target_link_libraries(argand_graph_spatial PRIVATE Argand::spatial)
        add_test(NAME graph_spatial COMMAND argand_graph_spatial)
        add_executable(argand_graph_scene tests/consumer/graph_scene.c)
        target_link_libraries(argand_graph_scene PRIVATE Argand::spatial)
        add_test(NAME graph_scene COMMAND argand_graph_scene)
        add_executable(argand_scene_model_view tests/consumer/scene_model_view.c)
        target_link_libraries(argand_scene_model_view PRIVATE Argand::spatial)
        add_test(NAME scene_model_view COMMAND argand_scene_model_view)
        add_executable(argand_scene_model_flight tests/consumer/scene_model_flight.c)
        target_link_libraries(argand_scene_model_flight PRIVATE Argand::spatial)
        add_test(NAME scene_model_flight COMMAND argand_scene_model_flight)
        add_executable(argand_sky_motion tests/consumer/sky_motion.c)
        target_link_libraries(argand_sky_motion PRIVATE Argand::spatial)
        add_test(NAME sky_motion COMMAND argand_sky_motion)
    endif()
    if(TARGET Argand::spatial AND TARGET Argand::graph)
        # The scene runner of examples/scene-json, without the examples' formulas.
        set(scene_runner_directory "${CMAKE_CURRENT_SOURCE_DIR}/examples/scene-json")
        add_library(argand_scene_runner STATIC EXCLUDE_FROM_ALL "${scene_runner_directory}/document.c" "${scene_runner_directory}/screen.c"
                    "${scene_runner_directory}/check.c" "${scene_runner_directory}/carry.c")
        target_include_directories(argand_scene_runner PUBLIC "${scene_runner_directory}")
        target_link_libraries(argand_scene_runner PUBLIC Argand::spatial Argand::graph)
        if(NOT MSVC)
            target_compile_options(argand_scene_runner PRIVATE -Wall -Wextra -Wpedantic -Werror)
        endif()
        set_target_properties(argand_scene_runner PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
        add_executable(argand_scene_document tests/consumer/scene_document.c)
        target_link_libraries(argand_scene_document PRIVATE argand_scene_runner)
        add_test(NAME scene_document COMMAND argand_scene_document)
        add_executable(argand_scene_check tests/consumer/scene_check.c)
        target_link_libraries(argand_scene_check PRIVATE argand_scene_runner)
        add_test(NAME scene_check COMMAND argand_scene_check "${CMAKE_CURRENT_BINARY_DIR}")
        file(GLOB scene_runner_documents CONFIGURE_DEPENDS "${scene_runner_directory}/widgets/*.json" "${CMAKE_CURRENT_SOURCE_DIR}/skills/argand-*/examples/*.json")
        add_executable(argand_scene_carry tests/consumer/scene_carry.c)
        target_link_libraries(argand_scene_carry PRIVATE argand_scene_runner)
        add_test(NAME scene_carry COMMAND argand_scene_carry ${scene_runner_documents})
        find_package(Python3 QUIET COMPONENTS Interpreter)
        if(TARGET Argand::posix_host AND Python3_Interpreter_FOUND)
            add_executable(argand_scene_json "${scene_runner_directory}/main.c" "${scene_runner_directory}/watch.c")
            target_link_libraries(argand_scene_json PRIVATE argand_scene_runner Argand::posix_host)
            target_compile_definitions(argand_scene_json PRIVATE RUNNER_TERMINAL _XOPEN_SOURCE=700 _DARWIN_C_SOURCE _DEFAULT_SOURCE)
            target_compile_options(argand_scene_json PRIVATE -Wall -Wextra -Wpedantic -Werror)
            set_target_properties(argand_scene_json PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
            add_test(NAME scene_sample COMMAND argand_scene_json --test "${scene_runner_directory}/tests/settings.test.json")
            add_test(NAME scene_watch COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/scene_watch.py" $<TARGET_FILE:argand_scene_json>)
            set_tests_properties(scene_watch PROPERTIES TIMEOUT 300)
        endif()
    endif()
    add_executable(argand_particles tests/consumer/particles.c)
    target_link_libraries(argand_particles PRIVATE Argand::argand)
    add_test(NAME particles COMMAND argand_particles)
    add_executable(argand_deposits tests/consumer/deposits.c)
    target_link_libraries(argand_deposits PRIVATE Argand::argand)
    add_test(NAME deposits COMMAND argand_deposits)
    add_executable(argand_particle_effects tests/consumer/particle_effects.c)
    target_link_libraries(argand_particle_effects PRIVATE Argand::argand)
    add_test(NAME particle_effects COMMAND argand_particle_effects)
    add_executable(argand_cell_layer tests/consumer/cell_layer.c)
    target_link_libraries(argand_cell_layer PRIVATE Argand::argand)
    add_test(NAME cell_layer COMMAND argand_cell_layer)
    add_executable(argand_particle_program tests/consumer/particle_program.c)
    target_link_libraries(argand_particle_program PRIVATE Argand::argand)
    add_test(NAME particle_program COMMAND argand_particle_program)
    add_executable(argand_particle_tiles tests/consumer/particle_tiles.c)
    target_link_libraries(argand_particle_tiles PRIVATE Argand::argand)
    add_test(NAME particle_tiles COMMAND argand_particle_tiles)
    add_executable(argand_fields tests/consumer/fields.c)
    target_link_libraries(argand_fields PRIVATE Argand::argand)
    add_test(NAME fields COMMAND argand_fields)
    add_executable(argand_window tests/consumer/window.c)
    target_link_libraries(argand_window PRIVATE Argand::argand)
    add_test(NAME window COMMAND argand_window)
    add_executable(argand_notification tests/consumer/notification.c)
    target_link_libraries(argand_notification PRIVATE Argand::argand)
    add_test(NAME notification COMMAND argand_notification)
    if(TARGET Argand::graph)
        add_executable(argand_graph_layout tests/consumer/graph_layout.c)
        target_link_libraries(argand_graph_layout PRIVATE Argand::graph)
        add_test(NAME graph_layout COMMAND argand_graph_layout)
        add_executable(argand_graph_edges tests/consumer/graph_edges.c)
        target_link_libraries(argand_graph_edges PRIVATE Argand::graph)
        add_test(NAME graph_edges COMMAND argand_graph_edges)
        add_executable(argand_graph_view tests/consumer/graph_view.c)
        target_link_libraries(argand_graph_view PRIVATE Argand::graph)
        add_test(NAME graph_view COMMAND argand_graph_view)
        add_executable(argand_scene_graph tests/consumer/scene_graph.c)
        target_link_libraries(argand_scene_graph PRIVATE Argand::graph)
        add_test(NAME scene_graph COMMAND argand_scene_graph)
        add_executable(argand_graph_workflow tests/consumer/graph_workflow.c)
        target_link_libraries(argand_graph_workflow PRIVATE Argand::graph)
        add_test(NAME graph_workflow COMMAND argand_graph_workflow)
    endif()
    add_executable(argand_plot tests/consumer/plot.c)
    target_link_libraries(argand_plot PRIVATE Argand::argand)
    add_test(NAME plot COMMAND argand_plot)
    add_executable(argand_plot_ground tests/consumer/plot_ground.c)
    target_link_libraries(argand_plot_ground PRIVATE Argand::argand)
    add_test(NAME plot_ground COMMAND argand_plot_ground)
    add_executable(argand_digits_fit tests/consumer/digits_fit.c)
    target_link_libraries(argand_digits_fit PRIVATE Argand::argand)
    # Every pair of digits in every field takes minutes: the fields are dealt out to four tests, side by side.
    add_test(NAME digits_fit COMMAND argand_digits_fit bay scene fixed)
    add_test(NAME digits_fit_differs COMMAND argand_digits_fit differs)
    foreach(share RANGE 3)
        add_test(NAME digits_fit_pairs_${share} COMMAND argand_digits_fit pairs ${share}/4)
    endforeach()
    add_executable(argand_state_update tests/consumer/state_update.c)
    target_link_libraries(argand_state_update PRIVATE Argand::argand)
    add_test(NAME state_update COMMAND argand_state_update)
    add_executable(argand_event_rules tests/consumer/event_rules.c)
    target_link_libraries(argand_event_rules PRIVATE Argand::argand)
    add_test(NAME event_rules COMMAND argand_event_rules)
    add_executable(argand_style tests/consumer/style.c)
    target_link_libraries(argand_style PRIVATE Argand::argand)
    add_test(NAME style COMMAND argand_style)
    add_executable(argand_binding tests/consumer/binding.c)
    target_link_libraries(argand_binding PRIVATE Argand::argand)
    add_test(NAME binding COMMAND argand_binding)
    add_executable(argand_property_provider tests/consumer/property_provider.c)
    target_link_libraries(argand_property_provider PRIVATE Argand::argand)
    add_test(NAME property_provider COMMAND argand_property_provider)
    add_executable(argand_panel_transform tests/consumer/panel_transform.c)
    target_link_libraries(argand_panel_transform PRIVATE Argand::argand)
    add_test(NAME panel_transform COMMAND argand_panel_transform)
    add_executable(argand_panel_plain tests/consumer/panel_plain.c)
    target_link_libraries(argand_panel_plain PRIVATE Argand::argand)
    add_test(NAME panel_plain COMMAND argand_panel_plain)
    add_executable(argand_glyph_quick tests/consumer/glyph_quick.c)
    target_link_libraries(argand_glyph_quick PRIVATE Argand::argand)
    add_test(NAME glyph_quick COMMAND argand_glyph_quick)
    add_executable(argand_text_effect tests/consumer/text_effect.c)
    target_link_libraries(argand_text_effect PRIVATE Argand::argand)
    add_test(NAME text_effect COMMAND argand_text_effect)
    add_executable(argand_text_effect_options tests/consumer/text_effect_options.c)
    target_link_libraries(argand_text_effect_options PRIVATE Argand::argand)
    add_test(NAME text_effect_options COMMAND argand_text_effect_options)
    add_executable(argand_text_path tests/consumer/text_path.c)
    target_link_libraries(argand_text_path PRIVATE Argand::argand)
    add_test(NAME text_path COMMAND argand_text_path)
    add_executable(argand_prompt_look tests/consumer/prompt_look.c)
    target_link_libraries(argand_prompt_look PRIVATE Argand::argand)
    add_test(NAME prompt_look COMMAND argand_prompt_look)
    add_executable(argand_text_transition tests/consumer/text_transition.c)
    target_link_libraries(argand_text_transition PRIVATE Argand::argand)
    add_test(NAME text_transition COMMAND argand_text_transition)
    add_executable(argand_window_transition tests/consumer/window_transition.c)
    target_link_libraries(argand_window_transition PRIVATE Argand::argand)
    add_test(NAME window_transition COMMAND argand_window_transition)
    add_executable(argand_transition_clusters tests/consumer/transition_clusters.c)
    target_link_libraries(argand_transition_clusters PRIVATE Argand::argand)
    add_test(NAME transition_clusters COMMAND argand_transition_clusters)
    add_executable(argand_timeline tests/consumer/timeline.c)
    target_link_libraries(argand_timeline PRIVATE Argand::argand)
    add_test(NAME timeline COMMAND argand_timeline)
    add_executable(argand_spring tests/consumer/spring.c)
    target_link_libraries(argand_spring PRIVATE Argand::argand)
    add_test(NAME spring COMMAND argand_spring)
    add_executable(argand_contracts tests/contracts.c)
    target_link_libraries(argand_contracts PRIVATE Argand::argand)
    add_test(NAME component_contracts COMMAND argand_contracts)
    add_executable(argand_unicode_grapheme tests/unicode_grapheme.c)
    target_link_libraries(argand_unicode_grapheme PRIVATE Argand::argand)
    add_test(NAME unicode_grapheme COMMAND argand_unicode_grapheme
             "${CMAKE_CURRENT_SOURCE_DIR}/unicode/17.0.0/GraphemeBreakTest.txt")
    add_executable(argand_unicode_analysis tests/unicode_analysis.c)
    target_link_libraries(argand_unicode_analysis PRIVATE Argand::argand)
    add_test(NAME unicode_analysis COMMAND argand_unicode_analysis
             "${CMAKE_CURRENT_SOURCE_DIR}/unicode/17.0.0/LineBreakTest.txt"
             "${CMAKE_CURRENT_SOURCE_DIR}/unicode/17.0.0/BidiTest.txt"
             "${CMAKE_CURRENT_SOURCE_DIR}/unicode/17.0.0/BidiCharacterTest.txt")
    add_executable(argand_text_analysis_contracts tests/text_analysis_contracts.c)
    target_link_libraries(argand_text_analysis_contracts PRIVATE Argand::argand)
    add_test(NAME text_analysis_contracts COMMAND argand_text_analysis_contracts)
    add_executable(argand_text_layout tests/text_layout.c)
    target_link_libraries(argand_text_layout PRIVATE Argand::argand)
    add_test(NAME text_layout COMMAND argand_text_layout)
    add_executable(argand_text_storage tests/text_storage.c)
    target_link_libraries(argand_text_storage PRIVATE Argand::argand)
    add_test(NAME text_storage COMMAND argand_text_storage)
    add_executable(argand_paint_sampling tests/paint_sampling.c)
    target_link_libraries(argand_paint_sampling PRIVATE Argand::argand)
    add_test(NAME paint_sampling COMMAND argand_paint_sampling)
    add_executable(argand_surface tests/surface.c)
    target_link_libraries(argand_surface PRIVATE Argand::argand)
    add_test(NAME surface COMMAND argand_surface)
    add_executable(argand_blend tests/blend.c)
    target_link_libraries(argand_blend PRIVATE Argand::argand)
    add_test(NAME blend COMMAND argand_blend)
    add_executable(argand_srgb_tables tests/srgb_tables.c)
    target_link_libraries(argand_srgb_tables PRIVATE Argand::argand)
    # The test evaluates the library's own formulas, so it is compiled as the library is.
    if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(argand_srgb_tables PRIVATE -ffp-contract=off -fno-fast-math)
    elseif(MSVC)
        target_compile_options(argand_srgb_tables PRIVATE /fp:precise)
    endif()
    add_test(NAME srgb_tables COMMAND argand_srgb_tables)
    add_executable(argand_canvas tests/canvas.c)
    target_link_libraries(argand_canvas PRIVATE Argand::argand)
    add_test(NAME canvas COMMAND argand_canvas)
    add_executable(argand_presentation tests/presentation.c)
    target_link_libraries(argand_presentation PRIVATE Argand::argand)
    add_test(NAME presentation COMMAND argand_presentation)
    add_executable(argand_present_diff tests/present_diff.c)
    target_link_libraries(argand_present_diff PRIVATE Argand::argand)
    add_test(NAME present_diff COMMAND argand_present_diff)
    # A benchmark, not a gate: run it by hand.
    add_executable(argand_present_bench tests/bench/present_bench.c)
    target_link_libraries(argand_present_bench PRIVATE Argand::argand)
    add_executable(argand_component_lifecycle tests/component_lifecycle.c)
    target_link_libraries(argand_component_lifecycle PRIVATE Argand::argand)
    if(Threads_FOUND AND CMAKE_USE_PTHREADS_INIT)
        target_compile_definitions(argand_component_lifecycle PRIVATE ARGAND_TEST_PTHREAD)
        target_link_libraries(argand_component_lifecycle PRIVATE Threads::Threads)
    endif()
    add_test(NAME component_lifecycle COMMAND argand_component_lifecycle)
    add_executable(argand-bench tests/bench/render_bench.c)
    target_link_libraries(argand-bench PRIVATE Argand::argand)
    if(TARGET Argand::spatial)
        target_link_libraries(argand-bench PRIVATE Argand::spatial)
        target_compile_definitions(argand-bench PRIVATE ARGAND_BENCH_SPATIAL)
    endif()
    # The benchmark's counts are checked here; its times are read on a measuring machine, never by a test.
    # A quiet screen publishes, paints, allocates and copies nothing after its two warm frames.
    add_test(NAME render_bench_quiet COMMAND argand-bench quiet 50)
    set_tests_properties(render_bench_quiet PROPERTIES PASS_REGULAR_EXPRESSION
        "\"screen\":\"quiet\",\"frames\":50,.*\"publishes\":0,\"nodes_painted\":0,\"allocations\":0,\"full_frame_copies\":0,\"cells_copied\":0,")
    # A bar that moves at each frame of a 200-column screen: one node and its 200 cells, not the screen.
    add_test(NAME render_bench_dashboard COMMAND argand-bench dashboard 50)
    set_tests_properties(render_bench_dashboard PROPERTIES PASS_REGULAR_EXPRESSION
        "\"publishes\":50,\"nodes_painted\":50,.*\"partial\":50,\"cells_painted\":10000,")
    # One node changes at each frame (of seventeen; of a thousand), only that one is painted and no text is measured.
    foreach(screen bar scroll button choice large)
        add_test(NAME render_bench_${screen} COMMAND argand-bench ${screen} 50)
        set_tests_properties(render_bench_${screen} PROPERTIES PASS_REGULAR_EXPRESSION
            "\"publishes\":50,\"nodes_painted\":50,.*\"partial\":50,.*\"leaves_measured\":0,")
    endforeach()
    # One label gets another text at each frame: one label is measured.
    add_test(NAME render_bench_label COMMAND argand-bench label 50)
    set_tests_properties(render_bench_label PROPERTIES PASS_REGULAR_EXPRESSION
        "\"publishes\":50,.*\"leaves_measured\":50,")
    # A plane of 12,000 cells, each fitted once a frame; nine in ten and more of them take a shape or a dither.
    foreach(screen fit fit-palette)
        add_test(NAME render_bench_${screen} COMMAND argand-bench ${screen} 1)
        set_tests_properties(render_bench_${screen} PROPERTIES PASS_REGULAR_EXPRESSION
            "\"screen\":\"${screen}\",\"frames\":1,.*\"cells_fitted\":12000,\"cells_with_a_shape\":1[0-2][0-9][0-9][0-9],")
    endforeach()
    # A refused argument is answered with the usage text (a crash would not print it).
    add_test(NAME render_bench_bad_input COMMAND argand-bench quiet 0)
    add_test(NAME render_bench_bad_screen COMMAND argand-bench nowhere)
    set_tests_properties(render_bench_bad_input render_bench_bad_screen PROPERTIES
        PASS_REGULAR_EXPRESSION "^usage: argand-bench quiet")
    add_executable(argand_render_cpu tests/render_cpu.c)
    target_link_libraries(argand_render_cpu PRIVATE Argand::argand)
    add_test(NAME render_cpu COMMAND argand_render_cpu)
    # The frame comparison (tools/render/compare_frames.py) unpacks a source archive of each commit: what it
    # writes and what it refuses, on archives the test makes itself.
    if(UNIX AND Python3_Interpreter_FOUND)
        add_test(NAME frame_comparison_archive COMMAND "${Python3_EXECUTABLE}" -I
                 "${CMAKE_CURRENT_SOURCE_DIR}/tools/render/test_compare_frames.py")
        add_test(NAME record_anonymous COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/render/test_record.py")
        # The picture tool (tools/render/cells2png.py): the marks of letters, and letters its font lacks. It needs
        # Pillow, as the tool does, and is skipped where there is none.
        add_test(NAME picture_tool COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/render/test_cells2png.py")
        set_tests_properties(picture_tool PROPERTIES SKIP_RETURN_CODE 77)
    endif()
    add_executable(argand_tree_damage tests/tree_damage.c)
    target_link_libraries(argand_tree_damage PRIVATE Argand::argand)
    add_test(NAME tree_damage COMMAND argand_tree_damage)
    add_executable(argand_color_picker tests/color_picker.c)
    target_link_libraries(argand_color_picker PRIVATE Argand::argand)
    add_test(NAME color_picker COMMAND argand_color_picker)
    add_executable(argand_shader tests/shader.c)
    target_link_libraries(argand_shader PRIVATE Argand::argand)
    add_test(NAME shader COMMAND argand_shader)
    add_executable(argand_scene_shader tests/scene_shader.c)
    target_link_libraries(argand_scene_shader PRIVATE Argand::argand)
    add_test(NAME scene_shader COMMAND argand_scene_shader)
    if(TARGET Argand::gpu AND TARGET Argand::spatial)
        add_executable(argand_gpu_shader tests/gpu_shader.c)
        target_link_libraries(argand_gpu_shader PRIVATE Argand::gpu Argand::spatial)
        add_test(NAME gpu_shader COMMAND argand_gpu_shader)
        set_tests_properties(gpu_shader PROPERTIES SKIP_RETURN_CODE 77)
    endif()
    add_executable(argand_partial_paint tests/partial_paint.c)
    target_link_libraries(argand_partial_paint PRIVATE Argand::argand)
    add_test(NAME partial_paint COMMAND argand_partial_paint)
    add_executable(argand_publish_reuse tests/publish_reuse.c)
    target_link_libraries(argand_publish_reuse PRIVATE Argand::argand)
    add_test(NAME publish_reuse COMMAND argand_publish_reuse)
    add_executable(argand_box_layout tests/box_layout.c)
    target_link_libraries(argand_box_layout PRIVATE Argand::argand)
    add_test(NAME box_layout COMMAND argand_box_layout)
    add_executable(argand_viewport tests/consumer/viewport.c)
    target_link_libraries(argand_viewport PRIVATE Argand::argand)
    add_test(NAME viewport COMMAND argand_viewport)
    add_executable(argand_composition tests/consumer/composition.c tests/consumer/indicator.c)
    target_link_libraries(argand_composition PRIVATE Argand::argand)
    add_test(NAME composition COMMAND argand_composition)
    add_executable(argand_input tests/consumer/input.c)
    target_link_libraries(argand_input PRIVATE Argand::argand)
    add_test(NAME input COMMAND argand_input)
    add_executable(argand_routing tests/consumer/routing.c)
    target_link_libraries(argand_routing PRIVATE Argand::argand)
    add_test(NAME routing COMMAND argand_routing)
    add_executable(argand_editor tests/consumer/editor.c)
    target_link_libraries(argand_editor PRIVATE Argand::argand)
    add_test(NAME editor COMMAND argand_editor)
    add_executable(argand_editor_history tests/consumer/editor_history.c)
    target_link_libraries(argand_editor_history PRIVATE Argand::argand)
    add_test(NAME editor_history COMMAND argand_editor_history)
    add_executable(argand_controls tests/consumer/controls.c)
    target_link_libraries(argand_controls PRIVATE Argand::argand)
    add_test(NAME controls COMMAND argand_controls)
    add_executable(argand_table tests/consumer/table.c)
    target_link_libraries(argand_table PRIVATE Argand::argand)
    add_test(NAME table COMMAND argand_table)
    add_executable(argand_table_columns tests/consumer/table_columns.c)
    target_link_libraries(argand_table_columns PRIVATE Argand::argand)
    add_test(NAME table_columns COMMAND argand_table_columns)
    add_executable(argand_diff tests/consumer/diff.c)
    target_link_libraries(argand_diff PRIVATE Argand::argand)
    add_test(NAME diff COMMAND argand_diff)
    add_executable(argand_diff_view tests/consumer/diff_view.c)
    target_link_libraries(argand_diff_view PRIVATE Argand::argand)
    add_test(NAME diff_view COMMAND argand_diff_view)
    add_executable(argand_lanes tests/consumer/lanes.c)
    target_link_libraries(argand_lanes PRIVATE Argand::argand)
    add_test(NAME lanes COMMAND argand_lanes)
    add_executable(argand_terminal tests/consumer/terminal.c)
    target_link_libraries(argand_terminal PRIVATE Argand::argand)
    add_test(NAME terminal COMMAND argand_terminal)
    add_executable(argand_terminal_view tests/consumer/terminal_view.c)
    target_link_libraries(argand_terminal_view PRIVATE Argand::argand)
    add_test(NAME terminal_view COMMAND argand_terminal_view)
    add_executable(argand_terminal_sessions tests/consumer/terminal_sessions.c)
    target_link_libraries(argand_terminal_sessions PRIVATE Argand::argand)
    add_test(NAME terminal_sessions COMMAND argand_terminal_sessions "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/terminal"
        noise-1 noise-2 shell less vim nvim fzf panes)
    add_executable(argand_rows tests/consumer/rows.c)
    target_link_libraries(argand_rows PRIVATE Argand::argand)
    add_test(NAME rows COMMAND argand_rows)
    add_executable(argand_json tests/consumer/json.c)
    target_link_libraries(argand_json PRIVATE Argand::argand)
    add_test(NAME json COMMAND argand_json)
    add_executable(argand_expression tests/consumer/expression.c)
    target_link_libraries(argand_expression PRIVATE Argand::argand)
    add_test(NAME expression COMMAND argand_expression)
    add_executable(argand_scene_pack tests/consumer/scene_pack.c)
    target_link_libraries(argand_scene_pack PRIVATE Argand::argand)
    add_test(NAME scene_pack COMMAND argand_scene_pack)
    add_executable(argand_scene_pack_base tests/consumer/scene_pack_base.c)
    target_link_libraries(argand_scene_pack_base PRIVATE Argand::argand)
    add_test(NAME scene_pack_base COMMAND argand_scene_pack_base)
    add_executable(argand_store_limits tests/consumer/store_limits.c)
    target_link_libraries(argand_store_limits PRIVATE Argand::argand)
    add_test(NAME store_limits COMMAND argand_store_limits)
    add_executable(argand_scene_import tests/consumer/scene_import.c)
    target_link_libraries(argand_scene_import PRIVATE Argand::argand)
    target_compile_definitions(argand_scene_import PRIVATE ARGAND_IMPORT_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/import"
                               ARGAND_SOURCE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME scene_import COMMAND argand_scene_import)
    # Run the wall-clock checks independently of the other CTest cases.
    set_tests_properties(json scene_import PROPERTIES RUN_SERIAL TRUE)
    add_test(NAME scene_import_memory COMMAND argand_scene_import --memory)
    add_test(NAME scene_import_fuzz COMMAND argand_scene_import --fuzz)
    add_executable(argand_scene_feed tests/consumer/scene_feed.c)
    target_link_libraries(argand_scene_feed PRIVATE Argand::argand)
    add_test(NAME scene_feed COMMAND argand_scene_feed)
    add_executable(argand_scene_events tests/consumer/scene_events.c)
    target_link_libraries(argand_scene_events PRIVATE Argand::argand)
    add_test(NAME scene_events COMMAND argand_scene_events)
    add_executable(argand_scene_shown tests/consumer/scene_shown.c)
    target_link_libraries(argand_scene_shown PRIVATE Argand::argand)
    add_test(NAME scene_shown COMMAND argand_scene_shown)
    add_executable(argand_scene_moves tests/consumer/scene_moves.c)
    target_link_libraries(argand_scene_moves PRIVATE Argand::argand)
    add_test(NAME scene_moves COMMAND argand_scene_moves)
    add_executable(argand_scene_project tests/consumer/scene_project.c)
    target_link_libraries(argand_scene_project PRIVATE Argand::argand)
    add_test(NAME scene_project COMMAND argand_scene_project)
    add_executable(argand_scene_project_mock tests/consumer/scene_project_mock.c)
    target_link_libraries(argand_scene_project_mock PRIVATE Argand::argand)
    add_test(NAME scene_project_mock COMMAND argand_scene_project_mock)
    add_executable(argand_scene_long_run tests/consumer/scene_long_run.c)
    target_link_libraries(argand_scene_long_run PRIVATE Argand::argand)
    add_test(NAME scene_long_run COMMAND argand_scene_long_run)
    add_executable(argand_spring_easing tests/consumer/spring_easing.c)
    target_link_libraries(argand_spring_easing PRIVATE Argand::argand)
    add_test(NAME spring_easing COMMAND argand_spring_easing)
    add_executable(argand_scene_motion tests/consumer/scene_motion.c)
    target_link_libraries(argand_scene_motion PRIVATE Argand::argand)
    add_test(NAME scene_motion COMMAND argand_scene_motion)
    add_executable(argand_scene tests/consumer/scene.c)
    target_link_libraries(argand_scene PRIVATE Argand::argand)
    add_test(NAME scene COMMAND argand_scene)
    add_executable(argand_scene_mix_choices tests/consumer/scene_mix_choices.c)
    target_link_libraries(argand_scene_mix_choices PRIVATE Argand::argand)
    if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(argand_scene_mix_choices PRIVATE -ffp-contract=off)
    endif()
    add_test(NAME scene_mix_choices COMMAND argand_scene_mix_choices)
    add_executable(argand_scene_layer tests/consumer/scene_layer.c)
    target_link_libraries(argand_scene_layer PRIVATE Argand::argand)
    add_test(NAME scene_layer COMMAND argand_scene_layer)
    add_executable(argand_scene_look tests/consumer/scene_look.c)
    target_link_libraries(argand_scene_look PRIVATE Argand::argand)
    add_test(NAME scene_look COMMAND argand_scene_look)
    add_executable(argand_skin tests/consumer/skin.c)
    target_link_libraries(argand_skin PRIVATE Argand::argand)
    add_test(NAME skin COMMAND argand_skin)
    add_executable(argand_stage tests/consumer/stage.c)
    target_link_libraries(argand_stage PRIVATE Argand::argand)
    add_test(NAME stage COMMAND argand_stage)
    add_executable(argand_depth tests/consumer/depth.c)
    target_link_libraries(argand_depth PRIVATE Argand::argand)
    add_test(NAME depth COMMAND argand_depth)
    add_executable(argand_mix tests/consumer/mix.c)
    target_link_libraries(argand_mix PRIVATE Argand::argand)
    if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(argand_mix PRIVATE -ffp-contract=off)
    endif()
    add_test(NAME mix COMMAND argand_mix)
    add_executable(argand_paint_mix tests/consumer/paint_mix.c)
    target_link_libraries(argand_paint_mix PRIVATE Argand::argand)
    add_test(NAME paint_mix COMMAND argand_paint_mix)
    add_executable(argand_prompt tests/consumer/prompt.c)
    target_link_libraries(argand_prompt PRIVATE Argand::argand)
    add_test(NAME prompt COMMAND argand_prompt)
    add_executable(argand_status_area tests/consumer/status_area.c)
    target_link_libraries(argand_status_area PRIVATE Argand::argand)
    add_test(NAME status_area COMMAND argand_status_area)
    add_executable(argand_panel_mesh tests/consumer/panel_mesh.c)
    target_link_libraries(argand_panel_mesh PRIVATE Argand::argand)
    add_test(NAME panel_mesh COMMAND argand_panel_mesh)
    add_executable(argand_cell_shape tests/consumer/cell_shape.c)
    target_link_libraries(argand_cell_shape PRIVATE Argand::argand)
    add_test(NAME cell_shape COMMAND argand_cell_shape)
    add_executable(argand_cell_fit tests/consumer/cell_fit.c)
    target_link_libraries(argand_cell_fit PRIVATE Argand::argand)
    add_test(NAME cell_fit COMMAND argand_cell_fit)
    add_test(NAME cell_fit_palette COMMAND argand_cell_fit palette)
    add_test(NAME cell_fit_spaces COMMAND argand_cell_fit spaces)
    add_executable(argand_gradient_fill tests/consumer/gradient_fill.c)
    target_link_libraries(argand_gradient_fill PRIVATE Argand::argand)
    add_test(NAME gradient_targets COMMAND argand_gradient_fill)
    add_test(NAME gradient_oklab_default COMMAND argand_gradient_fill oklab)
    add_executable(argand_cell_blend tests/consumer/cell_blend.c)
    target_link_libraries(argand_cell_blend PRIVATE Argand::argand)
    add_test(NAME cell_blend COMMAND argand_cell_blend)
    add_test(NAME subcell_blend_properties COMMAND argand_cell_blend properties)
    add_executable(argand_cell_blend_surface tests/consumer/cell_blend_surface.c)
    target_link_libraries(argand_cell_blend_surface PRIVATE Argand::argand)
    add_test(NAME cell_blend_surface COMMAND argand_cell_blend_surface)
    add_executable(argand_glass_panel tests/consumer/glass_panel.c)
    target_link_libraries(argand_glass_panel PRIVATE Argand::argand)
    add_test(NAME glass_panel COMMAND argand_glass_panel)
    add_executable(argand_gradient_view tests/consumer/gradient_view.c)
    target_link_libraries(argand_gradient_view PRIVATE Argand::argand)
    add_test(NAME gradient_view COMMAND argand_gradient_view)
    add_executable(argand_color_defaults tests/consumer/color_defaults.c)
    target_link_libraries(argand_color_defaults PRIVATE Argand::argand)
    add_test(NAME color_defaults COMMAND argand_color_defaults)
    add_executable(argand_color_map tests/consumer/color_map.c)
    target_link_libraries(argand_color_map PRIVATE Argand::argand)
    add_test(NAME color_map COMMAND argand_color_map)
    add_executable(argand_shade tests/consumer/shade.c)
    target_link_libraries(argand_shade PRIVATE Argand::argand)
    add_test(NAME shade COMMAND argand_shade)
    add_executable(argand_modal tests/consumer/modal.c)
    target_link_libraries(argand_modal PRIVATE Argand::argand)
    add_test(NAME modal COMMAND argand_modal)
    add_executable(argand_placement tests/consumer/placement.c)
    target_link_libraries(argand_placement PRIVATE Argand::argand)
    add_test(NAME placement COMMAND argand_placement)
    add_executable(argand_menu tests/consumer/menu.c)
    target_link_libraries(argand_menu PRIVATE Argand::argand)
    add_test(NAME menu COMMAND argand_menu)
    add_executable(argand_tabs tests/consumer/tabs.c)
    target_link_libraries(argand_tabs PRIVATE Argand::argand)
    add_test(NAME tabs COMMAND argand_tabs)
    add_executable(argand_slider tests/consumer/slider.c)
    target_link_libraries(argand_slider PRIVATE Argand::argand)
    add_test(NAME slider COMMAND argand_slider)
    add_executable(argand_split tests/consumer/split.c)
    target_link_libraries(argand_split PRIVATE Argand::argand)
    add_test(NAME split COMMAND argand_split)
    add_executable(argand_tooltip tests/consumer/tooltip.c)
    target_link_libraries(argand_tooltip PRIVATE Argand::argand)
    add_test(NAME tooltip COMMAND argand_tooltip)

    add_executable(argand_keys_down tests/consumer/keys_down.c)
    target_link_libraries(argand_keys_down PRIVATE Argand::argand)
    add_test(NAME keys_down COMMAND argand_keys_down)
    add_executable(argand_fingers tests/consumer/fingers.c)
    target_link_libraries(argand_fingers PRIVATE Argand::argand)
    add_test(NAME fingers COMMAND argand_fingers)
    add_executable(argand_finger_wheel tests/consumer/finger_wheel.c)
    target_link_libraries(argand_finger_wheel PRIVATE Argand::argand)
    add_test(NAME finger_wheel COMMAND argand_finger_wheel)
    add_executable(argand_key_place tests/key_place.c)
    target_include_directories(argand_key_place PRIVATE src)
    target_link_libraries(argand_key_place PRIVATE Argand::argand)
    add_test(NAME key_place COMMAND argand_key_place)
    add_executable(argand_popover tests/consumer/popover.c)
    target_link_libraries(argand_popover PRIVATE Argand::argand)
    add_test(NAME popover COMMAND argand_popover)
    add_executable(argand_code_language tests/consumer/code_language.c)
    target_link_libraries(argand_code_language PRIVATE Argand::argand)
    add_test(NAME code_language COMMAND argand_code_language)
    add_executable(argand_code tests/consumer/code.c)
    target_link_libraries(argand_code PRIVATE Argand::argand)
    add_test(NAME code COMMAND argand_code)
    add_executable(argand_markdown tests/consumer/markdown.c)
    target_link_libraries(argand_markdown PRIVATE Argand::argand)
    add_test(NAME markdown COMMAND argand_markdown)
    add_executable(argand_accordion tests/consumer/accordion.c)
    target_link_libraries(argand_accordion PRIVATE Argand::argand)
    add_test(NAME accordion COMMAND argand_accordion)
    add_executable(argand_breadcrumb tests/consumer/breadcrumb.c)
    target_link_libraries(argand_breadcrumb PRIVATE Argand::argand)
    add_test(NAME breadcrumb COMMAND argand_breadcrumb)
    add_executable(argand_pages tests/consumer/pages.c)
    target_link_libraries(argand_pages PRIVATE Argand::argand)
    add_test(NAME pages COMMAND argand_pages)
    add_executable(argand_toasts tests/consumer/toasts.c)
    target_link_libraries(argand_toasts PRIVATE Argand::argand)
    add_test(NAME toasts COMMAND argand_toasts)
    add_executable(argand_palette_command tests/consumer/palette_command.c)
    target_link_libraries(argand_palette_command PRIVATE Argand::argand)
    add_test(NAME palette_command COMMAND argand_palette_command)
    add_executable(argand_form tests/consumer/form.c)
    target_link_libraries(argand_form PRIVATE Argand::argand)
    add_test(NAME form COMMAND argand_form)
    add_executable(argand_window_chrome tests/consumer/window_chrome.c)
    target_link_libraries(argand_window_chrome PRIVATE Argand::argand)
    add_test(NAME window_chrome COMMAND argand_window_chrome)
    add_executable(argand_modal_edit tests/consumer/modal_edit.c)
    target_link_libraries(argand_modal_edit PRIVATE Argand::argand)
    add_test(NAME modal_edit COMMAND argand_modal_edit)
    if(TARGET Argand::windows_host)
        add_executable(argand_windows_console tests/consumer/windows_host.c)
        target_link_libraries(argand_windows_console PRIVATE Argand::windows_host)
        add_test(NAME windows_console COMMAND argand_windows_console)
    endif()
    if(TARGET Argand::posix_host)
        find_package(Python3 QUIET COMPONENTS Interpreter)
        if(Python3_Interpreter_FOUND)
            add_executable(argand_posix_probe tests/consumer/posix_host.c)
            target_link_libraries(argand_posix_probe PRIVATE Argand::posix_host)
            add_test(NAME posix_terminal COMMAND "${Python3_EXECUTABLE}"
                     "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/posix_host.py" $<TARGET_FILE:argand_posix_probe>)
            add_executable(argand_keys_terminal tests/consumer/keys_terminal.c)
            target_link_libraries(argand_keys_terminal PRIVATE Argand::posix_host)
            add_test(NAME keys_terminal COMMAND argand_keys_terminal)
            set_tests_properties(keys_terminal PROPERTIES TIMEOUT 120)
            add_executable(argand_clipboard_terminal tests/consumer/clipboard_terminal.c)
            target_link_libraries(argand_clipboard_terminal PRIVATE Argand::posix_host)
            add_test(NAME clipboard_terminal COMMAND "${Python3_EXECUTABLE}"
                     "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/clipboard_terminal.py" $<TARGET_FILE:argand_clipboard_terminal>)
            set_tests_properties(clipboard_terminal PROPERTIES TIMEOUT 300)
            add_executable(argand_pictures_terminal tests/consumer/pictures_terminal.c)
            target_link_libraries(argand_pictures_terminal PRIVATE Argand::posix_host)
            add_test(NAME pictures_terminal COMMAND "${Python3_EXECUTABLE}"
                     "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/pictures_terminal.py" $<TARGET_FILE:argand_pictures_terminal>
                     "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/picture_terminal.inc")
            set_tests_properties(pictures_terminal PROPERTIES TIMEOUT 300)
            add_test(NAME pictures_tmux COMMAND "${Python3_EXECUTABLE}" -B
                     "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/pictures_tmux.py" $<TARGET_FILE:argand_pictures_terminal>
                     "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/picture_terminal.inc")
            set_tests_properties(pictures_tmux PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
            add_executable(argand_window_terminal tests/consumer/window_terminal.c)
            target_link_libraries(argand_window_terminal PRIVATE Argand::posix_host)
            add_test(NAME window_terminal COMMAND "${Python3_EXECUTABLE}"
                     "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/window_terminal.py" $<TARGET_FILE:argand_window_terminal>)
            add_executable(argand_panel_editor tests/consumer/panel_editor.c)
            target_link_libraries(argand_panel_editor PRIVATE Argand::posix_host)
            add_test(NAME panel_editor COMMAND "${Python3_EXECUTABLE}"
                     "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/panel_editor.py" $<TARGET_FILE:argand_panel_editor>)
            if(TARGET Argand::graph)
                add_executable(argand_visual_terminal tests/consumer/visual_terminal.c)
                target_link_libraries(argand_visual_terminal PRIVATE Argand::posix_host Argand::graph)
                add_test(NAME visual_terminal COMMAND "${Python3_EXECUTABLE}"
                         "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/visual_terminal.py" $<TARGET_FILE:argand_visual_terminal>)
            endif()
            # A terminal at the far end of a connection: a server of the test's own, for nobody but it, with a key made for it.
            add_executable(argand_over_ssh tests/consumer/over_ssh.c)
            target_link_libraries(argand_over_ssh PRIVATE Argand::posix_host)
            add_test(NAME over_ssh COMMAND "${Python3_EXECUTABLE}" -B
                     "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/over_ssh.py" $<TARGET_FILE:argand_over_ssh>)
            set_tests_properties(over_ssh PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
            # A terminal that is asked whether it shows every color, played by the test.
            add_executable(argand_color_terminal tests/consumer/color_terminal.c)
            target_link_libraries(argand_color_terminal PRIVATE Argand::posix_host)
            add_test(NAME color_terminal COMMAND "${Python3_EXECUTABLE}" -B
                     "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/color_terminal.py" $<TARGET_FILE:argand_color_terminal>)
            set_tests_properties(color_terminal PROPERTIES TIMEOUT 120)
            # Both measure how late an answer or a picture is. On a small Mac that is busy with other tests they measured those.
            if(APPLE)
                set_tests_properties(over_ssh color_terminal PROPERTIES RUN_SERIAL TRUE)
            endif()
            add_executable(argand_terminal_profile tests/consumer/terminal_profile.c)
            target_link_libraries(argand_terminal_profile PRIVATE Argand::posix_host)
            add_test(NAME terminal_profiles COMMAND "${Python3_EXECUTABLE}"
                     "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/terminal_profile.py"
                     $<TARGET_FILE:argand_terminal_profile>)
            if(TARGET argand_web_host_test)
                # The web host's tests: a C probe (unit checks, and a host
                # the Python driver steps over pipes) and the page generator.
                # They use loopback TCP only.
                add_executable(argand_web_host_probe tests/consumer/web_host.c)
                target_link_libraries(argand_web_host_probe PRIVATE argand_web_host_test Argand::posix_host)
                target_include_directories(argand_web_host_probe PRIVATE src)
                add_test(NAME web_host_unit COMMAND argand_web_host_probe unit)
                add_test(NAME web_host_wire COMMAND "${Python3_EXECUTABLE}" -I
                         "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/web_host.py" $<TARGET_FILE:argand_web_host_probe>)
                set_tests_properties(web_host_wire PROPERTIES TIMEOUT 300)
                add_test(NAME web_host_page COMMAND "${Python3_EXECUTABLE}" -I
                         "${CMAKE_CURRENT_SOURCE_DIR}/tools/web_host_page.py" --check)
            endif()
            if(TARGET Argand::gtk_host AND TARGET Argand::spatial)
                # The GTK host's tests: a probe the Python driver steers over pipes,
                # in a private Xvfb, with XTest for input. They skip (status 77)
                # without Xvfb and the X libraries.
                add_executable(argand_gtk_host_probe tests/consumer/gtk_host.c)
                target_link_libraries(argand_gtk_host_probe PRIVATE Argand::gtk_host Argand::posix_host Argand::spatial)
                target_include_directories(argand_gtk_host_probe PRIVATE src)
                target_compile_options(argand_gtk_host_probe PRIVATE -Wall -Wextra -Werror)
                set_target_properties(argand_gtk_host_probe PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
                foreach(group IN ITEMS unit render input close resize mirror lifetime speed queue idle extra text paint)
                    add_test(NAME gtk_host_${group} COMMAND "${Python3_EXECUTABLE}" -I
                             "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/gtk_host.py" $<TARGET_FILE:argand_gtk_host_probe> ${group})
                    set_tests_properties(gtk_host_${group} PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
                endforeach()
                # The gtk-mirror example, built here against the tree: a pty and a private X server show that its loop wakes
                # for the tree's own updates.
                add_executable(argand_gtk_mirror_example examples/gtk-mirror/main.c)
                target_link_libraries(argand_gtk_mirror_example PRIVATE Argand::gtk_host Argand::posix_host)
                target_compile_options(argand_gtk_mirror_example PRIVATE -Wall -Wextra -Wpedantic -Werror)
                set_target_properties(argand_gtk_mirror_example PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
                add_test(NAME gtk_host_example COMMAND "${Python3_EXECUTABLE}" -I
                         "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/gtk_host.py" $<TARGET_FILE:argand_gtk_mirror_example> example)
                set_tests_properties(gtk_host_example PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
                # The same render group with a cache of two shaped glyphs: it must evict and go on drawing.
                add_test(NAME gtk_host_render_small_cache COMMAND "${Python3_EXECUTABLE}" -I
                         "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/gtk_host.py" $<TARGET_FILE:argand_gtk_host_probe> render
                         -- --layout-cache 2)
                set_tests_properties(gtk_host_render_small_cache PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
                # And with a cache of one: every glyph evicts the one before it.
                add_test(NAME gtk_host_render_cache_one COMMAND "${Python3_EXECUTABLE}" -I
                         "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/gtk_host.py" $<TARGET_FILE:argand_gtk_host_probe> render
                         -- --layout-cache 1)
                set_tests_properties(gtk_host_render_cache_one PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
            endif()
            find_program(ARGAND_TEST_TMUX tmux)
            if(ARGAND_TEST_TMUX)
                add_test(NAME terminal_profiles_tmux COMMAND "${Python3_EXECUTABLE}"
                         "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/terminal_profile.py"
                         $<TARGET_FILE:argand_terminal_profile> "${ARGAND_TEST_TMUX}")
            endif()
        endif()
    endif()
endif()
if(BUILD_TESTING)
    # The vocabulary test reads every public header of the libraries built.
    set(argand_header_directory "${CMAKE_CURRENT_SOURCE_DIR}/include/argand")
    file(GLOB argand_vocabulary_headers RELATIVE "${argand_header_directory}"
         "${argand_header_directory}/*.h")
    set(argand_vocabulary_skip gpu.h posix_host.h windows_host.h web_host.h gtk_host.h)
    if(NOT TARGET argand_graph)
        list(APPEND argand_vocabulary_skip graph.h scene_graph.h)
    endif()
    if(NOT TARGET argand_spatial)
        list(APPEND argand_vocabulary_skip spatial.h spatial_mesh.h spatial_surface.h model_view.h pins.h camera_rig.h backdrop.h
             layer_raster.h spatial_ribbon.h graph_spatial.h layer_view.h scene_spatial.h window_background_warp.h
             weather.h sky.h stage_background.h)
    endif()
    if(NOT TARGET argand_simulation)
        list(APPEND argand_vocabulary_skip simulation.h simulation_view.h scene_simulation.h)
    endif()
    list(REMOVE_ITEM argand_vocabulary_headers ${argand_vocabulary_skip})
    add_executable(argand_scene_vocabulary tests/consumer/scene_vocabulary.c)
    target_link_libraries(argand_scene_vocabulary PRIVATE Argand::argand)
    foreach(library IN ITEMS graph spatial simulation)
        if(TARGET argand_${library} AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/include/argand/scene_${library}.h)
            target_link_libraries(argand_scene_vocabulary PRIVATE Argand::${library})
            string(TOUPPER ${library} upper)
            target_compile_definitions(argand_scene_vocabulary PRIVATE ARGAND_TEST_${upper})
        endif()
    endforeach()
    add_test(NAME scene_vocabulary COMMAND argand_scene_vocabulary ${argand_vocabulary_headers}
             WORKING_DIRECTORY "${argand_header_directory}")

    # What every stock component tells when the screen is read, against a file for each.
    add_executable(argand_scene_reading tests/consumer/scene_reading.c)
    target_link_libraries(argand_scene_reading PRIVATE Argand::argand)
    foreach(library IN ITEMS graph spatial simulation)
        if(TARGET argand_${library} AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/include/argand/scene_${library}.h)
            target_link_libraries(argand_scene_reading PRIVATE Argand::${library})
            string(TOUPPER ${library} upper)
            target_compile_definitions(argand_scene_reading PRIVATE ARGAND_TEST_${upper})
        endif()
    endforeach()
    add_test(NAME scene_reading COMMAND argand_scene_reading "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/reading")

    # Every public header in one C99 translation unit and one C++11
    # translation unit, warning-free, and no name declared by two headers.
    file(GLOB argand_public_headers CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/include/argand
         ${CMAKE_CURRENT_SOURCE_DIR}/include/argand/*.h)
    set(argand_public_includes "")
    foreach(header IN LISTS argand_public_headers)
        string(APPEND argand_public_includes "#include <argand/${header}>\n")
    endforeach()
    file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/public_headers.c
         CONTENT "${argand_public_includes}int main(void) { return 0; }\n")
    add_executable(argand_public_headers_c ${CMAKE_CURRENT_BINARY_DIR}/public_headers.c)
    set_target_properties(argand_public_headers_c PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    target_include_directories(argand_public_headers_c PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    add_test(NAME public_headers_c COMMAND argand_public_headers_c)
    include(CheckLanguage)
    check_language(CXX)
    if(CMAKE_CXX_COMPILER)
        enable_language(CXX)
        file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/public_headers.cpp
             CONTENT "${argand_public_includes}int main() { return 0; }\n")
        add_executable(argand_public_headers_cpp ${CMAKE_CURRENT_BINARY_DIR}/public_headers.cpp)
        set_target_properties(argand_public_headers_cpp PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON
                              CXX_EXTENSIONS OFF)
        target_include_directories(argand_public_headers_cpp PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
        add_test(NAME public_headers_cpp COMMAND argand_public_headers_cpp)
    endif()
    if(NOT MSVC)
        # A program gets them without the leniency of system headers (cmake/ArgandConfig.cmake.in), so what its own
        # strict flags would refuse is refused here first.
        target_compile_options(argand_public_headers_c PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Werror)
        if(TARGET argand_public_headers_cpp)
            target_compile_options(argand_public_headers_cpp PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror)
        endif()
    endif()
    add_executable(argand_public_names tests/consumer/public_names.c)
    set_target_properties(argand_public_names PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    add_test(NAME public_names COMMAND argand_public_names ${CMAKE_CURRENT_SOURCE_DIR}/include/argand
             ${argand_public_headers})
endif()

if(ARGAND_BUILD_EXAMPLES)
    add_executable(argand_motion examples/motion.c)
    target_link_libraries(argand_motion PRIVATE Argand::argand)
    if(NOT WIN32)           # it asks the disk with statvfs
        add_executable(argand_disk examples/disk.c)
        target_link_libraries(argand_disk PRIVATE Argand::argand)
        if(BUILD_TESTING)
            add_test(NAME disk_example COMMAND argand_disk)
            set_tests_properties(disk_example PROPERTIES PASS_REGULAR_EXPRESSION "^disk  .* of [0-9.]+ GB left")
            add_test(NAME disk_example_refusal COMMAND argand_disk ${CMAKE_CURRENT_SOURCE_DIR}/no-such-directory)
            set_tests_properties(disk_example_refusal PROPERTIES WILL_FAIL TRUE)
        endif()
    endif()
endif()

install(TARGETS argand EXPORT ArgandTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        PATTERN "gpu.h" EXCLUDE
        PATTERN "posix_host.h" EXCLUDE
        PATTERN "web_host.h" EXCLUDE
        PATTERN "gtk_host.h" EXCLUDE
        PATTERN "windows_host.h" EXCLUDE
        PATTERN "graph.h" EXCLUDE
        PATTERN "scene_graph.h" EXCLUDE
        PATTERN "spatial.h" EXCLUDE
        PATTERN "spatial_mesh.h" EXCLUDE
        PATTERN "model_view.h" EXCLUDE
        PATTERN "pins.h" EXCLUDE
        PATTERN "graph_spatial.h" EXCLUDE
        PATTERN "spatial_surface.h" EXCLUDE
        PATTERN "camera_rig.h" EXCLUDE
        PATTERN "backdrop.h" EXCLUDE
        PATTERN "layer_raster.h" EXCLUDE
        PATTERN "spatial_ribbon.h" EXCLUDE
        PATTERN "layer_view.h" EXCLUDE
        PATTERN "scene_spatial.h" EXCLUDE
        PATTERN "window_background_warp.h" EXCLUDE
        PATTERN "weather.h" EXCLUDE
        PATTERN "sky.h" EXCLUDE
        PATTERN "stage_background.h" EXCLUDE
        PATTERN "scene_simulation.h" EXCLUDE
        PATTERN "simulation_view.h" EXCLUDE
        PATTERN "simulation.h" EXCLUDE)
install(EXPORT ArgandTargets NAMESPACE Argand:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Argand)
configure_package_config_file(cmake/ArgandConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/ArgandConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Argand)
# Before 1.0 each minor version is a line of its own; from 1.0 on, a newer minor version takes the place of an older one.
if(PROJECT_VERSION_MAJOR EQUAL 0)
    set(ARGAND_PACKAGE_COMPATIBILITY SameMinorVersion)
else()
    set(ARGAND_PACKAGE_COMPATIBILITY SameMajorVersion)
endif()
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/ArgandConfigVersion.cmake
    VERSION ${PROJECT_VERSION} COMPATIBILITY ${ARGAND_PACKAGE_COMPATIBILITY})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ArgandConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/ArgandConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Argand)
install(FILES LICENSE NOTICE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/argand)
# An installed package's headers win over those of an older Argand that the compiler finds by itself.
if(BUILD_TESTING AND UNIX AND NOT CMAKE_CROSSCOMPILING AND CMAKE_VERSION VERSION_GREATER_EQUAL 3.25)
    add_test(NAME package_headers COMMAND ${CMAKE_COMMAND} -DBUILD=${CMAKE_BINARY_DIR} -DCONFIG=$<CONFIG>
             -DC_COMPILER=${CMAKE_C_COMPILER} -DGENERATOR=${CMAKE_GENERATOR} -DWORK=${CMAKE_CURRENT_BINARY_DIR}/package-headers
             "-DC_FLAGS=${CMAKE_C_FLAGS}" "-DLINKER_FLAGS=${CMAKE_EXE_LINKER_FLAGS}"
             -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/package_headers/run.cmake)
endif()
include(cmake/integer.cmake)
# The component packs (docs/PACKS.md), for any host to register.
install(DIRECTORY packs/ DESTINATION ${CMAKE_INSTALL_DATADIR}/argand/packs FILES_MATCHING PATTERN "*.json")
# The named palettes (docs/areas/assets.md), for any host to decode.
install(DIRECTORY palettes/ DESTINATION ${CMAKE_INSTALL_DATADIR}/argand/palettes FILES_MATCHING PATTERN "*.json")
# The agent skills (skills/README.md), for any agent to load from an installed SDK.
install(DIRECTORY skills/ DESTINATION ${CMAKE_INSTALL_DATADIR}/argand/skills USE_SOURCE_PERMISSIONS)
install(FILES unicode/17.0.0/LICENSE.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/argand
        RENAME Unicode-License.txt)
