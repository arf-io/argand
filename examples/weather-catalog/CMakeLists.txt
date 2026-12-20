cmake_minimum_required(VERSION 3.20)
project(ArgandWeatherCatalog LANGUAGES C)

find_package(Argand 0.4 CONFIG REQUIRED COMPONENTS argand spatial)

add_executable(weather_catalog main.c scene.c environment.c chrome.c electrical.c atlas.c source/look_math.c)
target_link_libraries(weather_catalog PRIVATE Argand::spatial)
set_target_properties(weather_catalog PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(weather_catalog PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
endif()
