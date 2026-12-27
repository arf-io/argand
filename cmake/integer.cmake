# The integer core (src/integer, docs/areas/integer.md): its tables are written
# by a generator that runs on the build machine. A static library of its own,
# not part of libargand and not installed.
if(NOT CMAKE_CROSSCOMPILING AND NOT MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    add_executable(argand_integer_gentab src/integer/gentab.c)
    if(NOT WIN32)
        target_link_libraries(argand_integer_gentab PRIVATE m)
    endif()
    set(argand_integer_tables "${CMAKE_CURRENT_BINARY_DIR}/integer/argand_integer_tables.h")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/integer")
    add_custom_command(OUTPUT "${argand_integer_tables}"
        COMMAND argand_integer_gentab > "${argand_integer_tables}"
        DEPENDS argand_integer_gentab VERBATIM)
    add_library(argand_integer STATIC src/integer/color.c src/integer/sky.c src/integer/text.c "${argand_integer_tables}")
    target_include_directories(argand_integer PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/integer"
                               PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/integer")
    target_compile_options(argand_integer PRIVATE -Wall -Wextra -Wpedantic -Werror)
    if(ARGAND_SANITIZE)
        target_compile_options(argand_integer PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
        # A report must fail the test, not only print.
        target_compile_options(argand_integer PRIVATE -fno-sanitize-recover=all)
        target_link_options(argand_integer PUBLIC -fsanitize=address,undefined)
    endif()
    if(BUILD_TESTING)
        add_executable(argand_integer_hostile tests/consumer/integer_hostile.c)
        target_link_libraries(argand_integer_hostile PRIVATE argand_integer)
        add_test(NAME integer_hostile COMMAND argand_integer_hostile)
        # The cost of a frame: the core again, optimised in any build type.
        add_executable(argand_integer_cost tests/consumer/integer_cost.c src/integer/color.c src/integer/sky.c
                       src/integer/text.c "${argand_integer_tables}")
        target_include_directories(argand_integer_cost PRIVATE src/integer "${CMAKE_CURRENT_BINARY_DIR}/integer")
        target_compile_options(argand_integer_cost PRIVATE -O2)
        add_dependencies(argand_integer_cost argand_integer)
        add_test(NAME integer_cost COMMAND argand_integer_cost)
        # No floating point, no unnamed symbols and a bounded stack, with the
        # kernel's flags and as PE objects (tools/integer_check.py).
        find_package(Python3 COMPONENTS Interpreter)
        if(Python3_FOUND AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
            add_test(NAME integer_check COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/tools/integer_check.py"
                     --source "${CMAKE_CURRENT_SOURCE_DIR}/src/integer" --tables "${CMAKE_CURRENT_BINARY_DIR}/integer")
            set_tests_properties(integer_check PROPERTIES SKIP_RETURN_CODE 77)
        endif()
    endif()
    if(BUILD_TESTING AND TARGET Argand::spatial)
        add_executable(argand_integer_compare tests/consumer/integer_compare.c)
        target_link_libraries(argand_integer_compare PRIVATE argand_integer Argand::spatial)
        add_test(NAME integer_compare COMMAND argand_integer_compare)
        add_executable(argand_integer_text_compare tests/consumer/integer_text_compare.c)
        target_link_libraries(argand_integer_text_compare PRIVATE argand_integer Argand::spatial)
        add_test(NAME integer_text_compare COMMAND argand_integer_text_compare)
        # The generator again as a test, so that a coverage run counts it.
        add_test(NAME integer_tables COMMAND argand_integer_gentab)
    endif()
endif()
