# A program that finds the installed package gets the package's headers, also where the compiler searches a folder with
# an older Argand by itself. On a Mac that folder is /usr/local/include, which its cc puts into CPATH; here CPATH names
# one made for this test. Every header in it is an #error.
#
#   cmake -DBUILD=<build folder> -DCONFIG=<configuration> -DC_COMPILER=<cc> -DGENERATOR=<name> -DWORK=<folder>
#         [-DC_FLAGS=<flags>] [-DLINKER_FLAGS=<flags>] -P run.cmake
#
# The flags are those of the SDK's own build: a library that counts what is covered, or is watched by a sanitizer, links
# only into a program that is made the same way.
cmake_minimum_required(VERSION 3.25)

file(REMOVE_RECURSE "${WORK}")
set(command "${CMAKE_COMMAND}" --install "${BUILD}" --prefix "${WORK}/install")
if(CONFIG)
    list(APPEND command --config "${CONFIG}")
endif()
execute_process(COMMAND ${command} OUTPUT_QUIET ERROR_VARIABLE problem RESULT_VARIABLE status)
if(status)
    message(FATAL_ERROR "The SDK does not install: ${problem}")
endif()
file(GLOB_RECURSE headers RELATIVE "${WORK}/install/include" "${WORK}/install/include/*.h")
list(LENGTH headers count)
foreach(header IN LISTS headers)
    file(WRITE "${WORK}/old/${header}" "#error \"an older Argand's ${header}\"\n")
endforeach()
set(ENV{CPATH} "${WORK}/old")

function(build name)
    execute_process(COMMAND "${CMAKE_COMMAND}" -S "${CMAKE_CURRENT_LIST_DIR}" -B "${WORK}/${name}" -G "${GENERATOR}"
        "-DCMAKE_PREFIX_PATH=${WORK}/install" "-DCMAKE_C_COMPILER=${C_COMPILER}" "-DCMAKE_BUILD_TYPE=${CONFIG}"
        "-DCMAKE_C_FLAGS=${C_FLAGS}" "-DCMAKE_EXE_LINKER_FLAGS=${LINKER_FLAGS}" ${ARGN}
        OUTPUT_VARIABLE output ERROR_VARIABLE output RESULT_VARIABLE status)
    if(status)
        message(FATAL_ERROR "The ${name} program does not configure: ${output}")
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" --build "${WORK}/${name}" --config "${CONFIG}"
        OUTPUT_VARIABLE output ERROR_VARIABLE output RESULT_VARIABLE status)
    set(output "${output}" PARENT_SCOPE)
    set(status "${status}" PARENT_SCOPE)
endfunction()

build(own)
if(status)
    message(FATAL_ERROR "A program does not build beside an older Argand: ${output}")
endif()
find_program(program package_headers PATHS "${WORK}/own" "${WORK}/own/${CONFIG}" NO_DEFAULT_PATH REQUIRED)
execute_process(COMMAND "${program}" RESULT_VARIABLE status)
if(status)
    message(FATAL_ERROR "The program beside an older Argand ends with ${status}")
endif()

# The same program with the headers as a package's usually are. It has to fail, or this test shows nothing.
build(usual -DOLD_HEADERS_FIRST=ON)
if(NOT status OR NOT output MATCHES "an older Argand's argand/")
    message(FATAL_ERROR "The older headers were not in the way (${status}): ${output}")
endif()
message(STATUS "${count} older headers in the way, and the package's own were taken")
