// mock_gcov_exit.cpp — Converts SIGTERM into a clean exit() call.
//
// When pytest terminates the smoke binary via proc.terminate() (SIGTERM), the
// default signal handler calls _exit() which bypasses atexit() handlers — so
// gcov's __gcov_dump() never runs and no .gcda files are written.
//
// This constructor-priority shim installs a handler that calls exit(0) instead,
// which runs all atexit() handlers (including gcov's) before the process ends.
// It is harmless when coverage is not enabled.

#if defined(__linux__)
extern "C" {
#include <signal.h>
#include <stdlib.h>
}

static void sigterm_to_exit(int) { exit(0); }

__attribute__((constructor))
static void install_sigterm_handler()
{
    signal(SIGTERM, sigterm_to_exit);
}
#endif
