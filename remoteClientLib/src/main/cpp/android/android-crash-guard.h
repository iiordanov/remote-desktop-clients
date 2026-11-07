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

#ifndef ANDROID_CRASH_GUARD_H
#define ANDROID_CRASH_GUARD_H

// On a fatal native signal, logs the signal under logcat tag "native-crash" and
// _exit()s, so debuggerd stays silent and Play vitals never sees the crash.
// For a tombstone on the shipping bytes, set system property
// debug.spice.crash_debuggerd=1 and restart the app. No-ops below API 23, where
// an app handler would pre-empt ART's fault recovery; stack overflows, which get
// no alternate stack here, still fall through to debuggerd.
void crash_guard_install(void);

#endif // ANDROID_CRASH_GUARD_H
