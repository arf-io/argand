cmake_minimum_required(VERSION 3.20)
project(ArgandTerminalGallery LANGUAGES C)

# The terminal Gallery: the Gallery's manifest browsed in a real terminal
# through the SDK's POSIX host.
#
#   cmake -S gallery/native -B build-terminal -DCMAKE_PREFIX_PATH=<install> && cmake --build build-terminal
#
# A consumer of the installed SDK, like the examples. Entries play in the
# scene-json runner's vocabulary (every stream family and the stock widget
# looks) or, for catalog command documents, in the catalog vocabulary;
# the families are compiled with catalog/cmake/families.cmake, which keeps
# their shared helper names apart, as catalog_run and the WASM module do.
find_package(Argand 0.4 CONFIG REQUIRED COMPONENTS spatial graph simulation posix_host)

get_filename_component(REPO "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(RUNNER_DIR "${REPO}/examples/scene-json")
add_subdirectory("${RUNNER_DIR}" scene-json EXCLUDE_FROM_ALL)
set(libraries Argand::argand Argand::spatial Argand::graph Argand::simulation)
if(NOT CMAKE_NM)
    find_program(CMAKE_NM nm REQUIRED)
endif()

include("${REPO}/catalog/cmake/families.cmake")
# Additional core vocabulary sources, as in the standalone catalog runner.
list(APPEND CATALOG_GLUE_core text.c assets.c prompt.c stage.c)
catalog_families("${RUNNER_DIR}" "${REPO}/catalog/vocabulary/glue" "${libraries}" FAMILY_OBJECTS FAMILY_DEFINES)

file(GLOB VOCABULARY_SOURCES CONFIGURE_DEPENDS "${REPO}/catalog/vocabulary/*.c")
add_executable(argand-gallery main.c player.c ${VOCABULARY_SOURCES} "${RUNNER_DIR}/streams/common.c" ${FAMILY_OBJECTS})
target_compile_definitions(argand-gallery PRIVATE ${FAMILY_DEFINES} "GALLERY_ROOT=\"${REPO}\"")
target_include_directories(argand-gallery PRIVATE "${REPO}/catalog/vocabulary" "${RUNNER_DIR}/streams")
target_link_libraries(argand-gallery PRIVATE ${libraries} Argand::posix_host)
set_target_properties(argand-gallery PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(argand-gallery PRIVATE -ffp-contract=off -fno-fast-math -Wall -Wextra -Wpedantic)
    # player.c compiles the runner's main.c for its callbacks and dump rule;
    # the runner's other helpers stay unused there.
    set_source_files_properties(player.c PROPERTIES COMPILE_OPTIONS "-Wno-unused-function")
endif()
