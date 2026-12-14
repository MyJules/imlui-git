add_executable(imlui_git_ui_tests main.cpp)
target_sources(imlui_git_ui_tests PRIVATE FILE_SET CXX_MODULES FILES made_up.cppm made_up_diff.cppm)
target_link_libraries(imlui_git_ui_tests PRIVATE git_backend)
imlui_set_warnings(imlui_git_ui_tests)
imlui_set_hardening(imlui_git_ui_tests)

imlui_add_resources(imlui_git_ui_tests ${PROJECT_SOURCE_DIR}/src/resources/resources.lua NAME git_app)
imlui_add_resources(imlui_git_ui_tests tests/resources.lua NAME git_ui_tests)
imlui_add_ui_tests(imlui_git_ui_tests APP imlui_git BACKENDS tui)
