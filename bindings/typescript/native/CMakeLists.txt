cmake_minimum_required(VERSION 3.20)
project(ArgandWasmBinding LANGUAGES C)

find_package(Argand 0.4 CONFIG REQUIRED COMPONENTS argand OPTIONAL_COMPONENTS graph spatial simulation
             PATHS "${ARGAND_SDK_PREFIX}" NO_DEFAULT_PATH)

add_executable(argand_wasm bridge.c raw.c)
target_link_libraries(argand_wasm PRIVATE Argand::argand)
foreach(module IN ITEMS graph spatial simulation)
    if(TARGET Argand::${module})
        target_link_libraries(argand_wasm PRIVATE Argand::${module})
        target_compile_definitions(argand_wasm PRIVATE "ARGAND_WASM_${module}" "ARGAND_BINDING_${module}")
    endif()
endforeach()
target_link_options(argand_wasm PRIVATE -mexec-model=reactor -Wl,--export-memory)
set_target_properties(argand_wasm PROPERTIES OUTPUT_NAME "argand" SUFFIX ".wasm"
                       RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_BINARY_DIR}/product"
                       C_STANDARD 99 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
