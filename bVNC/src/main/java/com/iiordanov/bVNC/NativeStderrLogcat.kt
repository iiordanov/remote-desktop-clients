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
            redirectStderrToLogcat()
        } catch (e: Throwable) {
            Log.w(TAG, "Could not redirect stderr to logcat", e)
        }
    }

    private fun redirectStderrToLogcat() {
        val (readEnd, writeEnd) = Os.pipe()
        try {
            Os.fcntlInt(readEnd, OsConstants.F_SETFD, OsConstants.FD_CLOEXEC)
            // O_NONBLOCK lands on the write end only: pipe ends are separate open file
            // descriptions, so the reader below still blocks. Set before dup2 so a
            // crashing thread can never block writing to fd 2.
            Os.fcntlInt(writeEnd, OsConstants.F_SETFL, OsConstants.O_NONBLOCK)
            Os.dup2(writeEnd, STDERR_FD)
            thread(name = TAG, isDaemon = true) {
                readPipeToLogcat(readEnd)
            }
        } catch (e: Throwable) {
            // Only reachable before the reader thread exists; readEnd is still ours.
            closeQuietly(readEnd)
            throw e
        } finally {
            closeQuietly(writeEnd)
        }
    }

    private fun closeQuietly(fd: FileDescriptor) {
        try {
            Os.close(fd)
        } catch (e: Throwable) {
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
