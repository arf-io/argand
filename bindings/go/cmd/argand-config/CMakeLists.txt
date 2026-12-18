cmake_minimum_required(VERSION 3.20)
project(ArgandGoSDK LANGUAGES C)

find_package(Argand 0.3 CONFIG REQUIRED COMPONENTS argand ${ARGAND_GO_COMPONENTS}
             PATHS "${ARGAND_SDK_PREFIX}" NO_DEFAULT_PATH)

get_target_property(includes Argand::argand INTERFACE_INCLUDE_DIRECTORIES)
string(REPLACE ";" "\n" includes "${includes}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/includes.txt" CONTENT "${includes}\n")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/target-system.txt"
     CONTENT "${CMAKE_SYSTEM_NAME}\n")

set(archives "")
foreach(component IN ITEMS posix_host windows_host gpu graph simulation spatial argand)
    if(component STREQUAL "argand" OR component IN_LIST ARGAND_GO_COMPONENTS)
        string(APPEND archives "$<TARGET_FILE:Argand::${component}>\n")
    endif()
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/archives.txt" CONTENT "${archives}")

# What the archives were built with that a link must repeat: the sanitizer
# runtime of an instrumented SDK, for one.
get_target_property(link_options Argand::argand INTERFACE_LINK_OPTIONS)
if(NOT link_options)
    set(link_options "")
endif()
string(REPLACE ";" "\n" link_options "${link_options}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/link-options.txt" CONTENT "${link_options}\n")
