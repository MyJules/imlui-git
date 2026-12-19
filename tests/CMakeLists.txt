add_library(git_testing STATIC)
target_sources(git_testing PUBLIC FILE_SET CXX_MODULES FILES git_testing.cppm)
target_link_libraries(git_testing PUBLIC git_backend)
imlui_set_warnings(git_testing)
imlui_set_hardening(git_testing)

foreach(name source changing picking amending reverting stashing joining keeping remote)
    add_executable(git_${name}_tests ${name}_test.cpp)
    target_link_libraries(git_${name}_tests PRIVATE git_testing)
    imlui_set_skins(git_${name}_tests none)
    imlui_set_warnings(git_${name}_tests)
    imlui_set_hardening(git_${name}_tests)
    add_test(NAME git.${name} COMMAND git_${name}_tests)
    set_tests_properties(git.${name} PROPERTIES TIMEOUT 900)
endforeach()

add_subdirectory(ui)

add_test(NAME cli COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:imlui_git>
         -DFILE=${CMAKE_CURRENT_SOURCE_DIR}/cli_test.cmake "-DMISSING=${CMAKE_CURRENT_BINARY_DIR}/no such folder"
         -P ${CMAKE_CURRENT_SOURCE_DIR}/cli_test.cmake)
set_tests_properties(cli PROPERTIES TIMEOUT 300)
if(WIN32)
    add_test(NAME cli_no_window COMMAND powershell -NoProfile -ExecutionPolicy Bypass
             -File ${CMAKE_CURRENT_SOURCE_DIR}/cli_no_window_test.ps1 $<TARGET_FILE:imlui_git>
             "${CMAKE_CURRENT_BINARY_DIR}/no such folder")
    set_tests_properties(cli_no_window PROPERTIES TIMEOUT 300)
endif()
