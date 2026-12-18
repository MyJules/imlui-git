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
set(names imlui lua imgui SDL stb zstd Roboto Inter MaterialIcons)
set(licenses
    LICENSE
    external/lua_cxx/LICENSE.txt
    external/imgui/LICENSE.txt
    external/SDL/LICENSE.txt
    external/stb/LICENSE
    external/zstd/LICENSE
    external/fonts/LICENSE-Roboto.txt
    external/fonts/LICENSE-Inter.txt
    external/fonts/LICENSE-MaterialIcons.txt
)
foreach(name license IN ZIP_LISTS names licenses)
    install(FILES ${imlui}/${license} DESTINATION ${texts}/licenses RENAME ${name}.txt)
endforeach()

# The C library that IMLUI_GIT_STATIC puts in: its notices, as its license asks.
if(IMLUI_GIT_STATIC AND EXISTS /usr/share/doc/libc6/copyright)
    install(FILES /usr/share/doc/libc6/copyright DESTINATION ${texts}/licenses RENAME glibc.txt)
endif()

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
