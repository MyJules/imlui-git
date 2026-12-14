# The downloads for Windows: `cpack --preset clang-ship` makes the setup program, when Inno Setup 6 is installed, and a
# zip for those who want none.
install(TARGETS imlui_git RUNTIME DESTINATION .)
install(FILES ${PROJECT_SOURCE_DIR}/LICENSE DESTINATION . RENAME LICENSE.txt)

# Of what is in the program.
set(imlui ${PROJECT_SOURCE_DIR}/vendor/imlui)
set(names imlui lua imgui spdlog fmt stb zstd Roboto MaterialIcons)
set(licenses
    LICENSE
    external/lua_cxx/LICENSE.txt
    external/imgui/LICENSE.txt
    external/spdlog/LICENSE
    external/spdlog/include/spdlog/fmt/bundled/fmt.license.rst
    external/stb/LICENSE
    external/zstd/LICENSE
    external/fonts/LICENSE-Roboto.txt
    external/fonts/LICENSE-MaterialIcons.txt
)
foreach(name license IN ZIP_LISTS names licenses)
    install(FILES ${imlui}/${license} DESTINATION licenses RENAME ${name}.txt)
endforeach()

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME "imlui git")
set(CPACK_PACKAGE_VENDOR MyJules)
set(CPACK_PACKAGE_HOMEPAGE_URL https://github.com/MyJules/imlui-git)
set(CPACK_PACKAGE_INSTALL_DIRECTORY "imlui git")
set(CPACK_PACKAGE_FILE_NAME imlui-git-${PROJECT_VERSION}-windows-x64)
set(CPACK_PACKAGE_CHECKSUM SHA256)
set(CPACK_PROJECT_CONFIG_FILE ${CMAKE_CURRENT_SOURCE_DIR}/names.cmake)

find_program(INNO_SETUP ISCC PATHS "$ENV{LOCALAPPDATA}/Programs/Inno Setup 6" "C:/Program Files (x86)/Inno Setup 6"
             DOC "Inno Setup's compiler, which makes the setup program")
if(INNO_SETUP)
    list(APPEND CPACK_GENERATOR INNOSETUP)
    set(CPACK_INNOSETUP_EXECUTABLE ${INNO_SETUP})
    set(CPACK_INNOSETUP_ICON_FILE ${imlui}/src/resources/icon/icon.ico)
    set(CPACK_INNOSETUP_EXTRA_SCRIPTS ${CMAKE_CURRENT_SOURCE_DIR}/setup.iss)
    set(CPACK_INNOSETUP_USE_MODERN_WIZARD ON)
    set(CPACK_INNOSETUP_IGNORE_LICENSE_PAGE ON)
    set(CPACK_INNOSETUP_ALLOW_CUSTOM_DIRECTORY OFF)
    set(CPACK_CREATE_DESKTOP_LINKS "") # or it asks about one
    set(CPACK_INNOSETUP_SETUP_AppId imlui-git) # never another one: by it a newer setup finds the older app
    set(CPACK_INNOSETUP_SETUP_PrivilegesRequired lowest) # for this user alone, without an administrator
    set(CPACK_INNOSETUP_SETUP_MinVersion 10.0.17763) # the first with a terminal that has all the app needs
    set(CPACK_INNOSETUP_SETUP_DisableProgramGroupPage ON)
    set(CPACK_INNOSETUP_SETUP_DisableReadyPage ON)
    set(CPACK_INNOSETUP_SETUP_ChangesEnvironment ON) # new terminals have the new PATH at once
    set(CPACK_INNOSETUP_SETUP_UninstallDisplayIcon "{app}\\\\imlui_git.exe")
endif()
include(CPack)
