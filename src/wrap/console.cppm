// Module wrapper around the console the app runs in: whether it closes with the app, as one that Windows opened for
// it does. OS APIs only in this file.
module;

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

export module wrap.console;

import std;

export namespace wrap {

/// Whether this process is the only one in its console, which then closes when it ends: one that Windows opened for it,
/// as for a click in Explorer. Never elsewhere, where a terminal's window stays.
[[nodiscard]] bool hasOwnConsole();

/// Waits for a key pressed in the console. Returns at once where there is none to read.
void waitForKey();

} // namespace wrap

module :private;

namespace wrap {

#if defined(_WIN32)

bool hasOwnConsole() {
    DWORD processes[2];
    return GetConsoleProcessList(processes, 2) == 1;
}

void waitForKey() {
    // The console's own input, whatever the standard input is.
    const HANDLE input = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                     nullptr, OPEN_EXISTING, 0, nullptr);
    if (input == INVALID_HANDLE_VALUE) return;
    FlushConsoleInputBuffer(input); // what was typed while the app ran isn't the answer
    INPUT_RECORD record{};
    DWORD read = 0;
    while (ReadConsoleInputW(input, &record, 1, &read) && read == 1)
        if (record.EventType == KEY_EVENT && record.Event.KeyEvent.bKeyDown) break;
    CloseHandle(input);
}

#else

bool hasOwnConsole() { return false; }

void waitForKey() {}

#endif

} // namespace wrap
