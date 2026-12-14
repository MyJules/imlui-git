# The downloads: `cpack --preset clang-ship` on Windows, `cpack --preset clang-linux-ship` on Linux.
if(WIN32)
    set(program .)
    set(texts .)
    set(license LICENSE.txt)
else()
    set(program bin)
    set(texts share/doc/imlui-git)
    set(license copyright)
endif()
install(TARGETS imlui_git RUNTIME DESTINATION ${program})
install(FILES ${PROJECT_SOURCE_DIR}/LICENSE DESTINATION ${texts} RENAME ${license})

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
    install(FILES ${imlui}/${license} DESTINATION ${texts}/licenses RENAME ${name}.txt)
endforeach()

set(CPACK_PACKAGE_NAME "imlui git")
set(CPACK_PACKAGE_VENDOR MyJules)
set(CPACK_PACKAGE_HOMEPAGE_URL https://github.com/MyJules/imlui-git)
set(CPACK_PACKAGE_CHECKSUM SHA256)
if(WIN32)
    include(${CMAKE_CURRENT_SOURCE_DIR}/windows.cmake)
else()
    include(${CMAKE_CURRENT_SOURCE_DIR}/linux.cmake)
endif()
include(CPack)
