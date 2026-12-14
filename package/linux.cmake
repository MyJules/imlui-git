# For Debian, Ubuntu and what is made from them, and for Fedora and its kin when rpmbuild is installed.
set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_STRIP_FILES ON)
set(summary "Git in your terminal")
set(about "Shows the commits, changes and branches of a repository, stages parts of files,
 commits, stashes, merges, rebases, pulls and pushes.")

set(CPACK_DEBIAN_PACKAGE_NAME imlui-git)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_MAINTAINER MyJules)
set(CPACK_DEBIAN_PACKAGE_SECTION vcs)
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION "${summary}\n ${about}")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "git (>= 1:2.31)")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON) # the glibc it needs: never a newer one than where it is built

find_program(RPMBUILD rpmbuild DOC "What makes the package for Fedora")
if(RPMBUILD)
    list(APPEND CPACK_GENERATOR RPM)
    set(CPACK_RPM_PACKAGE_NAME imlui-git)
    set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
    set(CPACK_RPM_PACKAGE_LICENSE MIT)
    set(CPACK_RPM_PACKAGE_SUMMARY ${summary})
    set(CPACK_RPM_PACKAGE_DESCRIPTION ${about})
    set(CPACK_RPM_PACKAGE_REQUIRES "git-core >= 2.31")
endif()
