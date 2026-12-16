cmake_minimum_required(VERSION 3.20)
project(ArgandTextTransitions LANGUAGES C)

find_package(Argand 0.1 CONFIG REQUIRED)

add_executable(text_transitions main.c transitions.c)
target_link_libraries(text_transitions PRIVATE Argand::argand)
set_target_properties(text_transitions PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(text_transitions PRIVATE -Wall -Wextra -Wpedantic)
endif()
