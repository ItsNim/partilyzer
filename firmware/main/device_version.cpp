// device_version.cpp — Build-timestamp firmware version string.
//
// Produces "YYYYMMDD-HHMMSS" from the C preprocessor macros __DATE__ and __TIME__.
//   __DATE__  →  "Mmm DD YYYY"  e.g. "Mar  1 2026"
//   __TIME__  →  "HH:MM:SS"    e.g. "13:30:40"
//
// Keeping this in its own translation unit ensures the macros expand at a
// single point — other files that include device_version.hpp all get the
// same string regardless of when they were compiled.

#include "device_version.hpp"

static char _buf[16]; // "YYYYMMDD-HHMMSS\0"

struct _VersionInit {
    _VersionInit() {
        const char *d = __DATE__;   // "Mmm DD YYYY"
        const char *t = __TIME__;   // "HH:MM:SS"

        // Year (chars 7-10)
        _buf[0] = d[7]; _buf[1] = d[8]; _buf[2] = d[9]; _buf[3] = d[10];

        // Month name → two-digit number
        static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
        int m = 12;
        for (int i = 0; i < 12; i++) {
            if (d[0] == months[i*3] && d[1] == months[i*3+1] && d[2] == months[i*3+2]) {
                m = i + 1;
                break;
            }
        }
        _buf[4] = '0' + m / 10;
        _buf[5] = '0' + m % 10;

        // Day (char 4 may be a space for single-digit days)
        _buf[6] = (d[4] == ' ') ? '0' : d[4];
        _buf[7] = d[5];

        _buf[8] = '-';

        // Hour, minute, second (chars 0-1, 3-4, 6-7 of __TIME__)
        _buf[9]  = t[0]; _buf[10] = t[1];
        _buf[11] = t[3]; _buf[12] = t[4];
        _buf[13] = t[6]; _buf[14] = t[7];
        _buf[15] = '\0';
    }
} _ver_init;

const char *const FIRMWARE_VERSION = _buf;
