# Read by cpack for each kind of package.
if(CPACK_GENERATOR STREQUAL "INNOSETUP")
    string(APPEND CPACK_PACKAGE_FILE_NAME -setup)
elseif(CPACK_GENERATOR MATCHES "DEB|RPM")
    set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
endif()
