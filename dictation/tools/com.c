// bloodtype.com: Windows gives a program with a window no terminal, so in a terminal this one is found first and hands
// everything over to bloodtype.exe beside it.
#include <windows.h>
#include <wchar.h>
void start(void) {
    static wchar_t file[1024], line[32768];
    DWORD n = GetModuleFileNameW(NULL, file, 1000), code = 1;
    if (n > 4) { file[n - 3] = L'e'; file[n - 2] = L'x'; file[n - 1] = L'e'; }
    const wchar_t *rest = GetCommandLineW();
    if (*rest == L'"') { rest++; while (*rest && *rest != L'"') rest++; if (*rest) rest++; } else while (*rest && *rest != L' ') rest++;
    lstrcpyW(line, L"\""); lstrcatW(line, file); lstrcatW(line, L"\"");
    if (lstrlenW(line) + lstrlenW(rest) < 32700) lstrcatW(line, rest);
    STARTUPINFOW s = { .cb = sizeof s, .dwFlags = STARTF_USESTDHANDLES, .hStdInput = GetStdHandle(STD_INPUT_HANDLE), .hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE), .hStdError = GetStdHandle(STD_ERROR_HANDLE) };
    PROCESS_INFORMATION p;
    if (CreateProcessW(file, line, NULL, NULL, TRUE, 0, NULL, NULL, &s, &p)) { WaitForSingleObject(p.hProcess, INFINITE); GetExitCodeProcess(p.hProcess, &code); }
    ExitProcess(code);
}
