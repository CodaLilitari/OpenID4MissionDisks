package org.openid4.missiondisks;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.res.ColorStateList;
import android.content.res.Configuration;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.os.Bundle;
import android.text.TextUtils;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.util.Collections;
import java.util.Locale;
import java.util.Set;
import java.util.TreeSet;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

import static android.view.ViewGroup.LayoutParams.MATCH_PARENT;
import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;

public final class MissionActivity extends Activity {
    static final int FOLDER = 3, DOCUMENTS = 4, PACK = 5;
    private static final int INK = 0xff09131b, PANEL = 0xff102331, PAPER = 0xffedf6f8;
    private static final int GREEN = 0xff6ce9be, MUTED = 0xffa3b9c8, STROKE = 0xff2c4453;
    private static final Typeface MONO = Typeface.create("monospace", Typeface.BOLD);
    private static final Typeface BOLD = Typeface.create("sans-serif-medium", Typeface.NORMAL);
    private final ExecutorService storage = Executors.newSingleThreadExecutor();
    private final ExecutorService playback = Executors.newSingleThreadExecutor();
    private Library library;
    private HdPack hdPack;
    private boolean hdTextures, hdAudio, usePack;
    private Set<Integer> available = Collections.emptySet();
    private boolean busy, resumed, muted, pad, waiting;
    private LinearLayout toolbar;
    private TextView caption, status;
    private String message;
    private int selected;
    private PlayerSession session;
    private StageView screen;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        muted = getPreferences(MODE_PRIVATE).getBoolean("muted", false);
        pad = getPreferences(MODE_PRIVATE).getBoolean("pad", false);
        hdPack = new HdPack(getNoBackupFilesDir());
        hdTextures = getPreferences(MODE_PRIVATE).getBoolean("hdTextures", false);
        hdAudio = getPreferences(MODE_PRIVATE).getBoolean("hdAudio", false);
        usePack = getPreferences(MODE_PRIVATE).getBoolean("usePack", false) && hdPack.file.isFile();
        try {
            library = new Library(this);
        } catch (Exception e) {
            setContentView(text("Could not open the disk catalog.", 18, PAPER, BOLD));
            return;
        }
        refresh(null, false);
    }

    private int dp(int n) { return Math.round(n * getResources().getDisplayMetrics().density); }

    private LinearLayout column() {
        LinearLayout v = new LinearLayout(this);
        v.setOrientation(LinearLayout.VERTICAL);
        return v;
    }

    private LinearLayout row() {
        LinearLayout v = new LinearLayout(this);
        v.setGravity(Gravity.CENTER_VERTICAL);
        return v;
    }

    private TextView text(String label, int size, int color, Typeface face) {
        TextView v = new TextView(this);
        v.setText(label);
        v.setTextSize(size);
        v.setTextColor(color);
        v.setTypeface(face);
        v.setIncludeFontPadding(false);
        return v;
    }

    private void fill(LinearLayout parent, View child) {
        parent.addView(child, new LinearLayout.LayoutParams(0, WRAP_CONTENT, 1));
    }

    private void skin(View view, int background, int border) {
        GradientDrawable tile = new GradientDrawable();
        tile.setCornerRadius(dp(10));
        tile.setColor(background);
        tile.setStroke(dp(1), border);
        view.setBackground(new RippleDrawable(ColorStateList.valueOf(0x454d94a0), tile, null));
    }

    private TextView button(String label, boolean primary, View.OnClickListener listener) {
        TextView v = text(label, 14, primary ? INK : GREEN, BOLD);
        v.setGravity(Gravity.CENTER);
        v.setMinHeight(dp(48));
        v.setMinWidth(dp(48));
        v.setPadding(dp(9), dp(6), dp(9), dp(6));
        skin(v, primary ? GREEN : PANEL, primary ? GREEN : STROKE);
        v.setFocusable(true);
        v.setAccessibilityDelegate(new View.AccessibilityDelegate() {
            @Override public void onInitializeAccessibilityNodeInfo(View host,
                    android.view.accessibility.AccessibilityNodeInfo info) {
                super.onInitializeAccessibilityNodeInfo(host, info);
                info.setClassName("android.widget.Button");
            }
        });
        v.setOnClickListener(listener);
        return v;
    }

    private void gap(LinearLayout parent, int size) {
        parent.addView(new View(this), dp(size), dp(size));
    }

    private View diskCard(DiskFiles.Disk disk) {
        boolean ready = available.contains(disk.number);
        LinearLayout tile = row();
        tile.setPadding(dp(12), dp(12), dp(12), dp(12));
        tile.setMinimumHeight(dp(72));
        skin(tile, ready ? PANEL : 0xff0e1c26, ready ? 0xff315e56 : 0xff203440);
        TextView number = text(String.format(Locale.ROOT, "%02d", disk.number), 18,
                ready ? GREEN : MUTED, MONO);
        tile.addView(number);
        gap(tile, 14);
        LinearLayout lines = column();
        lines.addView(text(disk.title, 16, ready ? PAPER : MUTED, BOLD));
        gap(lines, 4);
        lines.addView(text(ready ? disk.subtitle : disk.name, 13, MUTED, Typeface.DEFAULT));
        fill(tile, lines);
        gap(tile, 6);
        tile.addView(text(ready ? "PLAY" : "ADD", 12, ready ? GREEN : MUTED, MONO));
        tile.setContentDescription("Disk " + disk.number + ", " + disk.title + (ready ? ", play" : ", add file"));
        tile.setEnabled(!busy);
        tile.setFocusable(!busy);
        if (!busy) tile.setOnClickListener(view -> {
            if (ready) startDisk(disk);
            else choose(false);
        });
        return tile;
    }

    private void hub() {
        if (library == null || isDestroyed()) return;
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        selected = 0;
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(INK);
        LinearLayout body = column();
        int margin = dp(18);
        body.setPadding(margin, margin, margin, margin);
        scroll.addView(body, new ScrollView.LayoutParams(MATCH_PARENT, WRAP_CONTENT));
        boolean setup = available.isEmpty();
        if (setup) body.addView(new OrbitView(this), MATCH_PARENT, dp(106));
        LinearLayout header = row();
        LinearLayout heading = column();
        TextView brand = text(setup ? "OPEN ID4   /   SETUP" : "OPEN ID4", 12, GREEN, MONO);
        brand.setLetterSpacing(0.2f);
        heading.addView(brand);
        gap(heading, 4);
        heading.addView(text("Mission Disks", 28, PAPER, BOLD));
        fill(header, heading);
        header.addView(text(available.size() + " / " + library.disks.size() + " READY", 13, GREEN, MONO));
        body.addView(header);
        gap(body, 12);
        String hint = message;
        if (busy && hint == null) hint = "Checking disk files…";
        if (hint == null) hint = setup
                ? "Start with one original disk or the full set. Artwork and sound are extracted on this device."
                : "Tap a disk to play. Use a fresh tap for each opening card.";
        status = text(hint, 14, MUTED, Typeface.DEFAULT);
        status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        body.addView(status);
        gap(body, 14);
        LinearLayout actions = row();
        TextView folder = button("Open folder", true, view -> choose(true));
        TextView files = button("Add files", false, view -> choose(false));
        for (View v : new View[]{folder, files}) {
            v.setEnabled(!busy);
            v.setAlpha(busy ? 0.45f : 1f);
        }
        fill(actions, folder);
        gap(actions, 10);
        fill(actions, files);
        if (!setup) {
            body.addView(actions);
            gap(body, 8);
        }
        String mode = hdTextures ? (hdAudio ? "2×  ·  48 kHz" : "2×") : (hdAudio ? "48 kHz" : "Original");
        if (usePack && (hdTextures || hdAudio)) mode += "  +  pack";
        TextView settings = button("Picture & sound   ·   " + mode, false, view -> enhancements());
        settings.setEnabled(!busy);
        settings.setAlpha(busy ? 0.45f : 1f);
        if (setup) {
            body.addView(text("01   CHOOSE UPGRADES", 13, GREEN, MONO));
            gap(body, 6);
            body.addView(text("Keep the originals or build 2× textures and 48 kHz sound offline.", 14,
                    MUTED, Typeface.DEFAULT));
            gap(body, 9);
        }
        body.addView(settings);
        gap(body, 12);
        if (setup) {
            body.addView(text("02   SELECT ORIGINALS", 13, GREEN, MONO));
            gap(body, 6);
            body.addView(text("Choose your POWERDS folder or individual EXE files. Verified copies stay private.",
                    14, MUTED, Typeface.DEFAULT));
            gap(body, 9);
            body.addView(actions);
            gap(body, 18);
            body.addView(button("About & controls", false, view -> about()));
            setContentView(scroll);
            return;
        }
        int columns = getResources().getConfiguration().screenWidthDp >= 620 ? 2 : 1;
        for (int i = 0; i < library.disks.size(); i += columns) {
            LinearLayout line = row();
            for (int j = 0; j < columns; j++) {
                if (j > 0) gap(line, 10);
                fill(line, i + j < library.disks.size() ? diskCard(library.disks.get(i + j)) : new View(this));
            }
            body.addView(line);
            gap(body, 8);
        }
        body.addView(button("About & controls", false, view -> about()));
        setContentView(scroll);
    }

    private void enhancements() {
        if (busy || session != null) return;
        boolean installed = hdPack.file.isFile();
        String[] labels = installed
                ? new String[]{"HD textures  ·  2×", "HD sound  ·  48 kHz", "Use imported pack"}
                : new String[]{"HD textures  ·  2×", "HD sound  ·  48 kHz"};
        boolean[] selected = installed ? new boolean[]{hdTextures, hdAudio, usePack}
                : new boolean[]{hdTextures, hdAudio};
        new AlertDialog.Builder(this).setTitle("Picture & sound")
                .setMultiChoiceItems(labels, selected, (dialog, which, value) -> selected[which] = value)
                .setPositiveButton("Apply", (dialog, which) -> {
                    applySettings(selected[0], selected[1], installed && selected[2]);
                })
                .setNegativeButton("Cancel", null)
                .setNeutralButton(installed ? "Replace pack" : "Import pack", (dialog, which) -> {
                    Intent open = new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*")
                            .addCategory(Intent.CATEGORY_OPENABLE).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                    try {
                        startActivityForResult(open, PACK);
                    } catch (ActivityNotFoundException e) {
                        toast("No document picker available.");
                    }
                }).show();
    }

    private void applySettings(boolean picture, boolean sound, boolean custom) {
        hdTextures = picture;
        hdAudio = sound;
        usePack = custom;
        getPreferences(MODE_PRIVATE).edit().putBoolean("hdTextures", hdTextures)
                .putBoolean("hdAudio", hdAudio).putBoolean("usePack", usePack).apply();
        message = null;
        if (!custom && !available.isEmpty() && (picture || sound)) {
            refresh(null, false, true);
        } else hub();
    }

    private void importPack(Intent data) {
        if (busy || session != null || data.getData() == null) return;
        busy = true;
        message = "Checking HD recipe or pack…";
        hub();
        storage.execute(() -> {
            String saved = null;
            try (InputStream in = getContentResolver().openInputStream(data.getData())) {
                saved = hdPack.save(in);
            } catch (IOException | RuntimeException | LinkageError ignored) {
                // Invalid or unreadable input cannot replace the previous pack.
            }
            final String profile = saved;
            runOnUiThread(() -> {
                if (isDestroyed()) return;
                busy = false;
                boolean success = "custom".equals(profile);
                if (profile != null && !success) {
                    applySettings(!profile.equals("sound"), !profile.equals("textures"), false);
                    toast("HD recipe selected. The original disks are required to build it.");
                    return;
                }
                message = success ? "Pack imported. Choose the enhancements to use."
                        : "Could not import this file. Choose an official .id4recipe or a valid .id4hd pack.";
                if (success) {
                    usePack = true;
                    getPreferences(MODE_PRIVATE).edit().putBoolean("usePack", true).apply();
                }
                hub();
                if (success && resumed) enhancements();
            });
        });
    }

    private void about() {
        new AlertDialog.Builder(this).setTitle("OpenID4 Mission Disks")
                .setMessage("Tap to advance opening cards. Touch and hold to inspect an object. Drag to move it. "
                        + "For small targets, choose Pointer. Slide anywhere to aim, lift, then tap to click. "
                        + "Hold still before dragging. Touch switches back to direct taps.\n\n"
                        + "Return with Disks or Back. Restart resets the current mission. "
                        + "Double-tap for a double-click. For an Option-click, hold Pointer or Touch, then tap. "
                        + "Space advances cards. F1 through F11 select disks. R restarts.\n\n"
                        + "Picture & sound can smooth the artwork and resample the sound on this device. "
                        + "A .id4hd replacement pack is optional. Clear both HD options to restore the originals.\n\n"
                        + "The player reads verified 1996 Director movies as data. It never runs a Windows program. "
                        + "Clearing app data removes local copies. The originals are untouched.\n\n"
                        + "Project lead · Andrei Kiralv\nRuntime · Vespera\nPlayback and Android · Coda\n\n"
                        + "Independent preservation project. No game files included. Apache 2.0 with attribution addendum. "
                        + "See the bundled NOTICE and license files.")
                .setPositiveButton("Close", null).show();
    }

    private void choose(boolean folder) {
        if (busy || session != null) return;
        Intent intent = new Intent(folder ? Intent.ACTION_OPEN_DOCUMENT_TREE : Intent.ACTION_OPEN_DOCUMENT);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        if (!folder) {
            intent.setType("*/*").addCategory(Intent.CATEGORY_OPENABLE);
            intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        }
        try {
            startActivityForResult(intent, folder ? FOLDER : DOCUMENTS);
        } catch (ActivityNotFoundException e) {
            toast("No document picker available.");
        }
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request == PACK && result == RESULT_OK && data != null) {
            importPack(data);
        } else if ((request == DOCUMENTS || request == FOLDER) && result == RESULT_OK && data != null) {
            refresh(data, request == FOLDER);
        }
    }

    private void refresh(Intent selection, boolean tree) {
        refresh(selection, tree, false);
    }

    private void refresh(Intent selection, boolean tree, boolean rebuild) {
        busy = true;
        message = rebuild ? "Preparing HD media…" : null;
        hub();
        final boolean picture = hdTextures && !usePack;
        final boolean sound = hdAudio && !usePack;
        final String root = getNoBackupFilesDir().getAbsolutePath();
        storage.execute(() -> {
            Set<Integer> work = new TreeSet<>();
            String info = selection == null ? null : library.importSelection(selection, tree, work);
            Set<Integer> verified = library.installed();
            if (rebuild) work.addAll(verified);
            work.retainAll(verified);
            int done = 0;
            for (int number : work) {
                String progress = "Preparing disk " + number + "   ·   " + (++done) + " of " + work.size();
                runOnUiThread(() -> {
                    if (!isDestroyed() && busy && session == null) {
                        message = progress;
                        status.setText(progress);
                    }
                });
                boolean prepared;
                try {
                    System.loadLibrary("mission");
                    prepared = PlayerSession.prepareDisk(root, number, picture, sound);
                } catch (LinkageError | RuntimeException e) {
                    prepared = false;
                }
                if (!prepared) {
                    info = "Disk " + number + " could not be extracted. Check storage and import again. "
                            + "Verified disks can still play from their private copies.";
                    break;
                }
            }
            final String result = info;
            runOnUiThread(() -> {
                if (isDestroyed()) return;
                available = verified;
                busy = false;
                message = result;
                if (session == null) hub();
            });
        });
    }

    private void toast(String info) { Toast.makeText(this, info, Toast.LENGTH_LONG).show(); }

    private void stopDisk() {
        if (session == null) return;
        screen.cancelTouch();
        session.stop();
        session = null;
        screen = null;
        caption = null;
        toolbar = null;
    }

    private void returnToHub() {
        stopDisk();
        message = null;
        hub();
    }

    private void updateTitle() {
        DiskFiles.Disk disk = library.disks.get(selected - 1);
        caption.setText(waiting ? "Tap to continue" : disk.number + " \u00b7 " + disk.title);
    }

    private void controls() {
        toolbar.removeAllViews();
        boolean compact = getResources().getConfiguration().screenWidthDp < 480;
        LinearLayout bar = row();
        bar.setPadding(dp(6), dp(3), dp(6), dp(3));
        caption = text("", 14, PAPER, BOLD);
        caption.setSingleLine(true);
        caption.setEllipsize(TextUtils.TruncateAt.END);
        caption.setGravity(Gravity.CENTER);
        updateTitle();
        if (compact) {
            caption.setPadding(dp(8), dp(5), dp(8), dp(3));
            toolbar.addView(caption);
        }
        TextView disks = button("Disks", false, v -> returnToHub());
        TextView mode = button(pad ? "Touch" : "Pointer", false, v -> {
            pad = !pad;
            screen.setPadMode(pad);
            ((TextView) v).setText(pad ? "Touch" : "Pointer");
            getPreferences(MODE_PRIVATE).edit().putBoolean("pad", pad).apply();
            if (pad) toast("Slide to aim. Tap to click. Hold still before dragging.");
        });
        mode.setOnLongClickListener(v -> {
            toast(screen.toggleOption() ? "Option on for the next click" : "Option off");
            return true;
        });
        TextView sound = button(muted ? "Unmute" : "Mute", false, v -> {
            muted = !muted;
            ((TextView) v).setText(muted ? "Unmute" : "Mute");
            getPreferences(MODE_PRIVATE).edit().putBoolean("muted", muted).apply();
            if (session != null) session.mute(muted);
        });
        TextView restart = button("Restart", false, v -> startDisk(library.disks.get(selected - 1)));
        for (TextView action : new TextView[]{disks, mode, sound, restart}) {
            if (action != disks) gap(bar, 5);
            if (compact) {
                action.setPadding(dp(2), dp(4), dp(2), dp(4));
                fill(bar, action);
            } else {
                bar.addView(action);
                if (action == disks) fill(bar, caption);
            }
        }
        toolbar.addView(bar);
    }

    private void startDisk(DiskFiles.Disk disk) {
        if (busy || !available.contains(disk.number)) return;
        stopDisk();
        File path = library.files.path(disk);
        selected = disk.number;
        LinearLayout game = column();
        game.setBackgroundColor(INK);
        waiting = false;
        toolbar = column();
        game.addView(toolbar);
        controls();

        class Display implements PlayerSession.Listener {
            StageView stage;
            boolean lastWait;

            @Override public void frame(PlayerSession source, int[] pixels, boolean waiting) {
                stage.submit(pixels);
                if (waiting == lastWait) return;
                lastWait = waiting;
                runOnUiThread(() -> {
                    if (session == source) {
                        MissionActivity.this.waiting = waiting;
                        updateTitle();
                    }
                });
            }

            @Override public void finished(PlayerSession source, String problem) {
                runOnUiThread(() -> {
                    if (source != session || isDestroyed()) return;
                    returnToHub();
                    if (problem != null) toast(problem);
                });
            }
        }
        Display display = new Display();
        session = new PlayerSession(path.getAbsolutePath(), selected, display, hdTextures, hdAudio,
                usePack ? hdPack.file.getAbsolutePath() : null);
        screen = display.stage = new StageView(this, session);
        screen.setPadMode(pad);
        game.addView(screen, new LinearLayout.LayoutParams(MATCH_PARENT, 0, 1));
        setContentView(game);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        screen.requestFocus();
        session.mute(muted);
        session.pause(!resumed || !hasWindowFocus());
        playback.execute(session);
    }

    @Override protected void onResume() {
        super.onResume();
        resumed = true;
        if (session != null) session.pause(!hasWindowFocus());
    }

    @Override public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (session != null) {
            if (!focus) screen.cancelTouch();
            session.pause(!focus || !resumed);
        }
    }

    @Override protected void onPause() {
        resumed = false;
        if (session != null) {
            screen.cancelTouch();
            session.pause(true);
        }
        super.onPause();
    }

    @Override public void onConfigurationChanged(Configuration config) {
        super.onConfigurationChanged(config);
        if (session == null) hub();
        else {
            screen.cancelTouch();
            controls();
        }
    }

    @Override public void onBackPressed() {
        if (session != null) returnToHub();
        else super.onBackPressed();
    }

    @Override public boolean onKeyDown(int key, KeyEvent e) {
        if (library != null && e.getRepeatCount() == 0) {
            if (key >= KeyEvent.KEYCODE_F1 && key <= KeyEvent.KEYCODE_F11) {
                startDisk(library.disks.get(key - KeyEvent.KEYCODE_F1));
                return true;
            }
            if (session != null) {
                if (key == KeyEvent.KEYCODE_ESCAPE) { returnToHub(); return true; }
                if (key == KeyEvent.KEYCODE_R) { startDisk(library.disks.get(selected - 1)); return true; }
                if (key == KeyEvent.KEYCODE_SPACE) {
                    session.input(PlayerSession.ADVANCE, 0, 0);
                    return true;
                }
            }
        }
        return super.onKeyDown(key, e);
    }

    @Override protected void onDestroy() {
        stopDisk();
        playback.shutdown();
        storage.shutdown();
        super.onDestroy();
    }
}
