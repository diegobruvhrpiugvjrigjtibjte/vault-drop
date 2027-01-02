package com.vaultsemplice.drop;

import android.content.ContentResolver;
import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.provider.OpenableColumns;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayDeque;
import java.util.List;
import java.util.UUID;

/** The files of Android seen by the core: an address, a name, a size. They are read where they are, without copies. */
final class Found {
    private static JSONObject item(Context c, Uri u, String path, String type, long size, long time) {
        String from = u.toString();
        try (ParcelFileDescriptor p = c.getContentResolver().openFileDescriptor(u, "r")) {
            if (p == null) return null;
            long real = p.getStatSize();
            boolean seek = true;
            try { Os.lseek(p.getFileDescriptor(), 0, OsConstants.SEEK_SET); } catch (ErrnoException e) { seek = false; }
            if (seek && real >= 0) size = real;
            else { File f = copy(c, u); from = f.getPath(); size = f.length(); }  // it arrives from the internet, a piece at a time: first it is kept here
        } catch (IOException | RuntimeException e) {
            try { File f = copy(c, u); from = f.getPath(); size = f.length(); } catch (IOException | RuntimeException x) { return null; }
        }
        JSONObject o = new JSONObject();
        Core.put(o, "path", path); Core.put(o, "from", from); Core.put(o, "type", type == null ? "" : type); Core.put(o, "size", size); Core.put(o, "time", time);
        return o;
    }
    private static File copy(Context c, Uri u) throws IOException {
        File f = new File(new File(c.getCacheDir(), "shared"), UUID.randomUUID().toString());
        Files.createDirectories(f.getParentFile().toPath());
        try (InputStream in = c.getContentResolver().openInputStream(u)) { if (in == null) throw new IOException(); Files.copy(in, f.toPath()); }
        return f;
    }
    static JSONArray files(Context c, List<Uri> all) {
        JSONArray out = new JSONArray();
        ContentResolver r = c.getContentResolver();
        for (Uri u : all) {
            if (!ContentResolver.SCHEME_CONTENT.equals(u.getScheme())) continue;  // never a path chosen by another app
            String name = null;
            long size = 0, time = 0;
            try (Cursor q = r.query(u, null, null, null, null)) {
                if (q != null && q.moveToFirst()) {
                    int n = q.getColumnIndex(OpenableColumns.DISPLAY_NAME), s = q.getColumnIndex(OpenableColumns.SIZE), t = q.getColumnIndex(Document.COLUMN_LAST_MODIFIED);
                    if (n >= 0) name = q.getString(n);
                    if (s >= 0) size = q.getLong(s);
                    if (t >= 0) time = q.getLong(t);
                }
            } catch (RuntimeException e) { /* it may still be read */ }
            if (name == null || name.isEmpty()) name = u.getLastPathSegment() == null ? "file" : u.getLastPathSegment();
            JSONObject o = item(c, u, name.replace('/', '_'), r.getType(u), size, time);
            if (o != null) out.put(o);
        }
        return out;
    }
    /** A folder with everything inside, as it was. */
    static JSONArray folder(Context c, Uri tree) {
        JSONArray out = new JSONArray();
        String root = DocumentsContract.getTreeDocumentId(tree), top = "folder";
        String[] what = {Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE, Document.COLUMN_LAST_MODIFIED};
        try (Cursor q = c.getContentResolver().query(DocumentsContract.buildDocumentUriUsingTree(tree, root), what, null, null, null)) { if (q != null && q.moveToFirst()) top = q.getString(1); } catch (RuntimeException e) { /* without a name */ }
        ArrayDeque<String[]> left = new ArrayDeque<>();
        left.add(new String[]{root, top == null ? "folder" : top.replace('/', '_')});
        while (!left.isEmpty() && out.length() < 20000) {
            String[] now = left.poll();
            try (Cursor q = c.getContentResolver().query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, now[0]), what, null, null, null)) {
                while (q != null && q.moveToNext() && out.length() < 20000) {
                    String path = now[1] + "/" + String.valueOf(q.getString(1)).replace('/', '_');
                    if (Document.MIME_TYPE_DIR.equals(q.getString(2))) { left.add(new String[]{q.getString(0), path}); continue; }
                    JSONObject o = item(c, DocumentsContract.buildDocumentUriUsingTree(tree, q.getString(0)), path, q.getString(2), q.getLong(3), q.getLong(4));
                    if (o != null) out.put(o);
                }
            } catch (RuntimeException e) { /* a folder that cannot be read is left out */ }
        }
        return out;
    }
    static String text(Context c, Uri u) {
        try (InputStream in = c.getContentResolver().openInputStream(u)) {
            if (in == null) return null;
            ByteArrayOutputStream o = new ByteArrayOutputStream();
            byte[] b = new byte[8192];
            for (int n; (n = in.read(b)) > 0;) { o.write(b, 0, n); if (o.size() > 60000) return null; }
            return o.toString(StandardCharsets.UTF_8.name());
        } catch (IOException | RuntimeException e) { return null; }
    }
}
