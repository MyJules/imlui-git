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
# What it doesn't know is said with the usage, and nothing else is done.
expect(2 "^imlui git: there is no option --verison\n\nUsage:\n.*--version.*[^\n]\n$" --verison)
expect(2 "^imlui git: there is no option -v\n\nUsage:" -v)
expect(2 "^imlui git: there is no option --nosuch\n\nUsage:" "${MISSING}" --nosuch --help)
expect(2 "^imlui git: one folder at a time, not .*no such folder and other\n\nUsage:" "${MISSING}" other)
# imlui's own options are known.
expect(0 "^imlui git [0-9]" --backend=tui --version)
# After -- a name that starts with - is a folder's, and one that ends with .lua is never a script.
expect(1 "^imlui git: there is no folder -odd\n$" -- -odd)
expect(1 "^imlui git: there is no folder .*no such folder/x\.lua\n$" "${MISSING}/x.lua")
