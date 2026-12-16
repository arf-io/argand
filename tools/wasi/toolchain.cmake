# CMake toolchain for wasm32-wasi using zig (https://ziglang.org) as the C
# compiler, archiver and libc. Any WASI toolchain file works in its place.
#
#   cmake -S . -B build-wasi -DCMAKE_TOOLCHAIN_FILE=tools/wasi/toolchain.cmake \
#         -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DARGAND_BUILD_EXAMPLES=OFF
set(CMAKE_SYSTEM_NAME WASI)
set(CMAKE_SYSTEM_PROCESSOR wasm32)
set(CMAKE_C_COMPILER "${CMAKE_CURRENT_LIST_DIR}/zig-cc")
set(CMAKE_AR "${CMAKE_CURRENT_LIST_DIR}/zig-ar")
set(CMAKE_RANLIB "${CMAKE_CURRENT_LIST_DIR}/zig-ranlib")
set(CMAKE_C_COMPILER_WORKS TRUE)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
