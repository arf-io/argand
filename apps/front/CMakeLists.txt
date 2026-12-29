# The front: the wordmark and running exhibits a visitor meets first, in a
# terminal or as the top of the web page. In a terminal two exhibits run in
# this program. A page runs them beside it, each as argand-play, so the
# page's module has none in it and is quick to arrive.
if(ARGAND_KIT_WEB_PAGE)
    add_executable(argand-front main.c page.c letters.c)
    argand_embed(argand-front front_desert desert.glsl)
    argand_embed(argand-front front_face font/AlfaSlabOne-Regular.ttf)
    target_link_libraries(argand-front PRIVATE argand_kit)
else()
    add_executable(argand-front main.c wall.c)
    target_link_libraries(argand-front PRIVATE argand_exhibits)
endif()
argand_app_program(argand-front)
if(NOT ARGAND_KIT_WEB_PAGE AND Python3_Interpreter_FOUND)
    add_test(NAME front_featured
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/run.py --front $<TARGET_FILE:argand-front>)
    set_tests_properties(front_featured PROPERTIES TIMEOUT 1200)
endif()

# Tab reaches everything that can be clicked, here and on the web page, which a program that is only a test shows in a
# terminal: nothing scrolls it there, so it is at once where it asks to be.
if(NOT ARGAND_KIT_WEB_PAGE AND Python3_Interpreter_FOUND)
    add_executable(front_page_test main.c page.c letters.c test/parts.c)
    # No page tells it whether the programs that hang there have come: test/parts.c does.
    target_compile_definitions(front_page_test PRIVATE argand_kit_app_part=front_test_part
        argand_kit_app_parts_version=front_test_parts_version argand_kit_app_part_again=front_test_part_again)
    argand_embed(front_page_test front_desert desert.glsl)
    argand_embed(front_page_test front_face font/AlfaSlabOne-Regular.ttf)
    target_link_libraries(front_page_test PRIVATE argand_kit)
    argand_app_target(front_page_test)
    set(walk ${CMAKE_CURRENT_SOURCE_DIR}/../kit/test/tab_walk.py)
    add_test(NAME front_tab COMMAND Python3::Interpreter ${walk} --program $<TARGET_FILE:argand-front> --size 160x48
                                    --setup "wait 5000" --least 6 --steps 20 -- --show orrery,signal)
    add_test(NAME front_page_tab COMMAND Python3::Interpreter ${walk} --program $<TARGET_FILE:front_page_test> --size 160x50
                                    --setup "wait 3000" --steps 150 --settle 1000 --least 60 --enter 12)
    add_test(NAME front_page_tab_narrow COMMAND Python3::Interpreter ${walk} --program $<TARGET_FILE:front_page_test> --size 60x40
                                    --setup "wait 3000" --steps 80 --settle 1000 --least 40 --enter 6)
    add_test(NAME front_page_play COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test/play.py --program $<TARGET_FILE:front_page_test>)
    set_tests_properties(front_tab front_page_tab front_page_tab_narrow front_page_play PROPERTIES TIMEOUT 1800)
    # And with the keys typed into a real terminal.
    find_program(ARGAND_TEST_TMUX tmux)
    if(ARGAND_TEST_TMUX)
        add_test(NAME front_tab_terminal COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/../kit/test/tab_terminal.py --program $<TARGET_FILE:argand-front>
                                                 --tmux ${ARGAND_TEST_TMUX} --size 80x24 --steps 6 --start 3500)
        set_tests_properties(front_tab_terminal PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()

# The lines of code that the front prints are ones that run.
if(NOT ARGAND_KIT_WEB_PAGE)
    add_executable(front_samples_test test/samples.c)
    target_link_libraries(front_samples_test PRIVATE argand_exhibits)
    argand_app_target(front_samples_test)
    add_test(NAME front_samples COMMAND front_samples_test)

    # The page itself is for the web; where its camera goes can be asked of it here.
    add_executable(front_cameras_test test/cameras.c letters.c)
    argand_embed(front_cameras_test front_desert desert.glsl)
    argand_embed(front_cameras_test front_face font/AlfaSlabOne-Regular.ttf)
    target_link_libraries(front_cameras_test PRIVATE argand_kit)
    argand_app_target(front_cameras_test)
    add_test(NAME front_cameras COMMAND front_cameras_test)

    # And whether its headings can be read in a window as wide as a telephone.
    add_executable(front_headings_test test/headings.c letters.c)
    argand_embed(front_headings_test front_desert desert.glsl)
    argand_embed(front_headings_test front_face font/AlfaSlabOne-Regular.ttf)
    target_link_libraries(front_headings_test PRIVATE argand_kit)
    argand_app_target(front_headings_test)
    add_test(NAME front_headings COMMAND front_headings_test)
endif()
