/* SPDX-License-Identifier: MIT
   Adapted from Tekken 4 Online and T5DR Online, see ../NOTICE.txt.
   Wide paths, no console, never fall back to an interpreter on PATH. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include "profile.h"

#define CAP 32768
static wchar_t dir[CAP], py[CAP], script[CAP], plan[CAP], cmd[CAP];

static int fail(void) {
    MessageBoxW(NULL, L"Could not start " GAME_NAME L".\n"
                L"Extract the complete zip to a folder you can write to.",
                GAME_NAME, MB_ICONERROR);
    return 1;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR args, int show) {
    (void)inst; (void)prev; (void)show;
    DWORD n = GetModuleFileNameW(NULL, dir, CAP);
    if (n == 0 || n >= CAP) return fail();
    while (n && dir[n - 1] != L'\\') --n;
    dir[n] = 0;
    if (!n || n + 64 >= CAP) return fail();
    if (!SetEnvironmentVariableW(L"PS2L_GAME", GAME_ID)) return fail();
    swprintf_s(plan, CAP, L"%ls.ps2-update\\plan.json", dir);
    BOOL recover = GetFileAttributesW(plan) != INVALID_FILE_ATTRIBUTES;
    swprintf_s(py, CAP, L"%ls%lspython\\pythonw.exe", dir, recover ? L".ps2-update\\" : L"");
    swprintf_s(script, CAP, L"%ls%ls", dir,
               recover ? L".ps2-update\\updater.py" : L"launcher\\ps2_launcher.pyw");
    if (GetFileAttributesW(script) == INVALID_FILE_ATTRIBUTES) return fail();
    if (_snwprintf_s(cmd, CAP, _TRUNCATE, L"\"%ls\" -I -B \"%ls\" %ls",
                     py, script, recover ? L"--recover" : args) < 0)
        return fail();
    STARTUPINFOW si = {0};
    PROCESS_INFORMATION pi;
    si.cb = sizeof si;
    if (!CreateProcessW(py, cmd, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi))
        return fail();
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}
