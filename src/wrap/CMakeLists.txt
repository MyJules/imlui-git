file(GLOB wrap_modules CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cppm)

add_library(git_wrap STATIC)
target_sources(git_wrap PUBLIC FILE_SET CXX_MODULES BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}
               FILES ${wrap_modules})
target_link_libraries(git_wrap PUBLIC imlui::imlui)

imlui_set_warnings(git_wrap)
imlui_set_hardening(git_wrap)
