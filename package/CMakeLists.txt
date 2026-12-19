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
    # Here, rather than when the packages are made.
    if(NOT EXISTS ${imlui}/${license})
        message(FATAL_ERROR "The license of ${name} isn't at ${imlui}/${license}, and the packages need it")
    endif()
    install(FILES ${imlui}/${license} DESTINATION ${texts}/licenses RENAME ${name}.txt)
endforeach()

# The C library that IMLUI_GIT_STATIC puts in: its notices, and which one it is and where its source is, as section 6
# of its license (LGPL 2.1) asks.
if(IMLUI_GIT_STATIC)
    set(IMLUI_GIT_GLIBC_NOTICE /usr/share/doc/libc6/copyright CACHE FILEPATH
        "The GNU C Library's copyright notice, which goes with the program that IMLUI_GIT_STATIC links it into")
    if(NOT EXISTS "${IMLUI_GIT_GLIBC_NOTICE}")
        message(FATAL_ERROR "IMLUI_GIT_STATIC links the GNU C Library into the program, and its notice has to go with "
                            "it, but there is none at ${IMLUI_GIT_GLIBC_NOTICE}. Set IMLUI_GIT_GLIBC_NOTICE to it: the "
                            "libc6 package's copyright file on Debian and Ubuntu, else glibc's COPYING.LIB.")
    endif()
    execute_process(COMMAND ldd --version OUTPUT_VARIABLE said ERROR_QUIET)
    string(REGEX MATCH "^[^\n]*" glibc_said "${said}")
    string(REGEX MATCH "[0-9]+\\.[0-9]+(\\.[0-9]+)?$" found "${glibc_said}")
    # Found again at each configure, as the system's glibc may be newer since, unless it is set by hand.
    # A build folder of before kept what was found then, with this help text: that isn't the user's.
    get_property(help CACHE IMLUI_GIT_GLIBC_VERSION PROPERTY HELPSTRING)
    if(help STREQUAL "The version of the GNU C Library that is linked in")
        unset(IMLUI_GIT_GLIBC_VERSION CACHE)
    endif()
    set(IMLUI_GIT_GLIBC_VERSION "" CACHE STRING
        "The version of the GNU C Library that is linked in; empty for what `ldd --version` says at each configure")
    set(glibc_version "${IMLUI_GIT_GLIBC_VERSION}")
    if(glibc_version STREQUAL "")
        set(glibc_version "${found}")
    endif()
    if(glibc_version STREQUAL "")
        message(FATAL_ERROR "IMLUI_GIT_STATIC links the GNU C Library into the program, whose version is to be named "
                            "beside it, but `ldd --version` doesn't say it. Set IMLUI_GIT_GLIBC_VERSION.")
    endif()
    if(glibc_said STREQUAL "")
        set(glibc_said "(as it was given)")
    endif()
    configure_file(${CMAKE_CURRENT_SOURCE_DIR}/glibc.txt.in ${CMAKE_CURRENT_BINARY_DIR}/glibc-source.txt @ONLY)
    install(FILES ${IMLUI_GIT_GLIBC_NOTICE} DESTINATION ${texts}/licenses RENAME glibc.txt)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/glibc-source.txt DESTINATION ${texts}/licenses)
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
