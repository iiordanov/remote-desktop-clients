/**
 * Copyright (C) 2026 Morpheusly Inc.
 *
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This software is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307,
 * USA.
 */

#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/system_properties.h>
#include <time.h>
#include <unistd.h>

#include <android/log.h>

#include "android-crash-guard.h"

#define GUARD_TAG "native-crash"

static const int fatal_signals[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
#define N_FATAL_SIGNALS (int) (sizeof(fatal_signals) / sizeof(fatal_signals[0]))

static volatile sig_atomic_t crash_in_progress = 0;

static const char *signal_name(int sig) {
    switch (sig) {
        case SIGSEGV: return "SIGSEGV";
        case SIGBUS:  return "SIGBUS";
        case SIGILL:  return "SIGILL";
        case SIGFPE:  return "SIGFPE";
        case SIGABRT: return "SIGABRT";
        default:      return "SIGNAL?";
    }
}

static void crash_guard_handler(int sig, siginfo_t *info, void *ucontext) {
    (void) info;
    (void) ucontext;
    if (crash_in_progress) {
        _exit(2); // second death while the first is being recorded
    }
    crash_in_progress = 1;

    signal(SIGALRM, SIG_DFL);
    alarm(5); // watchdog: the logd call below can block on a mutex held at crash time
    __android_log_write(ANDROID_LOG_ERROR, GUARD_TAG, signal_name(sig));

    struct timespec drain = {0, 200 * 1000 * 1000};
    nanosleep(&drain, NULL); // let the stderr-to-logcat reader finish writing
    _exit(1);
}

static int read_property(const char *key, char *value) {
    value[0] = '\0';
    return __system_property_get(key, value);
}

void crash_guard_install(void) {
    char value[PROP_VALUE_MAX];

    read_property("ro.build.version.sdk", value);
    if (strtol(value, NULL, 10) < 23) {
        return;
    }

    if (read_property("debug.spice.crash_debuggerd", value) > 0 && strcmp(value, "1") == 0) {
        __android_log_print(ANDROID_LOG_INFO, GUARD_TAG,
                            "debuggerd opt-in active; crash guard not installed");
        return;
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    for (int i = 0; i < N_FATAL_SIGNALS; i++) {
        sigaddset(&sa.sa_mask, fatal_signals[i]);
    }
    sa.sa_sigaction = crash_guard_handler;
    sa.sa_flags = SA_SIGINFO;
    for (int i = 0; i < N_FATAL_SIGNALS; i++) {
        sigaction(fatal_signals[i], &sa, NULL);
    }
}
