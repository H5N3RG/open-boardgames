/* Windows XP: Ersatz fuer zwei Funktionen ab Vista, die Bibliotheken der
 * Toolchain fest importieren (winpthreads: GetTickCount64; raylibs Bild- und
 * Tonlader: fopen_s). Ein fester Import einer fehlenden Funktion liesse die exe
 * unter XP gar nicht erst starten. Diese Datei stellt die Importeintraege
 * selbst bereit; der Linker nimmt sie statt der aus kernel32 und msvcrt.
 * Nur im 32-Bit-Build. */
#include <windows.h>

#include <errno.h>
#include <stdio.h>

/* Das Original, wo es existiert; unter XP der 32-Bit-Zaehler, um die
 * Ueberlaeufe (alle 49,7 Tage) erweitert. */
static ULONGLONG WINAPI tickCount64(void) {
    typedef ULONGLONG(WINAPI * TickCount64)(void);
    static TickCount64 real;
    static volatile LONG looked, high;
    static volatile DWORD last;
    if (!looked) {
        real = (TickCount64)(void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetTickCount64");
        looked = 1;
    }
    if (real) return real();
    DWORD now = GetTickCount();
    if (now < last) InterlockedIncrement(&high);
    last = now;
    return ((ULONGLONG)(DWORD)high << 32) | now;
}

static errno_t __cdecl fopenSecure(FILE** file, const char* name, const char* mode) {
    if (!file || !name || !mode) return EINVAL;
    *file = fopen(name, mode);
    return *file ? 0 : errno;
}

ULONGLONG(WINAPI* xpTickCount64)(void) __asm__("__imp__GetTickCount64@0") = tickCount64;
errno_t(__cdecl* xpFopenSecure)(FILE**, const char*, const char*) __asm__("__imp__fopen_s") = fopenSecure;
