# Read by cpack for each package: the archive's files belong to root, not to whoever made it.
if(CPACK_GENERATOR STREQUAL "TGZ")
    execute_process(COMMAND tar --owner=root:0 --group=root:0 --sort=name -czf ${CPACK_PACKAGE_FILES}
                            -C ${CPACK_TEMPORARY_DIRECTORY}/.. ${CPACK_PACKAGE_FILE_NAME}
                    COMMAND_ERROR_IS_FATAL ANY)
endif()
