cmake_minimum_required(VERSION 3.20)
project(ArgandPromptCatalog LANGUAGES C)

find_package(Argand 0.2 CONFIG REQUIRED)

add_executable(prompt_catalog main.c looks.c)
target_link_libraries(prompt_catalog PRIVATE Argand::argand)
set_target_properties(prompt_catalog PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(prompt_catalog PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(NOT WIN32)
    target_link_libraries(prompt_catalog PRIVATE m)
endif()
