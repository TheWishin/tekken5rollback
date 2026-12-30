/* SPDX-License-Identifier: GPL-3.0-or-later
 * Training builds only (tools/pgo/train.py), never in a player's game.dll: the DLL's entry point. LLVM's profile
 * runtime is linked in without a C start-up, so this writes the counters to
 * LLVM_PROFILE_FILE when the game ends. */
#include <stddef.h>
#include <stdint.h>

int __llvm_profile_write_file(void);
void __llvm_profile_initialize_file(void);
void *malloc(size_t);
void abort(void);
int _fileno(void *);
__declspec(dllimport) unsigned long __stdcall GetCurrentProcessId(void);

int __stdcall ps2g_train_entry(void *module, unsigned long reason, void *reserved) {
    (void)module;
    (void)reserved;
    if (reason == 0) {  // not earlier: the DLL's memcpy is the host's and arrives after loading
        __llvm_profile_initialize_file();
        __llvm_profile_write_file();
    }
    return 1;
}

/* What the profile runtime takes from the static part of the C runtime. */
uintptr_t __security_cookie = 0x2B992DDFA232ull;
void __security_check_cookie(uintptr_t c) { if (c != __security_cookie) abort(); }
int getpid(void) { return (int)GetCurrentProcessId(); }
int fileno(void *f) { return _fileno(f); }
char *strdup(const char *s) {
    size_t n = 0;
    while (s[n]) n++;
    char *d = (char *)malloc(n + 1);
    if (d) for (size_t i = 0; i <= n; i++) d[i] = s[i];
    return d;
}
char *strchr(const char *s, int c) {
    for (;; s++) {
        if (*s == (char)c) return (char *)s;
        if (!*s) return 0;
    }
}
char *strrchr(const char *s, int c) {
    const char *last = 0;
    for (;; s++) {
        if (*s == (char)c) last = s;
        if (!*s) return (char *)last;
    }
}
