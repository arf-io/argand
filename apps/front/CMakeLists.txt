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

# The lines of code that the front prints are ones that run.
if(NOT ARGAND_KIT_WEB_PAGE)
    add_executable(front_samples_test test/samples.c)
    target_link_libraries(front_samples_test PRIVATE argand_exhibits)
    argand_app_target(front_samples_test)
    add_test(NAME front_samples COMMAND front_samples_test)
endif()
