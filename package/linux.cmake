# For Debian, Ubuntu and what is made from them, for Fedora and its kin when rpmbuild is installed, and an archive for
# the others. The program has the C library inside (the clang-linux-ship preset), so none of them names one it needs.
set(CPACK_GENERATOR DEB TGZ)
set(CPACK_PACKAGE_FILE_NAME imlui-git-${PROJECT_VERSION}-linux-x64)
set(CPACK_PROJECT_CONFIG_FILE ${CMAKE_CURRENT_SOURCE_DIR}/names.cmake) # /usr in the packages, not in the archive
set(CPACK_POST_BUILD_SCRIPTS ${CMAKE_CURRENT_SOURCE_DIR}/owner.cmake)
set(CPACK_STRIP_FILES ON)
set(summary "Git in your terminal")
set(about "Shows the commits, changes and branches of a repository, stages parts of files,
commits, stashes, merges, rebases, pulls and pushes.")

set(CPACK_DEBIAN_PACKAGE_NAME imlui-git)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_MAINTAINER MyJules)
set(CPACK_DEBIAN_PACKAGE_SECTION vcs)
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION "${summary}\n${about}")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "git (>= 1:2.31)")

find_program(RPMBUILD rpmbuild DOC "What makes the package for Fedora")
if(RPMBUILD)
    list(APPEND CPACK_GENERATOR RPM)
    set(CPACK_RPM_PACKAGE_NAME imlui-git)
    set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
    set(CPACK_RPM_PACKAGE_LICENSE MIT)
    set(CPACK_RPM_PACKAGE_SUMMARY ${summary})
    set(CPACK_RPM_PACKAGE_DESCRIPTION ${about})
    set(CPACK_RPM_PACKAGE_REQUIRES "git-core >= 2.31")
    set(CPACK_RPM_PACKAGE_AUTOREQ OFF)
    set(CPACK_RPM_COMPRESSION_TYPE xz) # with the older format, what an old rpm reads too
    set(CPACK_RPM_SPEC_MORE_DEFINE "%define _rpmformat 4\n%define _buildhost localhost") # not this computer's name
endif()
