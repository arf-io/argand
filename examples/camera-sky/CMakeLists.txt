cmake_minimum_required(VERSION 3.20)
project(ArgandCameraSky LANGUAGES C)

find_package(Argand 0.1 CONFIG REQUIRED COMPONENTS spatial)

add_executable(camera_sky main.c poses.c sky.c source/look_math.c)
target_link_libraries(camera_sky PRIVATE Argand::spatial)
set_target_properties(camera_sky PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    # The camera math was authored without fused multiply-add.
    target_compile_options(camera_sky PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
endif()
