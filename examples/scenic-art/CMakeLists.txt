cmake_minimum_required(VERSION 3.20)
project(ArgandScenicArt LANGUAGES C)

find_package(Argand 0.3 CONFIG REQUIRED)

add_executable(scenic_art main.c sdk_raster.c source/scenic_art.c source/scenic_source_raster.c)
target_link_libraries(scenic_art PRIVATE Argand::spatial)
target_compile_definitions(scenic_art PRIVATE _POSIX_C_SOURCE=200809L)
set_target_properties(scenic_art PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(scenic_art PRIVATE -Wall -Wextra -Wpedantic)
endif()
