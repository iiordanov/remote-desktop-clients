package com.iiordanov.bVNC

import android.system.ErrnoException
import android.system.Os
import android.system.OsConstants
import android.util.Log
import java.io.FileDescriptor
import kotlin.concurrent.thread

/**
 * Routes the process's stderr into logcat under "native-stderr"; on Android,
 * stderr output otherwise disappears. glib's g_error and C++ terminate print the
 * abort cause there just before the process dies.
 */
object NativeStderrLogcat {
    private const val TAG = "native-stderr"
    private const val STDERR_FD = 2

    @JvmStatic
    fun install() {
        try {
            val pipe = Os.pipe()
            Os.fcntlInt(pipe[0], OsConstants.F_SETFD, OsConstants.FD_CLOEXEC)
            // A crashing thread must never block on a full pipe; set before dup2 so
            // fd 2 is born non-blocking, and start the reader only once the redirect
            // is fully in place so a mid-way failure leaks no thread or write-end fd.
            Os.fcntlInt(pipe[1], OsConstants.F_SETFL, OsConstants.O_NONBLOCK)
            Os.dup2(pipe[1], STDERR_FD)
            thread(name = TAG, isDaemon = true) {
                readPipeToLogcat(pipe[0])
            }
            Os.close(pipe[1])
        } catch (e: Exception) {
            Log.w(TAG, "Could not redirect stderr to logcat", e)
        }
    }

    private fun readPipeToLogcat(readEnd: FileDescriptor) {
        val buffer = ByteArray(1024)
        while (true) {
            val len = try {
                Os.read(readEnd, buffer, 0, buffer.size)
            } catch (e: ErrnoException) {
                if (e.errno != OsConstants.EINTR) return
                continue
            } catch (e: InterruptedException) {
                return
            }
            if (len == 0) return
            Log.e(TAG, String(buffer, 0, len))
        }
    }
}
