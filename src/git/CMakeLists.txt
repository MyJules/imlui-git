file(GLOB git_modules CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cppm)

add_library(git_backend STATIC)
target_sources(git_backend PUBLIC FILE_SET CXX_MODULES BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}
               FILES ${git_modules})
target_link_libraries(git_backend PUBLIC imlui::imlui git_wrap)
target_compile_definitions(git_backend PRIVATE IMLUI_GIT_VERSION="${PROJECT_VERSION}")

imlui_set_warnings(git_backend)
imlui_set_hardening(git_backend)
