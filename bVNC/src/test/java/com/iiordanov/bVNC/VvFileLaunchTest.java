package com.iiordanov.bVNC;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertThrows;

import android.content.Context;
import android.content.Intent;
import android.net.Uri;

import com.iiordanov.bVNC.protocol.GettingConnectionSettingsException;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.RuntimeEnvironment;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/**
 * Launching a .vv file through a VIEW intent: a readable file:// target must be
 * accepted, while a missing one must still raise the obtain-failure error.
 */
@RunWith(RobolectricTestRunner.class)
public class VvFileLaunchTest {

    @Rule
    public final TemporaryFolder folder = new TemporaryFolder();

    private String retrieve(Uri uri) throws Exception {
        Context context = RuntimeEnvironment.getApplication();
        Intent intent = new Intent(Intent.ACTION_VIEW, uri);
        return AbstractConnectionBean.retrieveConfigFileFromIntent(
                intent, folder.getRoot().getAbsolutePath(), context, new Object());
    }

    @Test
    public void fileSchemeLaunchOfAnExistingVvFileReturnsItsPath() throws Exception {
        File vv = folder.newFile("remote.vv");
        Files.write(vv.toPath(),
                "[virt-viewer]\nhost=example\nport=5900\n".getBytes(StandardCharsets.UTF_8));
        assertEquals(vv.getAbsolutePath(), retrieve(Uri.fromFile(vv)));
    }

    @Test
    public void fileSchemeLaunchOfAMissingVvFileThrows() throws Exception {
        Uri missing = Uri.fromFile(new File(folder.getRoot(), "absent.vv"));
        assertThrows(GettingConnectionSettingsException.class, () -> retrieve(missing));
    }
}
