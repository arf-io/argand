cmake_minimum_required(VERSION 3.20)
project(ArgandGtkMirror LANGUAGES C)

# One tree in a terminal and a GTK window at once: Argand::gtk_host beside
# Argand::posix_host. Build against an installed SDK that has the GTK host:
#   cmake -S examples/gtk-mirror -B build-gtk-mirror -DCMAKE_PREFIX_PATH=/path/to/install
find_package(Argand 0.1 CONFIG REQUIRED COMPONENTS argand posix_host gtk_host)
add_executable(gtk-mirror main.c)
target_link_libraries(gtk-mirror PRIVATE Argand::gtk_host Argand::posix_host)
set_target_properties(gtk-mirror PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(gtk-mirror PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
