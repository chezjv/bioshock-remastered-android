package ch.plum.bioshockremastered;

import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.os.StatFs;
import android.provider.DocumentsContract;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * Copies the player's own BioShock Remastered (PC DX11) installation into the app's storage.
 *
 * The APK carries zero game data: Build/Final/BioshockHD.exe, its bundled Win32 DLLs
 * (fmodex.dll, bink2w32.dll, amd_ags_x86.dll), Build/Final/ShaderCache.pcs11, Build/Final/*.ini,
 * Build/Final/BakedScripts/, ContentBaked/, and ShaderCache/ are imported from the player's own copy
 * (folder via SAF or ZIP/ZIP64 archive). Redistributables are skipped.
 * Files that already exist with matching size are preserved so interrupted imports resume.
 */
final class GameImporter {
    static final String MARKER = ".import-ok";

    interface Progress { void update(String file, long done, long total, long bytesPerSecond); }

    static final class Result {
        final boolean ok; final String message; final int files; final long bytes;
        Result(boolean ok, String message, int files, long bytes) {
            this.ok = ok; this.message = message; this.files = files; this.bytes = bytes;
        }
    }

    private final ContentResolver cr;
    private final File dest;
    private final Progress progress;
    private volatile boolean cancelled;
    private long done, total, t0, lastUi;
    private final byte[] buf = new byte[1 << 20];

    GameImporter(ContentResolver cr, File dest, Progress progress) {
        this.cr = cr; this.dest = dest; this.progress = progress;
    }
    void cancel() { cancelled = true; }

    /** Is "rel" (forward slashes, relative to the game root) needed by BioShock Remastered? */
    static boolean wanted(String rel) {
        String l = rel.toLowerCase(Locale.ROOT);
        if (l.contains("..") || l.endsWith("/")) return false;
        if (l.startsWith("contentbaked/")) return true;
        if (l.startsWith("shadercache/")) return true;
        if (l.startsWith("build/final/")) {
            if (l.endsWith(".pdb") || l.endsWith(".dmp")) return false;
            return true;
        }
        return false;
    }

    static File findCaseInsensitive(File parent, String name) {
        File direct = new File(parent, name);
        if (direct.exists()) return direct;
        String[] list = parent.list();
        if (list != null) {
            for (String e : list) {
                if (e.equalsIgnoreCase(name)) return new File(parent, e);
            }
        }
        return direct;
    }

    static File exeFile(File dir) {
        File build = findCaseInsensitive(dir, "Build");
        File fin = findCaseInsensitive(build, "Final");
        return findCaseInsensitive(fin, "BioshockHD.exe");
    }

    static boolean installed(File dir) {
        File exe = exeFile(dir);
        if (!exe.isFile()) return false;
        File fin = exe.getParentFile();
        File fmod = fin != null ? findCaseInsensitive(fin, "fmodex.dll") : new File(dir, "missing");
        File cb = findCaseInsensitive(dir, "ContentBaked");
        File pc = findCaseInsensitive(cb, "pc");
        return fmod.isFile() && pc.isDirectory();
    }

    static long freeBytes(File dir) {
        dir.mkdirs();
        StatFs s = new StatFs(dir.getAbsolutePath());
        return s.getAvailableBytes();
    }

    // ------------------------------------------------------------------ folder (SAF tree)
    private static final class Doc { String id, rel; long size; }

    private List<Doc> list(Uri tree, String docId, String rel, int depth, List<Doc> out) {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, docId);
        try (Cursor c = cr.query(children, new String[] {
                DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE, DocumentsContract.Document.COLUMN_SIZE }, null, null, null)) {
            if (c == null) return out;
            while (c.moveToNext()) {
                if (cancelled) return out;
                String id = c.getString(0), name = c.getString(1), mime = c.getString(2);
                String r = rel.isEmpty() ? name : rel + "/" + name;
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    String low = name.toLowerCase(Locale.ROOT);
                    if (low.equals("redist") || low.equals("_commonredist")) continue;
                    if (depth < 8) list(tree, id, r, depth + 1, out);
                } else {
                    Doc d = new Doc(); d.id = id; d.rel = r; d.size = c.isNull(3) ? 0 : c.getLong(3);
                    out.add(d);
                }
            }
        }
        return out;
    }

    Result importTree(Uri tree) {
        try {
            String rootId = DocumentsContract.getTreeDocumentId(tree);
            List<Doc> all = list(tree, rootId, "", 0, new ArrayList<>());
            if (cancelled) return new Result(false, S.t(R.string.imp_cancelled), 0, 0);
            String prefix = findPrefix(all);
            if (prefix == null) return new Result(false, S.t(R.string.imp_no_exe_dir), 0, 0);
            List<Doc> files = new ArrayList<>();
            total = 0;
            for (Doc d : all) {
                if (!d.rel.startsWith(prefix)) continue;
                String rel = d.rel.substring(prefix.length());
                if (!wanted(rel)) continue;
                d.rel = rel; files.add(d); total += d.size;
            }
            files.sort((a, b) -> Boolean.compare(
                    !a.rel.equalsIgnoreCase("build/final/bioshockhd.exe"),
                    !b.rel.equalsIgnoreCase("build/final/bioshockhd.exe")));
            long need = 0;
            for (Doc d : files) {
                File f = new File(dest, d.rel);
                if (!(f.isFile() && f.length() == d.size)) need += d.size;
            }
            if (need > freeBytes(dest) - (250L << 20))
                return new Result(false, S.f(R.string.imp_no_space, need / 1e9, freeBytes(dest) / 1e9), 0, 0);
            t0 = System.nanoTime(); done = 0;
            int n = 0;
            for (Doc d : files) {
                if (cancelled) return new Result(false, S.t(R.string.imp_cancelled), n, done);
                File out = new File(dest, d.rel);
                if (out.isFile() && out.length() == d.size) { done += d.size; tick(d.rel); n++; continue; }
                try (InputStream in = cr.openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, d.id))) {
                    copy(in, out, d.rel);
                }
                n++;
            }
            return finish(n);
        } catch (Exception e) {
            return new Result(false, S.f(R.string.imp_failed, String.valueOf(e.getMessage())), 0, done);
        }
    }

    private static String findPrefix(List<Doc> all) {
        String best = null;
        final String needle = "build/final/bioshockhd.exe";
        for (Doc d : all) {
            String l = d.rel.toLowerCase(Locale.ROOT);
            if (l.equals(needle) || l.endsWith("/" + needle)) {
                String p = d.rel.substring(0, d.rel.length() - needle.length());
                if (best == null || p.length() < best.length()) best = p;
            }
        }
        return best;
    }

    // ------------------------------------------------------------------ ZIP / ZIP64
    Result importZip(Uri zip, long zipSize) {
        try {
            total = zipSize > 0 ? zipSize : 0;
            if (zipSize > freeBytes(dest) - (250L << 20))
                return new Result(false, S.f(R.string.imp_no_space, zipSize / 1e9, freeBytes(dest) / 1e9), 0, 0);
            t0 = System.nanoTime(); done = 0;
            int n = 0; boolean sawExe = false;
            CountingStream counted;
            try (InputStream raw = cr.openInputStream(zip)) {
                counted = new CountingStream(new java.io.BufferedInputStream(raw, 1 << 20));
                try (ZipInputStream zin = new ZipInputStream(counted)) {
                    ZipEntry e;
                    while ((e = zin.getNextEntry()) != null) {
                        if (cancelled) return new Result(false, S.t(R.string.imp_cancelled), n, done);
                        if (e.isDirectory()) continue;
                        String rel = strip(e.getName().replace('\\', '/'));
                        if (rel == null || !wanted(rel)) continue;
                        File out = new File(dest, rel);
                        if (out.isFile() && e.getSize() >= 0 && out.length() == e.getSize()) { n++; continue; }
                        copyZip(zin, out, rel, counted);
                        n++;
                        if (rel.equalsIgnoreCase("build/final/bioshockhd.exe")) sawExe = true;
                    }
                }
            }
            if (!sawExe && !exeFile(dest).isFile())
                return new Result(false, S.t(R.string.imp_no_exe_zip), n, done);
            return finish(n);
        } catch (Exception e) {
            return new Result(false, S.f(R.string.imp_failed, String.valueOf(e.getMessage())), 0, done);
        }
    }

    private static String strip(String name) {
        String s = name;
        while (true) {
            String first = s.contains("/") ? s.substring(0, s.indexOf('/')) : s;
            String l = first.toLowerCase(Locale.ROOT);
            if (l.equals("build") || l.equals("contentbaked") || l.equals("shadercache")) return s;
            if (!s.contains("/")) return null;
            s = s.substring(s.indexOf('/') + 1);
        }
    }

    private static final class CountingStream extends java.io.FilterInputStream {
        long count;
        CountingStream(InputStream in) { super(in); }
        @Override public int read() throws IOException { int r = super.read(); if (r >= 0) count++; return r; }
        @Override public int read(byte[] b, int o, int l) throws IOException { int r = super.read(b, o, l); if (r > 0) count += r; return r; }
        @Override public long skip(long n) throws IOException { long r = super.skip(n); if (r > 0) count += r; return r; }
    }

    private void copy(InputStream in, File out, String rel) throws IOException {
        out.getParentFile().mkdirs();
        File part = new File(out.getPath() + ".part");
        try (OutputStream o = new FileOutputStream(part)) {
            int k;
            while ((k = in.read(buf)) > 0) {
                if (cancelled) throw new IOException(S.t(R.string.imp_cancelled));
                o.write(buf, 0, k); done += k; tick(rel);
            }
        }
        if (!part.renameTo(out)) { out.delete(); if (!part.renameTo(out)) throw new IOException("cannot write " + out); }
    }

    private void copyZip(ZipInputStream in, File out, String rel, CountingStream counted) throws IOException {
        out.getParentFile().mkdirs();
        File part = new File(out.getPath() + ".part");
        try (OutputStream o = new FileOutputStream(part)) {
            int k;
            while ((k = in.read(buf)) > 0) {
                if (cancelled) throw new IOException(S.t(R.string.imp_cancelled));
                o.write(buf, 0, k); done = counted.count; tick(rel);
            }
        }
        if (!part.renameTo(out)) { out.delete(); if (!part.renameTo(out)) throw new IOException("cannot write " + out); }
    }

    private void tick(String rel) {
        long now = System.nanoTime();
        if (now - lastUi < 150_000_000L && done < total) return;
        lastUi = now;
        double s = (now - t0) / 1e9;
        progress.update(rel, done, total, s > 0.5 ? (long) (done / s) : 0);
    }

    private Result finish(int n) throws IOException {
        if (!installed(dest)) return new Result(false, S.t(R.string.imp_incomplete), n, done);
        try (FileOutputStream o = new FileOutputStream(new File(dest, MARKER))) {
            o.write(("files=" + n + "\nbytes=" + done + "\n").getBytes("UTF-8"));
        }
        return new Result(true, S.f(R.string.imp_done, n, done / 1e9), n, done);
    }
}
