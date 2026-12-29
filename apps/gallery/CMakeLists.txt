# The exhibits, their runtime, the sheet that changes how one is shown and the generated list, shared by the Gallery
# and the reference player.
add_library(argand_exhibits STATIC exhibit.c looks.c look_sheet.c)
target_include_directories(argand_exhibits PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(argand_exhibits PUBLIC argand_kit Argand::graph Argand::simulation)
argand_app_target(argand_exhibits)
# A room that keeps files (Starwrite's journal) keeps them in the page's storage on the web.
if(ARGAND_KIT_WEB_PAGE)
    target_compile_definitions(argand_exhibits PRIVATE ARGAND_KIT_WEB_PAGE)
endif()

add_executable(argand-gallery main.c hall.c side.c)
target_link_libraries(argand-gallery PRIVATE argand_exhibits)
if(NOT ARGAND_KIT_WEB_PAGE)
    set(THREADS_PREFER_PTHREAD_FLAG ON)
    find_package(Threads REQUIRED)
    target_link_libraries(argand-gallery PRIVATE Threads::Threads)
endif()
argand_app_program(argand-gallery)

# The player also has a recorded run of ./build-argand-now, on the screen that the command itself shows.
set(BUILD_SCREEN ${CMAKE_CURRENT_SOURCE_DIR}/../../tools/build-argand-now)
add_executable(argand-play ../players/c/main.c ../front/building.c ${BUILD_SCREEN}/lines.c ${BUILD_SCREEN}/screen.c ${BUILD_SCREEN}/word.c)
target_include_directories(argand-play PRIVATE ${BUILD_SCREEN})
target_link_libraries(argand-play PRIVATE argand_exhibits)
argand_embed(argand-play building_record ../front/building.txt)
argand_embed(argand-play building_face ../front/font/AlfaSlabOne-Regular.ttf)
argand_app_program(argand-play)

# An exhibit is a directory under apps/exhibits: scene.json (the document),
# feed.c (its ExhibitSpec and live data) and, optionally, the same feed in
# other languages for the source code sheet. apps/exhibits/ORDER lists what hangs, in
# order. Adding an exhibit changes no file here.
set(EXHIBITS ${CMAKE_CURRENT_SOURCE_DIR}/../exhibits)
set(ARGAND_EXHIBIT_ORDER "${EXHIBITS}/ORDER" CACHE FILEPATH "The list of exhibits to hang")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ARGAND_EXHIBIT_ORDER}")
file(STRINGS "${ARGAND_EXHIBIT_ORDER}" exhibit_ids REGEX "^[a-z][a-z0-9_]*$")
set(feed_languages c:LANG_C rs:LANG_RUST go:LANG_GO py:LANG_PYTHON ts:LANG_TYPESCRIPT wasm.mjs:LANG_WASM)
set(embed_header "/* Generated from apps/exhibits. */\n#include \"exhibit.h\"\n")
set(list_source "#include \"exhibit_embed.h\"\n")
set(list_items "")
foreach(id IN LISTS exhibit_ids)
    argand_embed(argand_exhibits doc_${id} ${EXHIBITS}/${id}/scene.json)
    # feed.c, and what else of C it is made of.
    file(GLOB feed_files CONFIGURE_DEPENDS ${EXHIBITS}/${id}/*.c)
    target_sources(argand_exhibits PRIVATE ${feed_files})
    string(APPEND embed_header "extern const char doc_${id}[];\n")
    set(sources "")
    foreach(pair IN LISTS feed_languages)
        string(REPLACE ":" ";" pair "${pair}")
        list(GET pair 0 extension)
        list(GET pair 1 language)
        if(EXISTS "${EXHIBITS}/${id}/feed.${extension}")
            string(MAKE_C_IDENTIFIER "code_${id}_${extension}" symbol)
            argand_embed(argand_exhibits ${symbol} ${EXHIBITS}/${id}/feed.${extension})
            string(APPEND embed_header "extern const char ${symbol}[];\n")
            string(APPEND sources "[${language}] = ${symbol}, ")
        endif()
    endforeach()
    string(APPEND embed_header "#define EXHIBIT_SOURCES_${id} {${sources}}\nextern const ExhibitSpec exhibit_${id};\n")
    string(APPEND list_items "&exhibit_${id}, ")
endforeach()
string(APPEND list_source "static const ExhibitSpec *const specs[] = {${list_items}};\n"
    "size_t exhibit_count(void) { return sizeof specs / sizeof specs[0]; }\n"
    "const ExhibitSpec *exhibit_spec(size_t index) { return index < exhibit_count() ? specs[index] : NULL; }\n")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/exhibit_embed.h" "${embed_header}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/exhibit_list.c" "${list_source}")
target_sources(argand_exhibits PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/exhibit_list.c")

# Each exhibit's scripted session (test/NAME.script, checked by test/run.py),
# and `hang`: every exhibit in ORDER opens at 72x22, 120x36 and 240x70 with
# no command refused.
if(NOT ARGAND_KIT_WEB_PAGE AND Python3_Interpreter_FOUND)
    # The sanitizers slow every access: against an SDK built with them, run.py gives each session three times as
    # long, and CTest's own limit stands above that.
    get_target_property(gallery_sdk_options Argand::argand INTERFACE_COMPILE_OPTIONS)
    set(gallery_sanitized)
    if("${gallery_sdk_options};${CMAKE_C_FLAGS}" MATCHES "-fsanitize=[a-z,]*address")
        set(gallery_sanitized --sanitized)
    endif()
    set(gallery_tests hang options late late_own late_mirror prompts oblique palettes palette_hall palette_swatches ramps radio writing tidewatch logbook logbook_open typed_once starwrite starwrite_first
        look look_glow look_hall look_kept look_unread collection postcard dictation keys)
    foreach(test ${gallery_tests})
        add_test(NAME gallery_${test}
                 COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --gallery $<TARGET_FILE:argand-gallery>
                         --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test ${test} ${gallery_sanitized})
        if(gallery_sanitized)
            set_tests_properties(gallery_${test} PROPERTIES TIMEOUT 3600)
        endif()
    endforeach()
    # Tab: along the wall, through the sheet of looks, and through what can be pressed in a room.
    set(walk ${CMAKE_CURRENT_SOURCE_DIR}/../kit/test/tab_walk.py)
    add_test(NAME gallery_tab COMMAND Python3::Interpreter ${walk} --program $<TARGET_FILE:argand-gallery> --setup "wait 2500" --settle 900 --least 10 --enter 8)
    add_test(NAME gallery_tab_looks COMMAND Python3::Interpreter ${walk} --program $<TARGET_FILE:argand-gallery>
                                            --setup "wait 2500;key f4;wait 900" --sheet --least 10 --enter 8)
    foreach(id orrery signal prompts departures radio oblique)
        set(least 1)
        if(id STREQUAL signal)
            set(least 0)
        endif()
        # A press in a list or a text is about the row or the letter under it, and Enter about the chosen one; the board of
        # departures shows the time of day.
        set(enter all)
        if(id MATCHES "prompts|oblique|departures")
            set(enter none)
        endif()
        add_test(NAME gallery_tab_${id} COMMAND Python3::Interpreter ${walk} --program $<TARGET_FILE:argand-gallery> --setup "wait 3000" --least ${least} --steps 20 --enter ${enter}
                                                -- --exhibit ${id} --inside)
        add_test(NAME player_tab_${id} COMMAND Python3::Interpreter ${walk} --program $<TARGET_FILE:argand-play> --setup "wait 3000" --least ${least} --steps 20 --enter ${enter} -- ${id})
        set_tests_properties(gallery_tab_${id} player_tab_${id} PROPERTIES TIMEOUT 900)
    endforeach()
    set_tests_properties(gallery_tab gallery_tab_looks PROPERTIES TIMEOUT 900)
    # And with the keys typed into a real terminal.
    find_program(ARGAND_TEST_TMUX tmux)
    if(ARGAND_TEST_TMUX)
        add_test(NAME gallery_tab_terminal COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/../kit/test/tab_terminal.py --program $<TARGET_FILE:argand-gallery>
                                                   --tmux ${ARGAND_TEST_TMUX} --steps 12 --start 2500 --enter 4)
        set_tests_properties(gallery_tab_terminal PROPERTIES SKIP_RETURN_CODE 77)
    endif()
    # argand-play, which shows one exhibit alone.
    add_test(NAME gallery_player
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --gallery $<TARGET_FILE:argand-play>
                     --source ${CMAKE_CURRENT_SOURCE_DIR}/test --test player)
    # The Gallery in a terminal, where pieces are drawn on a second thread.
    if(UNIX)
        add_test(NAME player_palette COMMAND Python3::Interpreter -I ${CMAKE_CURRENT_SOURCE_DIR}/../players/palette_test.py $<TARGET_FILE:argand-play>)
        add_test(NAME player_copy COMMAND Python3::Interpreter -I ${CMAKE_CURRENT_SOURCE_DIR}/../players/copy_test.py $<TARGET_FILE:argand-play>)
        add_test(NAME player_check COMMAND Python3::Interpreter -I ${CMAKE_CURRENT_SOURCE_DIR}/../players/check_test.py $<TARGET_FILE:argand-play>)
        add_test(NAME gallery_live COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/live.py --gallery $<TARGET_FILE:argand-gallery>)
        # And in one that takes pictures, in each of the ways there are.
        add_test(NAME gallery_pictures COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test/pictures.py --gallery $<TARGET_FILE:argand-gallery>
                         --marks ${CMAKE_CURRENT_SOURCE_DIR}/../../tests/consumer/picture_terminal.inc)
        set_tests_properties(gallery_pictures PROPERTIES TIMEOUT 600)
    endif()
endif()
