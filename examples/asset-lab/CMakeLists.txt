cmake_minimum_required(VERSION 3.20)
project(ArgandAssetLab LANGUAGES C)

find_package(Argand 0.1 CONFIG REQUIRED)

add_executable(asset_lab main.c fonts.c)
target_link_libraries(asset_lab PRIVATE Argand::argand)
set_target_properties(asset_lab PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    # Contraction off keeps any floating step rounding the same everywhere.
    target_compile_options(asset_lab PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off -fno-fast-math)
endif()
