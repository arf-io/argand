cmake_minimum_required(VERSION 3.20)
project(ArgandDrawCells LANGUAGES C)

# cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/argand-install
find_package(Argand 0.2 CONFIG REQUIRED COMPONENTS argand)

add_executable(draw_cells draw_cells.c)
target_link_libraries(draw_cells PRIVATE Argand::argand)
set_target_properties(draw_cells PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(draw_cells PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
