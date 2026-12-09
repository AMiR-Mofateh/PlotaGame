foreach(test_name tst_games tst_accounts tst_network tst_minesweeper tst_spades tst_uno)
    add_executable(${test_name} ${test_name}.cpp)
    target_link_libraries(${test_name} PRIVATE plota_core Qt6::Test)
    add_test(NAME ${test_name} COMMAND ${test_name})
    set_tests_properties(${test_name} PROPERTIES TIMEOUT 300 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endforeach()

foreach(test_name tst_session tst_online_ui tst_board_input tst_new_games_ui tst_audio)
    add_executable(${test_name} ${test_name}.cpp)
    target_link_libraries(${test_name} PRIVATE plota_ui Qt6::Test)
    add_test(NAME ${test_name} COMMAND ${test_name})
    set_tests_properties(${test_name} PROPERTIES TIMEOUT 300 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endforeach()

# End-to-end self-test of the real application: every game against the AI, then every page.
add_test(NAME smoke_test COMMAND PlotaGame --smoke-test)
set_tests_properties(smoke_test PROPERTIES TIMEOUT 300 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
