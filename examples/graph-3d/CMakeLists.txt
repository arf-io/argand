cmake_minimum_required(VERSION 3.20)
project(ArgandGraph3d LANGUAGES C)

find_package(Argand 0.2 CONFIG REQUIRED COMPONENTS argand spatial)

add_executable(graph_3d main.c graph3d_art.c)
target_link_libraries(graph_3d PRIVATE Argand::spatial)
set_target_properties(graph_3d PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(graph_3d PRIVATE -Wall -Wextra -Wpedantic)
endif()
