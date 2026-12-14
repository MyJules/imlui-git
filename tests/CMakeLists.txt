add_executable(git_source_tests source_test.cpp)
target_link_libraries(git_source_tests PRIVATE git_backend)
imlui_set_skins(git_source_tests none)
imlui_set_warnings(git_source_tests)
imlui_set_hardening(git_source_tests)
add_test(NAME git.source COMMAND git_source_tests)

add_subdirectory(ui)
