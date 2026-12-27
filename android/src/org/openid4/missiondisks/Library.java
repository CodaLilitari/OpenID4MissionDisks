package org.openid4.missiondisks;

import android.content.ClipData;
import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/** Reads only documents returned by the picker or catalog filenames directly
 * inside the selected POWERDS folder. No recursive search or retained grant. */
final class Library {
    final List<DiskFiles.Disk> disks = new ArrayList<>();
    final DiskFiles files;
    private final ContentResolver resolver;

    Library(Context context) throws Exception {
        resolver = context.getContentResolver();
        try (InputStream in = context.getAssets().open("known-files.json")) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buffer = new byte[4096];
            int n;
            while ((n = in.read(buffer)) != -1) out.write(buffer, 0, n);
            JSONArray info = new JSONObject(out.toString(StandardCharsets.UTF_8.name())).getJSONArray("disks");
            for (int i = 0; i < info.length(); ++i) {
                JSONObject entry = info.getJSONObject(i);
                String name = entry.getString("title");
                disks.add(new DiskFiles.Disk(entry.getInt("disk"),
                        name.substring(name.indexOf(':') + 1).trim(), entry.getString("subtitle"),
                        entry.getString("filename"), entry.getInt("size"), entry.getString("sha256")));
            }
        }
        files = new DiskFiles(new File(context.getNoBackupFilesDir(), "disks"), disks);
    }

    Set<Integer> installed() {
        Set<Integer> result = new HashSet<>();
        for (DiskFiles.Disk disk : disks) {
            if (files.verified(disk)) result.add(disk.number);
        }
        return result;
    }

    private boolean knownName(String name) {
        for (DiskFiles.Disk disk : disks) if (disk.name.equalsIgnoreCase(name)) return true;
        return false;
    }

    private List<Uri> folder(Uri root) throws IOException {
        if (root == null || !"content".equals(root.getScheme()) || !DocumentsContract.isTreeUri(root)) {
            throw new IOException("Invalid folder");
        }
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(root,
                DocumentsContract.getTreeDocumentId(root));
        String[] columns = {Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE};
        List<Uri> found = new ArrayList<>();
        try (Cursor c = resolver.query(children, columns, null, null, null)) {
            if (c == null) throw new IOException("Folder unavailable");
            while (c.moveToNext() && found.size() < 64) {
                if (knownName(c.getString(1)) && !Document.MIME_TYPE_DIR.equals(c.getString(2))) {
                    found.add(DocumentsContract.buildDocumentUriUsingTree(root, c.getString(0)));
                }
            }
        }
        return found;
    }

    String importSelection(Intent selection, boolean tree) {
        List<Uri> candidates;
        try {
            if (tree) {
                candidates = folder(selection.getData());
            } else {
                candidates = new ArrayList<>();
                ClipData clips = selection.getClipData();
                if (clips == null) candidates.add(selection.getData());
                else {
                    if (clips.getItemCount() > 64) return "Choose up to 64 files at once.";
                    for (int i = 0; i < clips.getItemCount(); i++) candidates.add(clips.getItemAt(i).getUri());
                }
            }
        } catch (IOException | RuntimeException error) {
            return "Could not read that folder. Try selecting the .exe files instead.";
        }
        if (candidates.isEmpty()) return "No catalog files here. Choose POWERDS or select individual .exe files.";
        int unknown = 0, unreadable = 0;
        Set<Integer> imported = new HashSet<>();
        for (Uri uri : candidates) {
            if (uri == null || !"content".equals(uri.getScheme())) {
                ++unreadable;
                continue;
            }
            try (InputStream input = resolver.openInputStream(uri)) {
                if (input == null) throw new IOException("Missing stream");
                DiskFiles.Disk match = files.save(input);
                if (match == null) ++unknown;
                else imported.add(match.number);
            } catch (IOException | RuntimeException error) {
                ++unreadable;
            }
        }
        return "Verified " + imported.size() + (imported.size() == 1 ? " disk." : " disks.")
                + (unknown == 0 ? "" : " " + unknown + " did not match the catalog.")
                + (unreadable == 0 ? "" : " Could not read or save " + unreadable + ".");
    }
}
