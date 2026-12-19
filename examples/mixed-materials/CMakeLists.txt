cmake_minimum_required(VERSION 3.20)
project(ArgandMixedMaterials LANGUAGES C)

find_package(Argand 0.3 CONFIG REQUIRED COMPONENTS argand spatial)

# The environment is the SDK's wave sky and study starfield, composed as
# camera-sky composes them.
set(SKY ${CMAKE_CURRENT_SOURCE_DIR}/../camera-sky)
add_executable(mixed_materials main.c ${SKY}/sky.c)
target_link_libraries(mixed_materials PRIVATE Argand::spatial)
set_target_properties(mixed_materials PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    # The example's own formulas were authored without fused multiply-add.
    target_compile_options(mixed_materials PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
endif()
