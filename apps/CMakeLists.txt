cmake_minimum_required(VERSION 3.20)
project(ArgandApps LANGUAGES C)

# Argand Stage and the Gallery: two applications built on the installed SDK.
#   cmake -S apps -B build-apps -DCMAKE_PREFIX_PATH=/path/to/argand-install
#
# The same sources build for a web page: configure with a wasm32-wasi
# toolchain and a wasm32-wasi install of the SDK, and each application
# becomes NAME.wasm with the page as its host (kit/kit_web.c, site/).
#   cmake -S apps -B build-site/apps -DCMAKE_TOOLCHAIN_FILE=tools/wasi/toolchain.cmake \
#         -DCMAKE_PREFIX_PATH=build-gallery/install-wasi -DCMAKE_BUILD_TYPE=Release
find_package(Argand 0.6 CONFIG REQUIRED COMPONENTS graph spatial simulation)
set(ARGAND_KIT_WEB_PAGE OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "WASI")
    set(ARGAND_KIT_WEB_PAGE ON)
elseif(NOT TARGET Argand::posix_host)
    message(FATAL_ERROR "The Argand apps need the installed POSIX host")
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

function(argand_app_target name)
    # POSIX 2008 with the XSI functions (realpath): glibc does not declare
    # them under _POSIX_C_SOURCE alone, and clang refuses the implicit call.
    target_compile_definitions(${name} PRIVATE _XOPEN_SOURCE=700 _DARWIN_C_SOURCE)
    if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        # The applications cut display text to its field with snprintf on
        # purpose; GCC reports every such call.
        target_compile_options(${name} PRIVATE -Wno-format-truncation)
    endif()
endfunction()

# An application: a terminal program, or a module for a page.
function(argand_app_program name)
    argand_app_target(${name})
    if(ARGAND_KIT_WEB_PAGE)
        set_target_properties(${name} PROPERTIES SUFFIX .wasm)
        target_link_options(${name} PRIVATE -Wl,-z,stack-size=2097152 -Wl,--initial-memory=67108864 -Wl,--strip-debug)
    endif()
endfunction()

# The kit: kit/CMakeLists.txt (it also builds and installs on its own).
add_subdirectory(kit)

# What a program carries with it: a document, a source file or a font as SYMBOL, a C string, and SYMBOL_bytes.
function(argand_embed target symbol file)
    get_filename_component(path "${file}" ABSOLUTE)
    file(READ "${path}" hex HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "(char)0x\\1," bytes "${hex}")
    set(generated "${CMAKE_CURRENT_BINARY_DIR}/embed/${symbol}.c")
    string(LENGTH "${hex}" digits)
    math(EXPR count "${digits} / 2")
    file(WRITE "${generated}" "extern const unsigned long ${symbol}_bytes;\nconst unsigned long ${symbol}_bytes = ${count};\nconst char ${symbol}[] = {${bytes}0};\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
    target_sources(${target} PRIVATE "${generated}")
endfunction()

# Scripted sessions against the terminal build: ctest --test-dir build-apps
if(NOT ARGAND_KIT_WEB_PAGE)
    enable_testing()
    find_package(Python3 COMPONENTS Interpreter)
endif()

add_subdirectory(gallery)
add_subdirectory(studio)
add_subdirectory(front)

# The kit flattens a translucent color as the presenter does, in a frame dump
# (kit_flatten) and in the page's cells (kit/test/flatten_web.mjs on the wasm).
add_executable(argand_kit_flatten_test kit/test/flatten_app.c)
target_link_libraries(argand_kit_flatten_test PRIVATE argand_kit)
argand_app_program(argand_kit_flatten_test)
if(Python3_Interpreter_FOUND AND NOT ARGAND_KIT_WEB_PAGE)
    add_test(NAME kit_flatten COMMAND Python3::Interpreter -I ${CMAKE_CURRENT_SOURCE_DIR}/kit/test/flatten.py $<TARGET_FILE:argand_kit_flatten_test>)
endif()

# The programs' own words can be read in every palette, and a document still gets the palette as it is.
if(NOT ARGAND_KIT_WEB_PAGE)
    add_executable(argand_kit_colors_test kit/test/colors.c)
    target_link_libraries(argand_kit_colors_test PRIVATE argand_kit)
    argand_app_target(argand_kit_colors_test)
    add_test(NAME kit_colors COMMAND argand_kit_colors_test)
endif()

# A person's files are kept under the SDK's name, and what was kept under its earlier one is found.
if(NOT ARGAND_KIT_WEB_PAGE)
    add_executable(argand_kit_files_test kit/test/files.c)
    target_link_libraries(argand_kit_files_test PRIVATE argand_kit)
    argand_app_target(argand_kit_files_test)
    add_test(NAME kit_files COMMAND argand_kit_files_test ${CMAKE_CURRENT_BINARY_DIR})
    add_executable(argand_kit_keyboard_test kit/test/keyboard.c)
    target_link_libraries(argand_kit_keyboard_test PRIVATE argand_kit)
    argand_app_target(argand_kit_keyboard_test)
    add_test(NAME kit_keyboard COMMAND argand_kit_keyboard_test ${CMAKE_CURRENT_BINARY_DIR})
endif()

# The run session's own checks with a probe application: on a
# pseudoterminal (kit_run), and in a window under a display server the test
# starts itself (kit_window: builds with the window harness; it reports
# itself skipped where there is no Xvfb or no XTest library).
if(NOT ARGAND_KIT_WEB_PAGE)
    add_executable(kit-probe kit/test/kit_probe.c)
    target_link_libraries(kit-probe PRIVATE argand_kit)
    argand_app_target(kit-probe)
    if(Python3_Interpreter_FOUND)
        add_test(NAME kit_run COMMAND Python3::Interpreter -I ${CMAKE_CURRENT_SOURCE_DIR}/kit/test/test_run.py $<TARGET_FILE:kit-probe>)
        set_tests_properties(kit_run PROPERTIES TIMEOUT 300)
        if(ARGAND_KIT_HAVE_GTK)
            add_test(NAME kit_window
                     COMMAND Python3::Interpreter -I ${CMAKE_CURRENT_SOURCE_DIR}/kit/test/window.py
                             $<TARGET_FILE:kit-probe> $<TARGET_FILE:argand-gallery>)
            set_tests_properties(kit_window PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
        endif()
    endif()
endif()

# Pictures come evenly, whatever each one takes.
if(NOT ARGAND_KIT_WEB_PAGE)
    add_executable(argand_kit_pace_test kit/test/pace.c)
    target_link_libraries(argand_kit_pace_test PRIVATE argand_kit)
    argand_app_target(argand_kit_pace_test)
    add_test(NAME kit_pace COMMAND argand_kit_pace_test)
endif()

# A scene of which one node was painted is not counted as kept.
if(NOT ARGAND_KIT_WEB_PAGE)
    add_executable(argand_kit_kept_test kit/test/kept.c)
    target_link_libraries(argand_kit_kept_test PRIVATE argand_kit)
    argand_app_target(argand_kit_kept_test)
    add_test(NAME kit_kept COMMAND argand_kit_kept_test)
endif()

# What keys a program hears, with releases and without.
if(NOT ARGAND_KIT_WEB_PAGE)
    add_executable(argand_kit_keys_test kit/test/keys.c)
    target_link_libraries(argand_kit_keys_test PRIVATE argand_kit)
    argand_app_target(argand_kit_keys_test)
    add_test(NAME kit_keys COMMAND argand_kit_keys_test ${CMAKE_CURRENT_BINARY_DIR})
    add_executable(argand_kit_fingers_test kit/test/fingers.c)
    target_link_libraries(argand_kit_fingers_test PRIVATE argand_kit)
    argand_app_target(argand_kit_fingers_test)
    add_test(NAME kit_fingers COMMAND argand_kit_fingers_test ${CMAKE_CURRENT_BINARY_DIR})
endif()

# Every node a program changes is named when it invalidates: the frame it shows
# is the one painting every node gives (kit_whole).
if(NOT ARGAND_KIT_WEB_PAGE)
    add_executable(argand_kit_whole_test kit/test/whole_app.c)
    target_link_libraries(argand_kit_whole_test PRIVATE argand_kit)
    argand_app_target(argand_kit_whole_test)
    if(Python3_Interpreter_FOUND)
        add_test(NAME kit_whole
                 COMMAND Python3::Interpreter -I ${CMAKE_CURRENT_SOURCE_DIR}/kit/test/whole.py
                         $<TARGET_FILE:argand_kit_whole_test> $<TARGET_FILE:argand-front> $<TARGET_FILE:argand-gallery>
                         $<TARGET_FILE:argand-stage> $<TARGET_FILE:argand-play>)
        set_tests_properties(kit_whole PROPERTIES TIMEOUT 600)
    endif()
endif()

# --serve and --web-only with the real applications (loopback TCP only).
if(NOT ARGAND_KIT_WEB_PAGE AND Python3_Interpreter_FOUND AND TARGET Argand::web_host)
    # argand_kit_test is the kit with test seams (kit/CMakeLists.txt).
    add_executable(argand_kit_serve_test kit/test/serve_app.c)
    target_link_libraries(argand_kit_serve_test PRIVATE argand_kit_test)
    argand_app_target(argand_kit_serve_test)
    add_test(NAME kit_serve
             COMMAND Python3::Interpreter -I ${CMAKE_CURRENT_SOURCE_DIR}/kit/test/serve.py
                     $<TARGET_FILE:argand-gallery> $<TARGET_FILE:argand-stage> $<TARGET_FILE:argand_kit_serve_test>)
    set_tests_properties(kit_serve PROPERTIES TIMEOUT 300)
endif()
