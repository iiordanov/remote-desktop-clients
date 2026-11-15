package com.iiordanov.bVNC.dialogs;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;
import static org.mockito.ArgumentMatchers.any;
import static org.mockito.ArgumentMatchers.anyString;
import static org.mockito.Mockito.mock;
import static org.mockito.Mockito.verify;
import static org.mockito.Mockito.when;

import android.database.Cursor;

import com.iiordanov.bVNC.input.MetaKeyBean;

import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.mockito.ArgumentCaptor;
import org.robolectric.RobolectricTestRunner;

import java.util.ArrayList;
import java.util.Locale;

/**
 * Meta-key queries against rows whose ids reach four digits must stay valid SQL: a
 * long id interpolated into the statement text gets locale-grouped ("1,234") and
 * aborts the query, while a bound parameter returns the row at any size.
 */
@RunWith(RobolectricTestRunner.class)
public class MetaKeyDialogIdOverThousandTest {

    private static final long SMALL_ID = 123L;
    private static final long LARGE_ID = 1234L;

    private android.database.sqlite.SQLiteDatabase engine;

    @Before
    public void setUp() {
        Locale.setDefault(Locale.US);
        engine = android.database.sqlite.SQLiteDatabase.create(null);
        engine.execSQL(MetaKeyBean.GEN_CREATE);
        insertKey(SMALL_ID);
        insertKey(LARGE_ID);
    }

    @After
    public void tearDown() {
        engine.close();
    }

    private void insertKey(long id) {
        engine.execSQL("INSERT INTO META_KEY (_id, METALISTID, KEYDESC, METAFLAGS, MOUSECLICK, MOUSEBUTTONS, KEYSYM, SHORTCUT) VALUES ("
                + id + ", " + id + ", 'Ctrl-Alt-Del', 0, 0, 0, 0, NULL)");
    }

    @Test
    public void keysForThreeDigitIdAreReturned() {
        queryReturnsRow(MetaKeyBean.GEN_FIELD__ID, SMALL_ID, false);
    }

    @Test
    public void keysForFourDigitKeyIdAreReturned() {
        queryReturnsRow(MetaKeyBean.GEN_FIELD__ID, LARGE_ID, false);
    }

    @Test
    public void keysForFourDigitListIdAreReturned() {
        queryReturnsRow(MetaKeyBean.GEN_FIELD_METALISTID, LARGE_ID, true);
    }

    private void queryReturnsRow(String field, long id, boolean orderByDescending) {
        net.sqlcipher.database.SQLiteDatabase db = mock(net.sqlcipher.database.SQLiteDatabase.class);
        when(db.rawQuery(anyString(), any(String[].class)))
                .thenReturn(mock(net.sqlcipher.Cursor.class));

        MetaKeyDialog.populateKeysInListWhereFieldMatchesValue(
                db, new ArrayList<>(), field, id, orderByDescending);

        ArgumentCaptor<String> statement = ArgumentCaptor.forClass(String.class);
        ArgumentCaptor<String[]> bindArgs = ArgumentCaptor.forClass(String[].class);
        verify(db).rawQuery(statement.capture(), bindArgs.capture());

        try (Cursor rows = engine.rawQuery(statement.getValue(), bindArgs.getValue())) {
            assertTrue("row not found for id " + id + "; statement was: " + statement.getValue(),
                    rows.moveToFirst());
            assertEquals(id, rows.getLong(rows.getColumnIndexOrThrow(field)));
        }
    }
}
