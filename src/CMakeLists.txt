add_subdirectory(wrap)
add_subdirectory(git)

imlui_add_app(imlui_git main.cpp
    BACKENDS tui
    SKINS terminal
    FEATURES keyhints
)

target_link_libraries(imlui_git PRIVATE git_backend)
imlui_set_warnings(imlui_git)
imlui_set_hardening(imlui_git)

option(IMLUI_GIT_STATIC "On Linux the C library is inside the program, which then runs on any distribution" OFF)
if(IMLUI_GIT_STATIC)
    target_link_options(imlui_git PRIVATE -static-pie)
endif()

imlui_add_resources(imlui_git resources/resources.lua NAME git_app)
imlui_add_lua_definitions(imlui_git ALL LUARC ${PROJECT_SOURCE_DIR})
