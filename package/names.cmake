# Read by cpack for each kind of package.
if(CPACK_GENERATOR STREQUAL "INNOSETUP")
    string(APPEND CPACK_PACKAGE_FILE_NAME -setup)
endif()
