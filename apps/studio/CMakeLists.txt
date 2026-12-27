add_executable(argand-stage main.c studio.c catalog.c stage.c form.c layers.c pieces.c library.c timeline.c codegen.c project.c vocab.c sj.c resources.c colors.c relations.c packs.c board.c examples.c fonts.c import.c save.c escape.c slider.c typing.c words.c grids.c colorpicker.c)
target_link_libraries(argand-stage PRIVATE argand_kit argand_exhibits Argand::graph Argand::simulation)
argand_app_program(argand-stage)
if(ARGAND_KIT_WEB_PAGE)
    target_compile_definitions(argand-stage PRIVATE ARGAND_KIT_WEB_PAGE)
else()
    target_sources(argand-stage PRIVATE submission.c)
endif()
# The one-header runtime that C exports carry with them.
argand_embed(argand-stage embedded_argand_app_h ${CMAKE_CURRENT_SOURCE_DIR}/../players/c/argand_app.h)
# Its twins for the Rust, Go, Python and TypeScript exports.
argand_embed(argand-stage embedded_argand_app_rs ${CMAKE_CURRENT_SOURCE_DIR}/export/rust/argand_app.rs)
argand_embed(argand-stage embedded_argand_app_go ${CMAKE_CURRENT_SOURCE_DIR}/export/go/argand_app.go)
argand_embed(argand-stage embedded_argand_app_py ${CMAKE_CURRENT_SOURCE_DIR}/export/python/argand_app.py)
argand_embed(argand-stage embedded_argand_app_ts ${CMAKE_CURRENT_SOURCE_DIR}/export/typescript/argand_app.ts)
argand_embed(argand-stage embedded_starters_json ${CMAKE_CURRENT_SOURCE_DIR}/starters.json)
# The names (only) of the tdfiglet collection's font files, for Argand Stage's searchable list.
argand_embed(argand-stage embedded_tdfiglet_fonts ${CMAKE_CURRENT_SOURCE_DIR}/tdfiglet-fonts.txt)
argand_embed(argand-stage embedded_samples_json ${CMAKE_CURRENT_SOURCE_DIR}/samples.json)
# The shelf's list of what ships, by what things are (catalog.c).
argand_embed(argand-stage embedded_components_list ${CMAKE_CURRENT_SOURCE_DIR}/../../packs/components.json)
# The component packs that ship with the SDK (docs/PACKS.md).
# The list is every file of packs/ that says it is a pack (its index of components is not one): these first, then the
# others by name.
set(packs ${CMAKE_CURRENT_SOURCE_DIR}/../../packs)
file(GLOB pack_files CONFIGURE_DEPENDS RELATIVE ${packs} ${packs}/*.json)
set(pack_first operations.json writing.json sky.json windows.json motion.json interaction.json color_picker.json flights.json)
list(SORT pack_files)
list(REMOVE_ITEM pack_files ${pack_first})
set(pack_declared "")
set(pack_listed "")
foreach(pack_file ${pack_first} ${pack_files})
    set(pack_format "")
    if(EXISTS ${packs}/${pack_file})
        file(STRINGS ${packs}/${pack_file} pack_format LIMIT_COUNT 1 REGEX "argand[.]pack[.]v[12]")
    endif()
    if(pack_format)
        get_filename_component(pack ${pack_file} NAME_WE)
        argand_embed(argand-stage embedded_pack_${pack} ${packs}/${pack_file})
        string(APPEND pack_declared "extern const char embedded_pack_${pack}[];\n")
        string(APPEND pack_listed "    embedded_pack_${pack},\n")
    endif()
endforeach()
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/embed/packs_list.c "${pack_declared}extern const char *const embedded_packs[];\nconst char *const embedded_packs[] = {\n${pack_listed}    0\n};\n")
target_sources(argand-stage PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/embed/packs_list.c)
target_include_directories(argand-stage PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../players/c)

# Each test is test/NAME.script run in a fresh directory (HOME and
# XDG_DATA_HOME inside it), then checked by test/run.py.
if(NOT ARGAND_KIT_WEB_PAGE AND Python3_Interpreter_FOUND)
    set(studio_tests select_cover keyed_select big_screen layout starters looks board every_kind fields editors timeline interaction pages restart library demo logs inkin resources materials submission readable choices published packs pack_sheet pack_follow pack_levels pack_base shelf_components examples gallery_values gallery_script gallery_sample menu unsaved desk_keys help save_sheet screen_name one_press escape nothing_lost dropped code_view command_line numbers colors colors_idle few_colors typing copying pack_broken pictures wheel matches)
    foreach(test ${studio_tests})
        add_test(NAME studio_${test}
                 COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                         --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test ${test})
        # The limit that counts is run.py's, which knows how busy the machine is. This one only stops a run.py
        # that itself hangs, so it is above anything run.py allows on a machine that is not overcommitted.
        set_tests_properties(studio_${test} PROPERTIES TIMEOUT 3600)
    endforeach()
    # The stage, the layers and the timeline: what a session there leaves, and what Argand Stage says of it.
    foreach(test off_screen many_keys backgrounds full_screen using layers layers_low step_pieces name_piece keying lanes_low
    say_it long_words colour_story palettes next_steps refusals named_numbers)
        add_test(NAME studio_${test}
                 COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                         --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test ${test})
        set_tests_properties(studio_${test} PROPERTIES TIMEOUT 3600)
    endforeach()
    # The six samples, exported, built against the installed SDK and run without a terminal.
    add_test(NAME studio_samples
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test samples --prefix "${CMAKE_PREFIX_PATH}")
    set_tests_properties(studio_samples PROPERTIES TIMEOUT 900)
    # Pictures from PNG, JPEG and GIF files: a drop, the desk row, the screen's own image, bad files, the exports.
    add_test(NAME studio_photos
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test photos --prefix "${CMAKE_PREFIX_PATH}")
    set_tests_properties(studio_photos PROPERTIES TIMEOUT 900)
    # Models from OBJ files: the desk row and a pasted path, bad files refused, the saved project and the exports.
    add_test(NAME studio_models
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test models --prefix "${CMAKE_PREFIX_PATH}")
    set_tests_properties(studio_models PROPERTIES TIMEOUT 900)
    # TheDraw fonts by their path in the tdfiglet collection: a file, a local mirror the test serves, a clone, the
    # cache, the searchable list, no curl, no network, the saved project and the export README.
    add_test(NAME studio_fonts
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test fonts)
    set_tests_properties(studio_fonts PROPERTIES TIMEOUT 600)
    # Importing programs: what Argand Stage exported, in each language, opens as the same project, draws the same
    # frames and exports the same files again.
    add_test(NAME studio_import_roundtrip
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test import_roundtrip)
    set_tests_properties(studio_import_roundtrip PROPERTIES TIMEOUT 900)
    # Programs written by hand that send scene commands, in five languages; documents, packs and each refusal.
    add_test(NAME studio_import_sources
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test import_sources)
    set_tests_properties(studio_import_sources PROPERTIES TIMEOUT 900)
    # In the terminal: --import, the import sheet, a pasted path, the list until the project closes, and conversion.
    add_test(NAME studio_import_terminal
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test import_terminal)
    set_tests_properties(studio_import_terminal PROPERTIES TIMEOUT 900)
    # Sharing: an imported screen through the library and the Gallery question; each program as one file, imported back.
    add_test(NAME studio_import_sharing
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test import_sharing)
    set_tests_properties(studio_import_sharing PROPERTIES TIMEOUT 900)
    # Text from a file at every site it is written into an export: literals decode to it, comments stay comments,
    # build files and JSON parse, C passes -fsyntax-only with trigraphs read.
    add_test(NAME studio_export_hostile
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test export_hostile --prefix "${CMAKE_PREFIX_PATH}")
    set_tests_properties(studio_export_hostile PROPERTIES TIMEOUT 1800)
    # Every op the scene registers, in every place a project holds a command; and mutated projects compile to drawn ops only.
    foreach(test project_ops project_mutants typed_once)
        add_test(NAME studio_${test}
                 COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                         --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test ${test})
        set_tests_properties(studio_${test} PROPERTIES TIMEOUT 900)
    endforeach()
    # What a project's name, labels and text can do to the files it exports, read as text.
    add_test(NAME studio_export_names
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test export_names)
    set_tests_properties(studio_export_names PROPERTIES TIMEOUT 900)
    # The Python runtime answers --help for any title; skipped (77) without a Python that has the binding.
    add_test(NAME studio_python_runtime
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test python_runtime --prefix "${CMAKE_PREFIX_PATH}")
    set_tests_properties(studio_python_runtime PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
    # What a program's carried project may decide: only what its scene shows.
    add_test(NAME studio_import_carried
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test import_carried)
    set_tests_properties(studio_import_carried PROPERTIES TIMEOUT 900)
    # A project file opened directly: refused where the scene does not hold it, the Gallery answer kept only in the library.
    add_test(NAME studio_project_checks
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test project_checks)
    set_tests_properties(studio_project_checks PROPERTIES TIMEOUT 900)
    # Every member of a project file Argand Stage copies into what it builds is read as what it must be.
    add_test(NAME studio_project_members
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test project_members)
    set_tests_properties(studio_project_members PROPERTIES TIMEOUT 900)
    # What an import accepts, Argand Stage can save and open again.
    add_test(NAME studio_import_saves
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test import_saves)
    set_tests_properties(studio_import_saves PROPERTIES TIMEOUT 900)
    # One bound on a screen's size, for a project file and an import alike.
    add_test(NAME studio_screen_bounds
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test screen_bounds)
    set_tests_properties(studio_screen_bounds PROPERTIES TIMEOUT 900)
    # Saving never replaces a different screen in the library.
    add_test(NAME studio_library_names
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test library_names)
    set_tests_properties(studio_library_names PROPERTIES TIMEOUT 900)
    # Argand Stage's own reading is about linear, and refuses nesting deeper than the stage draws.
    # The sanitizers slow every access: an SDK built with them gives the test ten times its limits.
    get_target_property(studio_sdk_options Argand::argand INTERFACE_COMPILE_OPTIONS)
    set(studio_sanitized)
    if("${studio_sdk_options};${CMAKE_C_FLAGS}" MATCHES "-fsanitize=[a-z,]*address")
        set(studio_sanitized --sanitized)
    endif()
    add_test(NAME studio_import_scale
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test import_scale ${studio_sanitized})
    # It counts the time of the processes it started, so nothing else of it may run beside it.
    set_tests_properties(studio_import_scale PROPERTIES TIMEOUT 900 RUN_SERIAL TRUE)
    # The Operations sample and a screen made by a script, exported, built and run headless in
    # each language: the frame must be Argand Stage's own, cell for cell. A language whose
    # toolchain or binding is not on this machine is reported as skipped (exit 77), not passed.
    foreach(language c rust go python typescript)
        add_test(NAME studio_export_${language}
                 COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                         --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test export_${language} --prefix "${CMAKE_PREFIX_PATH}")
        set_tests_properties(studio_export_${language} PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
        # The same program as one file with its runtime, alone with its build file.
        add_test(NAME studio_single_${language}
                 COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                         --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test single_${language} --prefix "${CMAKE_PREFIX_PATH}")
        set_tests_properties(studio_single_${language} PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
        # The code on the documentation's component pages, built as docs/RUN-A-SCREEN.md says: it draws what the page shows.
        add_test(NAME page_program_${language}
                 COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --studio $<TARGET_FILE:argand-stage>
                         --play $<TARGET_FILE:argand-play> --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test page_${language}
                         --prefix "${CMAKE_PREFIX_PATH}")
        set_tests_properties(page_program_${language} PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77)
    endforeach()
endif()
