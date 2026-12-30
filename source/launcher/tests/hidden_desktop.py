# SPDX-License-Identifier: MIT
"""Run a program on a Windows desktop of its own: its windows are never seen and never take the focus.

    code = run(["python", "-B", "script.py"], log="out.txt", env=..., cwd=..., timeout=300)

Used by the launcher's window tests and picture tool, so a test window cannot disturb whoever uses the PC.
Standard library only (ctypes). The process runs below normal priority.
"""
import ctypes
import os
import subprocess
import sys
from ctypes import wintypes


class STARTUPINFOW(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("lpReserved", wintypes.LPWSTR), ("lpDesktop", wintypes.LPWSTR),
                ("lpTitle", wintypes.LPWSTR), ("dwX", wintypes.DWORD), ("dwY", wintypes.DWORD),
                ("dwXSize", wintypes.DWORD), ("dwYSize", wintypes.DWORD), ("dwXCountChars", wintypes.DWORD),
                ("dwYCountChars", wintypes.DWORD), ("dwFillAttribute", wintypes.DWORD), ("dwFlags", wintypes.DWORD),
                ("wShowWindow", wintypes.WORD), ("cbReserved2", wintypes.WORD), ("lpReserved2", ctypes.c_void_p),
                ("hStdInput", wintypes.HANDLE), ("hStdOutput", wintypes.HANDLE), ("hStdError", wintypes.HANDLE)]


class PROCESS_INFORMATION(ctypes.Structure):
    _fields_ = [("hProcess", wintypes.HANDLE), ("hThread", wintypes.HANDLE), ("dwProcessId", wintypes.DWORD),
                ("dwThreadId", wintypes.DWORD)]


CREATE_UNICODE_ENVIRONMENT = 0x400
BELOW_NORMAL = 0x4000
CREATE_NO_WINDOW = 0x08000000
STARTF_USESTDHANDLES = 0x100
GENERIC_ALL = 0x10000000
WAIT_TIMEOUT = 0x102


def run(cmd, log=None, env=None, cwd=None, timeout=300, name=None):
    """Exit code of `cmd` (a list, or a command line as it is) run on a new desktop; output goes to the file `log`. 124 after `timeout` s
    (the process tree is then ended)."""
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    user32.CreateDesktopW.restype = wintypes.HANDLE
    user32.CreateDesktopW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR, ctypes.c_void_p, wintypes.DWORD,
                                      wintypes.DWORD, ctypes.c_void_p]
    kernel32.CreateProcessW.argtypes = [wintypes.LPCWSTR, wintypes.LPWSTR, ctypes.c_void_p, ctypes.c_void_p,
                                        wintypes.BOOL, wintypes.DWORD, ctypes.c_void_p, wintypes.LPCWSTR,
                                        ctypes.POINTER(STARTUPINFOW), ctypes.POINTER(PROCESS_INFORMATION)]
    kernel32.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
    kernel32.GetExitCodeProcess.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD)]
    kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
    user32.CloseDesktop.argtypes = [wintypes.HANDLE]
    name = name or "ps2l-test-%d" % os.getpid()
    desk = user32.CreateDesktopW(name, None, None, 0, GENERIC_ALL, None)
    if not desk:
        raise ctypes.WinError(ctypes.get_last_error())
    out = None
    try:
        si = STARTUPINFOW()
        si.cb = ctypes.sizeof(si)
        si.lpDesktop = name
        inherit = False
        if log:
            os.makedirs(os.path.dirname(os.path.abspath(log)), exist_ok=True)
            out = open(log, "wb")
            import msvcrt
            handle = msvcrt.get_osfhandle(out.fileno())
            os.set_handle_inheritable(handle, True)
            si.dwFlags |= STARTF_USESTDHANDLES
            si.hStdOutput = si.hStdError = handle
            inherit = True
        block = None
        if env is not None:
            block = ctypes.create_unicode_buffer("".join("%s=%s\0" % kv for kv in sorted(env.items())) + "\0")
        pi = PROCESS_INFORMATION()
        line = ctypes.create_unicode_buffer((cmd if isinstance(cmd, str) else subprocess.list2cmdline([str(c) for c in cmd])))
        if not kernel32.CreateProcessW(None, line, None, None, inherit,
                                       CREATE_UNICODE_ENVIRONMENT | BELOW_NORMAL | CREATE_NO_WINDOW,
                                       block, cwd, ctypes.byref(si), ctypes.byref(pi)):
            raise ctypes.WinError(ctypes.get_last_error())
        try:
            if kernel32.WaitForSingleObject(pi.hProcess, int(timeout * 1000)) == WAIT_TIMEOUT:
                subprocess.run(["taskkill", "/PID", str(pi.dwProcessId), "/T", "/F"], capture_output=True)
                kernel32.WaitForSingleObject(pi.hProcess, 10000)
                return 124
            code = wintypes.DWORD()
            kernel32.GetExitCodeProcess(pi.hProcess, ctypes.byref(code))
            return code.value
        finally:
            kernel32.CloseHandle(pi.hThread)
            kernel32.CloseHandle(pi.hProcess)
    finally:
        if out:
            out.close()
        user32.CloseDesktop(desk)


if __name__ == "__main__":
    log = sys.argv[1]
    sys.exit(run(sys.argv[2:], log=log, env=dict(os.environ)))
