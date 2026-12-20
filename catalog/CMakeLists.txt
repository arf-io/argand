cmake_minimum_required(VERSION 3.20)
project(ArgandCatalog LANGUAGES C)

# The catalog command vocabulary over ArgandScene, and its runner.
#
#   cmake -S catalog -B build-catalog -DCMAKE_PREFIX_PATH=<install> && cmake --build build-catalog
#
# Not part of the SDK: a consumer of the installed SDK, like the examples.
# The art stays where it is: examples/scene-json's runner CMakeLists names
# one source family per runner build (families define the same helper
# names), and each family is compiled here from those lists, together with
# this vocabulary's glue for that family (vocabulary/glue/<family>.c), with
# a generated header renaming the family's external symbols, so every
# family links into the one runner. gallery/wasm does the same for the
# module.
find_package(Argand 0.4 CONFIG REQUIRED COMPONENTS spatial graph)
find_package(Argand 0.4 CONFIG OPTIONAL_COMPONENTS simulation)

get_filename_component(REPO "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(RUNNER_DIR "${REPO}/examples/scene-json")
add_subdirectory("${RUNNER_DIR}" scene-json EXCLUDE_FROM_ALL)
set(libraries Argand::argand Argand::spatial Argand::graph)
if(TARGET Argand::simulation)
    list(APPEND libraries Argand::simulation)
endif()
if(NOT CMAKE_NM)
    find_program(CMAKE_NM nm REQUIRED)
endif()

# Glue files beyond <family>.c, one per line: CATALOG_GLUE_<family>.
list(APPEND CATALOG_GLUE_core text.c)
list(APPEND CATALOG_GLUE_core assets.c)
list(APPEND CATALOG_GLUE_core prompt.c)
list(APPEND CATALOG_GLUE_core stage.c)
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/families.cmake")
catalog_families("${RUNNER_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/vocabulary/glue" "${libraries}" FAMILY_OBJECTS FAMILY_DEFINES)

file(GLOB VOCABULARY_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/vocabulary/*.c")
add_executable(catalog_run runner.c ${VOCABULARY_SOURCES} "${RUNNER_DIR}/streams/common.c" ${FAMILY_OBJECTS})
target_compile_definitions(catalog_run PRIVATE ${FAMILY_DEFINES})
target_include_directories(catalog_run PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/vocabulary" "${RUNNER_DIR}/streams")
target_link_libraries(catalog_run PRIVATE ${libraries})
set_target_properties(catalog_run PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(catalog_run PRIVATE -ffp-contract=off -Wall -Wextra -Wpedantic)
endif()

# ctest --test-dir <build-catalog>
enable_testing()
find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME catalog_reset COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/reset.py $<TARGET_FILE:catalog_run>)
    add_test(NAME catalog_objects COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/objects.py $<TARGET_FILE:catalog_run>)
endif()

# The flight's translation and rules. Its program is part of the default build, so the
# test above and this one both run from one build of the catalog.
add_executable(catalog_flight_test tests/flight.c ${VOCABULARY_SOURCES} "${RUNNER_DIR}/streams/common.c" ${FAMILY_OBJECTS})
target_compile_definitions(catalog_flight_test PRIVATE ${FAMILY_DEFINES})
target_include_directories(catalog_flight_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/vocabulary" "${RUNNER_DIR}/streams")
target_link_libraries(catalog_flight_test PRIVATE ${libraries})
set_target_properties(catalog_flight_test PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(catalog_flight_test PRIVATE -ffp-contract=off -Wall -Wextra -Wpedantic)
endif()
add_test(NAME catalog_flight COMMAND catalog_flight_test)
