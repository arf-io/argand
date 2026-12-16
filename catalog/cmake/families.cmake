# catalog_families(<runner dir> <glue dir> <libraries> <objects var> <defines var>)
#
# For each runner build examples/scene-json defines (an executable with a
# SCENE_JSON_<NAME> definition), compile its sources except the runner's own
# main.c and common.c, plus <glue dir>/<name>.c when present, as one object
# library whose external symbols are renamed under catalog_<name>_ (names
# beginning catalog_register_ and register_..._stream stay public), and
# each file named in CATALOG_GLUE_<name>.
function(catalog_families runner_dir glue_dir libraries objects_var defines_var)
    get_property(runners DIRECTORY "${runner_dir}" PROPERTY BUILDSYSTEM_TARGETS)
    set(objects)
    set(defines)
    foreach(runner IN LISTS runners)
        get_target_property(type ${runner} TYPE)
        get_target_property(definitions ${runner} COMPILE_DEFINITIONS)
        list(FILTER definitions INCLUDE REGEX "^SCENE_JSON_[A-Z0-9_]+$")
        if(NOT type STREQUAL "EXECUTABLE" OR NOT definitions)
            continue()
        endif()
        list(GET definitions 0 define)
        string(REGEX REPLACE "^SCENE_JSON_" "" family "${define}")
        string(TOLOWER "${family}" family)
        get_target_property(sources ${runner} SOURCES)
        get_target_property(includes ${runner} INCLUDE_DIRECTORIES)
        set(family_sources)
        foreach(source IN LISTS sources)
            get_filename_component(path "${source}" ABSOLUTE BASE_DIR "${runner_dir}")
            if(NOT path STREQUAL "${runner_dir}/main.c" AND NOT path STREQUAL "${runner_dir}/streams/common.c")
                list(APPEND family_sources "${path}")
            endif()
        endforeach()
        if(EXISTS "${glue_dir}/${family}.c")
            list(APPEND family_sources "${glue_dir}/${family}.c")
        endif()
        # More glue files of the family: CATALOG_GLUE_<family> (catalog/CMakeLists.txt).
        foreach(extra IN LISTS CATALOG_GLUE_${family})
            list(APPEND family_sources "${glue_dir}/${extra}")
        endforeach()
        foreach(stage probe family)
            add_library(catalog_${stage}_${family} OBJECT ${family_sources})
            target_include_directories(catalog_${stage}_${family} PRIVATE ${includes} "${glue_dir}/.." "${runner_dir}/streams")
            target_link_libraries(catalog_${stage}_${family} PRIVATE ${libraries})
            target_compile_definitions(catalog_${stage}_${family} PRIVATE ${define})
            set_target_properties(catalog_${stage}_${family} PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
            target_compile_options(catalog_${stage}_${family} PRIVATE -ffp-contract=off -fno-fast-math -Wno-unused-function)
        endforeach()
        set(header "${CMAKE_CURRENT_BINARY_DIR}/prefix_${family}.h")
        add_custom_command(OUTPUT "${header}"
            COMMAND "${CMAKE_COMMAND}" -DNM=${CMAKE_NM} -DPREFIX=catalog_${family}_
                    "-DKEEP=^(catalog_register_[a-z0-9_]+|register_[a-z0-9_]+_stream)$" -DOUT=${header}
                    "-DOBJECTS=$<JOIN:$<TARGET_OBJECTS:catalog_probe_${family}>,|>" -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/prefix.cmake"
            DEPENDS catalog_probe_${family} $<TARGET_OBJECTS:catalog_probe_${family}> "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/prefix.cmake"
            COMMAND_EXPAND_LISTS VERBATIM)
        add_custom_target(catalog_prefix_${family} DEPENDS "${header}")
        add_dependencies(catalog_family_${family} catalog_prefix_${family})
        target_compile_options(catalog_family_${family} PRIVATE "SHELL:-include \"${header}\"")
        list(APPEND objects $<TARGET_OBJECTS:catalog_family_${family}>)
        list(APPEND defines ${define})
    endforeach()
    if(NOT defines)
        message(FATAL_ERROR "${runner_dir} defines no runner builds")
    endif()
    set(${objects_var} ${objects} PARENT_SCOPE)
    set(${defines_var} ${defines} PARENT_SCOPE)
endfunction()
