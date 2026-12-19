# The program's own command line, which it answers before it takes over the terminal: what it says, and its exit code.
# cmake -DPROGRAM=<imlui_git> -DFILE=<a file> -DMISSING=<a path with nothing there> -P cli_test.cmake

# Runs the program with the arguments after `pattern`: its exit code has to be `code`, and what it says match `pattern`.
function(expect code pattern)
    execute_process(COMMAND ${PROGRAM} ${ARGN} RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE out
                    TIMEOUT 30)
    if(NOT result STREQUAL code OR NOT out MATCHES "${pattern}")
        message(SEND_ERROR "imlui_git ${ARGN}: exit code ${result}, not ${code}, or it said:\n${out}")
    endif()
endfunction()

expect(0 "^imlui git [0-9]+\\.[0-9]+\\.[0-9]+\n$" --version)
expect(0 "^Usage:\n.*imlui_git ~/code/app .*--version" --help)
expect(0 "^Usage:" -h)
expect(0 "^Usage:" "${MISSING}" --help)
expect(1 "^imlui git: there is no folder .*no such folder\n$" "${MISSING}")
expect(1 "^imlui git: .*cli_test.cmake is a file, not a folder\n$" "${FILE}")
