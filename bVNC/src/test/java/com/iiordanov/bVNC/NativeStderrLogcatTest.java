package com.iiordanov.bVNC;

import static org.mockito.ArgumentMatchers.any;
import static org.mockito.ArgumentMatchers.anyInt;
import static org.mockito.Mockito.mockStatic;
import static org.mockito.Mockito.never;

import android.system.Os;
import android.util.Log;

import org.junit.Test;
import org.mockito.MockedStatic;

import java.io.FileDescriptor;

/**
 * install() runs from App.onCreate: a failure inside it must never reach the
 * process (stock Android 9-11 runtimes lack Os.fcntlInt, making its call site
 * throw NoSuchMethodError), and it must leave no pipe fds behind.
 */
public class NativeStderrLogcatTest {

    @Test
    public void missingFcntlIntDoesNotAbortAppStartup() {
        FileDescriptor readEnd = new FileDescriptor();
        FileDescriptor writeEnd = new FileDescriptor();
        try (MockedStatic<Os> os = mockStatic(Os.class);
             MockedStatic<Log> log = mockStatic(Log.class)) {
            os.when(Os::pipe).thenReturn(new FileDescriptor[]{readEnd, writeEnd});
            os.when(() -> Os.fcntlInt(any(), anyInt(), anyInt()))
                    .thenThrow(new NoSuchMethodError("android.system.Os.fcntlInt [int,java.io.FileDescriptor,int,int]"));

            NativeStderrLogcat.install();

            os.verify(() -> Os.close(readEnd));
            os.verify(() -> Os.close(writeEnd));
            os.verify(() -> Os.dup2(any(), anyInt()), never());
        }
    }

    @Test
    public void dup2FailureClosesBothPipeEndsAndDoesNotThrow() {
        FileDescriptor readEnd = new FileDescriptor();
        FileDescriptor writeEnd = new FileDescriptor();
        try (MockedStatic<Os> os = mockStatic(Os.class);
             MockedStatic<Log> log = mockStatic(Log.class)) {
            os.when(Os::pipe).thenReturn(new FileDescriptor[]{readEnd, writeEnd});
            os.when(() -> Os.dup2(any(), anyInt()))
                    .thenThrow(new android.system.ErrnoException("dup2", android.system.OsConstants.EBADF));

            NativeStderrLogcat.install();

            os.verify(() -> Os.close(readEnd));
            os.verify(() -> Os.close(writeEnd));
            os.verify(() -> Os.read(any(), any(), anyInt(), anyInt()), never());
        }
    }

    @Test
    public void fcntlIntSuccessRedirectsStandardError() {
        FileDescriptor readEnd = new FileDescriptor();
        FileDescriptor writeEnd = new FileDescriptor();
        try (MockedStatic<Os> os = mockStatic(Os.class);
             MockedStatic<Log> log = mockStatic(Log.class)) {
            os.when(Os::pipe).thenReturn(new FileDescriptor[]{readEnd, writeEnd});
            os.when(() -> Os.read(any(), any(), anyInt(), anyInt())).thenReturn(0);

            NativeStderrLogcat.install();

            os.verify(() -> Os.dup2(writeEnd, 2));
            os.verify(() -> Os.close(writeEnd));
        }
    }
}
