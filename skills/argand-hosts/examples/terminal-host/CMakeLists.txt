cmake_minimum_required(VERSION 3.20)
project(ArgandTerminalHost LANGUAGES C)

# cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/argand-install
find_package(Argand 0.1 CONFIG REQUIRED COMPONENTS posix_host)

add_executable(terminal_host host.c)
target_link_libraries(terminal_host PRIVATE Argand::posix_host)
set_target_properties(terminal_host PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
# clock_gettime and poll are POSIX, not C99.
target_compile_definitions(terminal_host PRIVATE _POSIX_C_SOURCE=200809L _DARWIN_C_SOURCE)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(terminal_host PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
