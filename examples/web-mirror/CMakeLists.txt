cmake_minimum_required(VERSION 3.20)
project(ArgandWebMirror LANGUAGES C)

# One tree in a terminal and a browser at once: Argand::web_host beside
# Argand::posix_host. Build against an installed SDK:
#   cmake -S examples/web-mirror -B build-web-mirror -DCMAKE_PREFIX_PATH=/path/to/install
find_package(Argand 0.2 CONFIG REQUIRED COMPONENTS argand posix_host web_host)
add_executable(web-mirror main.c)
target_link_libraries(web-mirror PRIVATE Argand::web_host Argand::posix_host)
set_target_properties(web-mirror PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(web-mirror PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
