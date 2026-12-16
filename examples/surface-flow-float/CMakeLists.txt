cmake_minimum_required(VERSION 3.20)
project(ArgandSurfaceFlowFloat LANGUAGES C)

find_package(Argand 0.1 CONFIG REQUIRED COMPONENTS argand spatial simulation)

add_executable(surface_flow_float main.c surfaces.c weather.c color.c chrome.c)
target_link_libraries(surface_flow_float PRIVATE Argand::simulation Argand::spatial Argand::argand)
set_target_properties(surface_flow_float PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(surface_flow_float PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
endif()
