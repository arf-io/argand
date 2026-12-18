cmake_minimum_required(VERSION 3.20)
project(ArgandWidgetSheet LANGUAGES C)

find_package(Argand 0.3 CONFIG REQUIRED)

add_executable(widget_sheet main.c)
target_link_libraries(widget_sheet PRIVATE Argand::argand)
set_target_properties(widget_sheet PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(widget_sheet PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
endif()
