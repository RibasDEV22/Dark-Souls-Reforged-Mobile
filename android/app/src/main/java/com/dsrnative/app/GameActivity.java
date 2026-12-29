package com.dsrnative.app;

import android.Manifest;
import android.app.Dialog;
import android.app.NativeActivity;
import android.content.ClipData;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.ParcelFileDescriptor;
import android.os.StatFs;
import android.provider.OpenableColumns;
import android.provider.Settings;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import java.io.ByteArrayOutputStream;
import java.io.StringReader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.concurrent.atomic.AtomicBoolean;
import java.io.File;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * The native activity, full screen: the status and navigation bars are hidden while the game runs (immersive
 * mode: a swipe from the screen edge shows them for a moment), and the game may draw under a display cutout.
 */
public class GameActivity extends NativeActivity {
    // Access to Games/Reforged (game files, saves, settings): 0 = waiting for the player's answer,
    // 1 = granted, 2 = refused (the game then falls back to the app's private folder). Read by native code.
    private static volatile int sStorage = 0;
    private boolean mAsked = false, mPausedSinceAsk = false;

    public static int storageAccess() {
        return sStorage;
    }

    // The screen's highest refresh rate at its current resolution (fps = unlocked paces up to it). Read by native.
    private static volatile int sDisplayHz = 60;

    public static int displayMaxHz() {
        return sDisplayHz;
    }

    private void readDisplayHz() {
        try {
            android.view.Display d = getWindowManager().getDefaultDisplay();
            android.view.Display.Mode cur = d.getMode();
            int hz = Math.round(cur.getRefreshRate());
            for (android.view.Display.Mode m : d.getSupportedModes())
                if (m.getPhysicalWidth() == cur.getPhysicalWidth() && m.getPhysicalHeight() == cur.getPhysicalHeight())
                    hz = Math.max(hz, Math.round(m.getRefreshRate()));
            sDisplayHz = Math.max(30, hz);
        } catch (Exception e) {
            sDisplayHz = 60;
        }
    }

    // ---- game folder chosen by the player (when the game is not in Games/Reforged/GameData) -----------------
    // Startup picker requests: 4201–4203. SettingsMenu uses 4101–4104.
    static final int REQ_GAME_FOLDER = 4201;
    // 0 = not asked, 1 = the player is choosing (dialog or picker up), 2 = chosen (takeGameFolder). Read by native.
    private static volatile int sFolderState = 0;
    private static volatile String sFolder = null;

    public static int gameFolderState() {
        return sFolderState;
    }

    /** The folder the player chose (holding exefs/main), once; null if none yet. */
    public static String takeGameFolder() {
        if (sFolderState != 2) return null;
        String f = sFolder;
        sFolder = null;
        sFolderState = 0;
        return f;
    }

    // How the app's last runs ended (Android 11+: ApplicationExitInfo), for the run log: a process killed by the
    // system (low memory, an unresponsive app, ...) leaves no crash report of its own, and its own logs just stop.
    private static volatile String sLastExits = "";

    private void readLastExits() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) return;
        try {
            android.app.ActivityManager am = (android.app.ActivityManager) getSystemService(ACTIVITY_SERVICE);
            java.util.List<android.app.ApplicationExitInfo> list =
                    am.getHistoricalProcessExitReasons(getPackageName(), 0, 3);
            StringBuilder b = new StringBuilder();
            java.text.SimpleDateFormat fmt = new java.text.SimpleDateFormat("yyyy-MM-dd HH:mm:ss", java.util.Locale.US);
            for (android.app.ApplicationExitInfo e : list) {
                b.append(fmt.format(new java.util.Date(e.getTimestamp()))).append(": ").append(exitReason(e.getReason()))
                        .append(", status ").append(e.getStatus()).append(", importance ").append(e.getImportance())
                        .append(", ").append(e.getRss() / 1024).append(" MB resident");
                if (e.getDescription() != null) b.append(" (").append(e.getDescription()).append(")");
                b.append('\n');
                if (e.getReason() == android.app.ApplicationExitInfo.REASON_ANR) {
                    try (java.io.InputStream in = e.getTraceInputStream()) {
                        if (in != null) {
                            java.io.BufferedReader r = new java.io.BufferedReader(new java.io.InputStreamReader(in));
                            String line;
                            int n = 0;
                            while ((line = r.readLine()) != null && n++ < 60) b.append("    ").append(line).append('\n');
                        }
                    } catch (Exception ignored) {
                    }
                }
            }
            sLastExits = b.toString();
            for (String line : sLastExits.split("\n"))
                if (!line.isEmpty()) android.util.Log.i("DSRNative", "previous run ended " + line);
        } catch (Exception e) {
            android.util.Log.w("DSRNative", "could not read how the last runs ended", e);
        }
    }

    private static String exitReason(int r) {
        switch (r) {
            case 1: return "on its own (exit)";
            case 2: return "by a signal";
            case 3: return "low memory (killed by the system)";
            case 4: return "Java crash";
            case 5: return "native crash";
            case 6: return "not responding (ANR)";
            case 7: return "initialization failure";
            case 8: return "permission change";
            case 9: return "excessive resource use";
            case 10: return "requested by the user";
            case 11: return "user stopped";
            case 12: return "dependency died";
            case 13: return "other";
            case 14: return "frozen";
            case 15: return "package state change";
            case 16: return "package updated";
            default: return "unknown (" + r + ")";
        }
    }

    /** Called by native code once the run log is open: how the previous runs ended. */
    public static String lastExits() {
        return sLastExits;
    }

    /** Called by native code (any thread): a short message on screen, e.g. after a GPU driver error. */
    public void showNotice(final String text) {
        runOnUiThread(() -> android.widget.Toast.makeText(this, text, android.widget.Toast.LENGTH_LONG).show());
    }

    /** Called by native code when the game files are not found, or found incomplete. */
    public void askGameFolder(final String title, final String message) {
        sFolderState = 1;
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed() || (mImportDialog != null && mImportDialog.isShowing())) return;
            showFolderDialog(title, message);
        });
    }

    private void showFolderDialog(String title, String message) {
        EnhancedDialog.Builder b = installerDialog()
                .setTitle(title).setMessage(message).setCancelable(false)
                .setNeutralButton("Select nsp/xci", (dlg, which) -> pickPackages())
                .setNegativeButton("Exit", (dlg, which) -> finishAndRemoveTask());
        if (mPackages.isEmpty())
            b.setPositiveButton("Choose folder", (dlg, which) -> pickGameFolder());
        else
            b.setPositiveButton("Continue selected files", (dlg, which) -> startInstall());
        showImportDialog(b.create());
    }

    // ---- installing the game from .nsp / .xci files ---------------------------------------------------------
    static final int REQ_GAME_PACKAGE = 4202, REQ_KEYS = 4203;
    private static final int MAX_PACKAGE_SELECTION = 16;
    private static final int MAX_KEY_BYTES = 1 << 20;
    private static final AtomicBoolean sImportBusy = new AtomicBoolean(false);
    private final List<Uri> mPackages = new ArrayList<>();
    private volatile boolean mCancel;
    private Dialog mImportDialog;

    // Reuse the Ametista appearance without opting into hardware acceleration during startup.
    // Picker routing and import state remain independent of the dialog implementation.
    private EnhancedDialog.Builder installerDialog() {
        return new EnhancedDialog.Builder(this).setHardwareAccelerated(false);
    }

    private void showImportDialog(Dialog dialog) {
        if (isFinishing() || isDestroyed()) return;
        if (mImportDialog != null && mImportDialog.isShowing()) mImportDialog.dismiss();
        mImportDialog = dialog;
        showImmersive(dialog);
    }

    @Override protected void onSaveInstanceState(Bundle outState) {
        super.onSaveInstanceState(outState);
        if (mMenuDest == null && !mPackages.isEmpty())
            outState.putParcelableArrayList("startup_packages", new ArrayList<>(mPackages));
    }
    /** Set when installing from the settings menu (the game runs): the game folder in use. */
    private File mMenuDest;

    /** Settings menu: install the game, or an update over it, from .nsp / .xci files into the game folder. */
    void installFromMenu(String gameDir) {
        if (sImportBusy.get()) {
            showNotice("An installation is already running.");
            return;
        }
        mMenuDest = new File(gameDir);
        pickPackages();
    }

    /** A problem: from the menu a plain message, at start-up the game folder dialog (choose folder / nsp / exit). */
    private void fail(String title, String message) {
        if (mMenuDest == null) {
            showFolderDialog(title, message);
            return;
        }
        mMenuDest = null;
        mPackages.clear();
        EnhancedDialog d = installerDialog()
                .setTitle(title)
                .setMessage(message)
                .setPositiveButton("OK", null)
                .create();
        showImportDialog(d);
    }

    /** Games/Reforged (or the app's own folder without storage access), as native code chooses it. */
    File itemResourceDir() { return new File(appDir(), "ItemResources"); }

    private static File sharedAppDir() {
        return new File(Environment.getExternalStorageDirectory(), "Games/Reforged");
    }
    // Native resolves the writable root once, including the private fallback. Never choose a second root
    // during import if shared storage was unavailable when the runtime prepared.
    private volatile String mResolvedBase;
    public void setResolvedStorageBase(String base) { mResolvedBase = base; }
    private File appDir() {
        String base = mResolvedBase;
        if (base != null && !base.isEmpty()) return new File(base);
        if (hasStorageAccess()) return sharedAppDir();
        File f = getExternalFilesDir(null);
        return f != null ? f : getFilesDir();
    }

    private void rememberGameFolder(String root) {
        if (!getSharedPreferences("startup", MODE_PRIVATE).edit().putString("game_dir", root).commit())
            android.util.Log.w("DSRNative", "Could not persist selected game folder");
    }

    public String rememberedGameFolder() {
        return getSharedPreferences("startup", MODE_PRIVATE).getString("game_dir", "");
    }

    // Do not retry a partially initialized native runtime in the same process.
    // A framework dialog is independent of the custom GPU-rendered launcher skin.
    public void showStartupFailure(final String message) {
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed()) return;
            android.app.AlertDialog d = new android.app.AlertDialog.Builder(this)
                    .setTitle("Game startup failed")
                    .setMessage(message + "\n\nClose and reopen the app to try again. There is no need to delete your game files or saves.")
                    .setCancelable(false)
                    .setPositiveButton("Close", (dlg, which) -> finishAndRemoveTask())
                    .create();
            showImportDialog(d);
        });
    }

    private void pickPackages() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        try {
            startActivityForResult(i, REQ_GAME_PACKAGE);
        } catch (Exception e) {
            fail("No file picker", "No app is available to choose files. Copy the extracted game to "
                    + "Games/Reforged/GameData instead, then start the app again.");
        }
    }

    private File keysFile() {
        File d = appDir();
        for (File f : new File[] {new File(getNoBackupFilesDir(), "prod.keys"),
                new File(d, "prod.keys"), new File(d, "KeyFiles/prod.keys"), new File(d, "keys.txt")})
            if (f.isFile() && f.canRead() && f.length() > 0 && f.length() <= MAX_KEY_BYTES) return f;
        return null;
    }

    private void askKeys(String why) {
        EnhancedDialog d = installerDialog()
                .setTitle("prod.keys needed")
                .setMessage(why + "\n\nSelect the key file from your own console. New imports are stored privately on this device.")
                .setCancelable(false)
                .setPositiveButton("Select prod.keys", (dlg, which) -> {
                    Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                    i.addCategory(Intent.CATEGORY_OPENABLE);
                    i.setType("*/*");
                    try {
                        startActivityForResult(i, REQ_KEYS);
                    } catch (Exception e) {
                        fail("No file picker", "Copy prod.keys to " + appDir() + " instead, then try again.");
                    }
                })
                .setNegativeButton("Back", (dlg, which) -> {
                    mPackages.clear();
                    if (mMenuDest != null)
                        mMenuDest = null;
                    else
                        showFolderDialog("Game files not found",
                                "Choose the folder that holds the game files, or select the game's .nsp / .xci file.");
                })
                .create();
        showImportDialog(d);
    }

    private String displayName(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[] {OpenableColumns.DISPLAY_NAME}, null, null,
                null)) {
            if (c != null && c.moveToFirst() && c.getString(0) != null) return c.getString(0);
        } catch (Exception ignored) {
        }
        String n = uri.getLastPathSegment();
        return n == null ? "file" : n.substring(n.lastIndexOf('/') + 1);
    }

    private void importKeys(Uri uri) {
        if (isFinishing() || isDestroyed()) return;
        if (urisMissing()) {
            fail("No game package", "Select the game package again before continuing.");
            return;
        }
        if (!sImportBusy.compareAndSet(false, true)) {
            fail("Installation busy", "Another file operation is running. Try again.");
            return;
        }
        EnhancedDialog progress = installerDialog()
                .setTitle("Checking key file").setMessage("Reading the selected file…").setCancelable(false).create();
        showImportDialog(progress);
        new Thread(() -> {
            String error = null;
            File temp = null;
            try {
                byte[] bytes;
                try (InputStream in = getContentResolver().openInputStream(uri);
                     ByteArrayOutputStream out = new ByteArrayOutputStream()) {
                    if (in == null) throw new IOException("File is unavailable");
                    byte[] buf = new byte[8192];
                    int n;
                    while ((n = in.read(buf)) != -1) {
                        if (n == 0) throw new IOException("File could not be read");
                        if (out.size() + n > MAX_KEY_BYTES) throw new IOException("File is too large");
                        out.write(buf, 0, n);
                    }
                    bytes = out.toByteArray();
                }
                byte[] header = SwitchPackage.Keys.parse(new StringReader(
                        new String(bytes, StandardCharsets.UTF_8))).map.get("header_key");
                if (header == null || header.length != 32) throw new IOException("Invalid key file");
                File dir = getNoBackupFilesDir();
                temp = File.createTempFile("key-import-", ".tmp", dir);
                try (FileOutputStream out = new FileOutputStream(temp)) {
                    out.write(bytes);
                    out.getFD().sync();
                }
                Files.move(temp.toPath(), new File(dir, "prod.keys").toPath(),
                        StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
            } catch (IOException | RuntimeException e) {
                error = "The selected key file could not be validated or saved. Check the file and available storage.";
            } finally {
                if (temp != null) temp.delete();
                sImportBusy.set(false);
            }
            final String failure = error;
            runOnUiThread(() -> {
                if (isFinishing() || isDestroyed()) return;
                progress.dismiss();
                if (failure != null) askKeys(failure);
                else startInstall();
            });
        }, "dsr-key-import").start();
    }

    private boolean urisMissing() { return mPackages.isEmpty(); }

    /** Unpacks the chosen packages into the game folder on a background thread, with a progress dialog. */
    private void startInstall() {
        if (isFinishing() || isDestroyed()) return;
        final File keyFile = keysFile();
        if (urisMissing()) {
            fail("No game package", "Select the game package again before continuing.");
            return;
        }
        if (keyFile == null) {
            askKeys("No prod.keys was found in " + appDir() + ".");
            return;
        }
        if (!sImportBusy.compareAndSet(false, true)) {
            fail("Installation busy", "Another installation is running. Try again after it stops.");
            return;
        }
        final File dest = mMenuDest != null ? mMenuDest : new File(appDir(), "GameData");
        final List<Uri> uris = new ArrayList<>(mPackages);
        final float dp = getResources().getDisplayMetrics().density;
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        int p = Math.round(20 * dp);
        box.setPadding(p, p / 2, p, 0);
        final TextView label = new TextView(this);
        label.setText("Reading the game files…");
        label.setTextColor(AmethystUi.ACCENT);
        final ProgressBar bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        bar.setIndeterminate(true);
        android.content.res.ColorStateList tint = android.content.res.ColorStateList.valueOf(AmethystUi.ACCENT);
        bar.setProgressTintList(tint);
        bar.setIndeterminateTintList(tint);
        box.addView(label);
        box.addView(bar);
        final TextView file = new TextView(this);
        file.setGravity(Gravity.START);
        file.setAlpha(0.7f);
        file.setTextColor(SettingsMenu.TEXT);
        box.addView(file);
        mCancel = false;
        final EnhancedDialog dlg = installerDialog()
                .setTitle("Installing Dark Souls Remastered")
                .setView(box)
                .setCancelable(false)
                .setNegativeButton("Cancel", null)
                .create();
        showImportDialog(dlg);
        dlg.getButton(EnhancedDialog.BUTTON_NEGATIVE).setOnClickListener(v -> {
            mCancel = true;
            v.setEnabled(false);
            label.setText("Cancelling…");
        });
        new Thread(() -> {
            List<SwitchPackage.FileSource> sources = new ArrayList<>();
            String error = null, errorTitle = null;
            SwitchPackage.Result res = null;
            try {
                for (Uri u : uris) {
                    ParcelFileDescriptor pfd = getContentResolver().openFileDescriptor(u, "r");
                    if (pfd == null) throw new IOException("cannot open " + displayName(u));
                    ParcelFileDescriptor.AutoCloseInputStream in = new ParcelFileDescriptor.AutoCloseInputStream(pfd);
                    try {
                        sources.add(new SwitchPackage.FileSource(displayName(u), in.getChannel(), in));
                    } catch (IOException | RuntimeException e) {
                        try { in.close(); } catch (IOException ignored) {}
                        throw e;
                    }
                }
                SwitchPackage.Keys keys;
                try (FileReader r = new FileReader(keyFile)) {
                    keys = SwitchPackage.Keys.parse(r);
                }
                if ((!dest.isDirectory() && !dest.mkdirs()) || !dest.canWrite())
                    throw new IOException("Game folder is not writable: " + dest);
                long free = new StatFs(dest.getPath()).getAvailableBytes();
                final long[] last = {0};
                res = SwitchPackage.install(sources, keys, dest, dest, new SwitchPackage.Progress() {
                    @Override
                    public void update(long done, long total, String name) {
                        long now = android.os.SystemClock.uptimeMillis();
                        if (now - last[0] < 200 && done < total) return;
                        last[0] = now;
                        final int permille = total > 0 ? (int) (done * 1000 / total) : 0;
                        final String text = String.format(Locale.ROOT, "Unpacking: %.2f of %.2f GB", done / 1e9,
                                total / 1e9);
                        runOnUiThread(() -> {
                            if (mCancel || isFinishing() || isDestroyed()) return;
                            bar.setIndeterminate(false);
                            bar.setProgress(permille);
                            label.setText(text);
                            file.setText(name);
                        });
                    }

                    @Override
                    public boolean cancelled() {
                        return mCancel;
                    }
                }, free);
            } catch (SwitchPackage.InstallException e) {
                errorTitle = e.title;
                error = e.getMessage();
            } catch (Exception e) {
                android.util.Log.w("DSRNative", "install from package failed", e);
                errorTitle = "Installation failed";
                error = "The game could not be unpacked: " + e.getMessage();
            } finally {
                for (SwitchPackage.FileSource s : sources) {
                    try {
                        s.close();
                    } catch (IOException ignored) {
                    }
                }
                sImportBusy.set(false);
            }
            final String fe = error, ft = errorTitle;
            final SwitchPackage.Result fr = res;
            runOnUiThread(() -> {
                if (isFinishing() || isDestroyed()) return;
                dlg.dismiss();
                if (fr == null) {
                    if ("Cancelled".equals(ft))
                        fail(mMenuDest != null ? "Cancelled" : "Game files not found", "The installation was "
                                + "cancelled." + (mMenuDest != null ? " Check the installed files before restarting." : " Choose the game "
                                + "folder, or select the .nsp / .xci file again."));
                    else if ("Wrong keys".equals(ft) || "Key missing".equals(ft))
                        askKeys(fe);
                    else
                        fail(ft, fe);
                    return;
                }
                installed(dest, fr);
            });
        }, "dsr-install").start();
    }

    private void installed(File dest, SwitchPackage.Result r) {
        android.util.Log.i("DSRNative", "installed the game to " + dest + " (build " + r.buildId + ", version "
                + r.version + ", update " + r.withUpdate + ", over the installed game " + r.overInstalled + ", "
                + r.bytes + " bytes, " + r.blocksVerified + " blocks checked, " + r.blocksUnverified + " not)");
        final boolean menu = mMenuDest != null;
        if (!menu) rememberGameFolder(dest.getPath());
        mMenuDest = null;
        mPackages.clear();
        String what = "Dark Souls Remastered" + (r.version != null ? " " + r.version : "");
        StringBuilder m = new StringBuilder(r.overInstalled
                ? "The game in " + dest + " was updated to " + what + "."
                : what + " was unpacked to " + dest + (r.withUpdate ? " (with its update)." : "."));
        m.append(" The .nsp / .xci files are no longer needed by the app.");
        if (menu) m.append("\n\nClose the app completely and open it again to play this version.");
        if (r.updateIgnored)
            m.append("\n\nThe update was not used: its version is not supported by this app (the base game's is).");
        if (!r.supportedBuild)
            m.append("\n\nThis version of the game (build ").append(r.buildId.substring(0, 16)).append("…) is not "
                    + "the one this app is made for. It may not run correctly.");
        EnhancedDialog d = installerDialog()
                .setTitle(r.overInstalled ? "Game updated" : "Game installed")
                .setMessage(m.toString())
                .setCancelable(false)
                .setPositiveButton(menu ? "OK" : "Start", (dlg, which) -> {
                    if (menu) return;
                    sFolder = dest.getPath();
                    sFolderState = 2;  // native code starts the game
                })
                .create();
        showImportDialog(d);
    }

    private void pickGameFolder() {
        try {
            startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), REQ_GAME_FOLDER);
        } catch (Exception e) {
            showFolderDialog("Game files not found", "No file manager is available to choose a folder. Copy the "
                    + "complete game folder to Games/Reforged/GameData instead, then start the app again.");
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        // Own startup results before delegating unrelated requests to optional menus.
        if (requestCode == REQ_GAME_PACKAGE) {
            android.util.Log.i("DSRNative", "Game package picker returned: " + resultCode);
            mPackages.clear();
            if (resultCode == RESULT_OK && data != null) {
                ClipData clip = data.getClipData();
                if (clip != null) {
                    for (int i = 0; i < clip.getItemCount(); i++) {
                        Uri uri = clip.getItemAt(i).getUri();
                        if (uri != null && !mPackages.contains(uri)) mPackages.add(uri);
                        if (mPackages.size() > MAX_PACKAGE_SELECTION) break;
                    }
                }
                if (data.getData() != null && !mPackages.contains(data.getData()))
                    mPackages.add(data.getData());
            }
            if (mPackages.size() > MAX_PACKAGE_SELECTION) {
                mPackages.clear();
                fail("Too many files", "Select only the game and any update files.");
                return;
            }
            if (mPackages.isEmpty()) {
                if (mMenuDest != null)
                    mMenuDest = null;
                else
                    showFolderDialog("Game files not found", "No file was selected. Select the game's .nsp or .xci "
                            + "file (and its update, if you have one: select both at once), or choose the game folder.");
            }
            else
                startInstall();
            return;
        }
        if (requestCode == REQ_KEYS) {
            Uri uri = resultCode == RESULT_OK && data != null ? data.getData() : null;
            if (uri == null)
                askKeys("No file was selected.");
            else
                importKeys(uri);
            return;
        }
        if (requestCode != REQ_GAME_FOLDER) {
            SettingsMenu.onActivityResult(this, requestCode, resultCode, data);
            return;
        }
        Uri uri = resultCode == RESULT_OK && data != null ? data.getData() : null;
        if (uri == null) {
            showFolderDialog("Game files not found", "No folder was chosen. Choose the folder that holds the game "
                    + "files: the one that contains the exefs folder, dvdbnd0.bdt and dvdbnd1.bdt.");
            return;
        }
        String path = SettingsMenu.treeToPath(uri);
        String root = path == null ? null : SettingsMenu.findGameRoot(path);
        if (root == null) {
            String partial = path == null ? null : SettingsMenu.findPartialGameRoot(path);
            if (partial != null)
                showFolderDialog("Game files incomplete", partial + " is missing:\n"
                        + SettingsMenu.missingGameFiles(partial) + "\n\nThese files belong next to the exefs folder. "
                        + "Copy the complete game folder, choose a folder that holds all of it, or select the "
                        + "game's .nsp / .xci file.");
            else
                showFolderDialog("Game files not found", (path == null ? "That folder" : path)
                        + " does not hold the game files.\n\nChoose the folder that contains the exefs folder, "
                        + "dvdbnd0.bdt and dvdbnd1.bdt.");
            return;
        }
        rememberGameFolder(root);
        sFolder = root;
        sFolderState = 2;  // native code picks it up when the activity resumes
    }

    // ---- dialogs over the full-screen game ------------------------------------------------------------------
    /** Shows a dialog without bringing back the status and navigation bars. */
    static void showImmersive(Dialog d) {
        Window w = d.getWindow();
        if (w == null) {
            d.show();
            return;
        }
        // Not focusable while it appears (the bars would show), then focusable for touch and controller input.
        w.addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
        d.show();
        hideBars(w, false);
        w.clearFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
    }

    private boolean hasStorageAccess() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) return Environment.isExternalStorageManager();
        return checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    // Checked at every launch: with access nothing is shown; without it the player is asked (again after coming
    // back from the settings screen without turning it on), because without it the app cannot reach its folder
    // (game folder setting, saves) and would run from its private folder instead.
    private void requestStorageAccess() {
        if (hasStorageAccess()) {
            sStorage = 1;
            return;
        }
        sStorage = 0;
        showStorageDialog();
    }

    private EnhancedDialog mStorageDialog;

    private void showStorageDialog() {
        if (mStorageDialog != null && mStorageDialog.isShowing()) return;
        final int lang = Strings.deviceLanguage();
        mStorageDialog = installerDialog()
                .setTitle(Strings.tl(lang, "perm_t"))
                .setMessage(Strings.tl(lang, "perm_n"))
                .setCancelable(false)
                .setPositiveButton(Strings.tl(lang, "perm_open"), (dlg, which) -> openStorageSettings())
                .setNegativeButton(Strings.tl(lang, "perm_later"), (dlg, which) -> sStorage = 2)
                .create();
        showImmersive(mStorageDialog);
    }

    private void openStorageSettings() {
        mAsked = true;
        mPausedSinceAsk = false;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            try {
                startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + getPackageName())));
            } catch (Exception e) {
                try {
                    startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                } catch (Exception e2) {
                    sStorage = 2;
                }
            }
        } else {
            requestPermissions(new String[] {Manifest.permission.READ_EXTERNAL_STORAGE,
                    Manifest.permission.WRITE_EXTERNAL_STORAGE}, 1);
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(requestCode, permissions, results);
        if (requestCode == KeepAliveService.REQ_NOTIFICATIONS) {
            // Allowed: started again so its notification is posted now (it was not shown without the permission).
            if (results.length > 0 && results[0] == android.content.pm.PackageManager.PERMISSION_GRANTED)
                KeepAliveService.apply(this, true);
            return;
        }
        if (requestCode == REQ_ROOM_MICROPHONE) {
            microphoneGranted = results.length > 0 && results[0] == PackageManager.PERMISSION_GRANTED;
            if (microphoneGranted) finishVoiceRequest();
            else {
                voiceRequestRoom = null;
                showNotice(Strings.t("comm_mic_denied"));
            }
            return;
        }
        mAsked = false;
        if (hasStorageAccess()) sStorage = 1;
        else showStorageDialog();
    }

    @Override
    public void onLowMemory() {
        super.onLowMemory();
        try {SettingsMenu.nativeMemoryPressure();} catch(UnsatisfiedLinkError ignored){}
    }

    @Override
    public void onTrimMemory(int level) {
        super.onTrimMemory(level);
        // UI_HIDDEN is a lifecycle notification, not memory pressure.
        if (level == android.content.ComponentCallbacks2.TRIM_MEMORY_RUNNING_LOW ||
                level == android.content.ComponentCallbacks2.TRIM_MEMORY_RUNNING_CRITICAL ||
                level >= android.content.ComponentCallbacks2.TRIM_MEMORY_MODERATE) {
            try { SettingsMenu.nativeMemoryPressure(); } catch (UnsatisfiedLinkError ignored) { }
        }
    }

    @Override
    protected void onPause() {
        TouchControls.releaseForMenu();
        if (optimizationOverlay != null) optimizationOverlay.hide();
        resumed = false;
        updateSustainedPerformance();
        ++androidPerformanceGeneration;
        thermalHandler.removeCallbacks(androidPerformancePoll);
        nativeWorldActivity=0;
        clearAndroidMultiplayer();
        if(announcements!=null)announcements.onPause();
        if (pickupNotices != null) pickupNotices.stop();
        if (achievementNotices != null) achievementNotices.stop();
        thermalHandler.removeCallbacks(thermalPoll);
        ++thermalGeneration;
        if (runtimePanel != null) runtimePanel.foreground(false);
        if(multiplayer!=null)multiplayer.gameplayForeground(false);
        if (playerHealthOverlay != null) playerHealthOverlay.foreground(false);
        if (communicationOverlay != null) communicationOverlay.foreground(false);
        super.onPause();
        if (mAsked) mPausedSinceAsk = true;
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        if (savedInstanceState != null) {
            ArrayList<Uri> restored = savedInstanceState.getParcelableArrayList("startup_packages");
            if (restored != null && restored.size() <= MAX_PACKAGE_SELECTION)
                mPackages.addAll(restored);
        }
        super.onCreate(savedInstanceState);
        readLastExits();
        readDisplayHz();
        requestStorageAccess();
        Window w = getWindow();
        w.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        // settings.txt ui_gpu = 1: this window (and the touch controls, fps counter and settings menu on it) hardware
        // accelerated again, as before the manifest turned it off: a test for the swipe camera judder on a Thor.
        if (uiGpuSetting()) {
            w.addFlags(WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED);
            android.util.Log.i("DSRNative", "ui_gpu = 1: Android's views drawn with OpenGL");
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams lp = w.getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            w.setAttributes(lp);
        }
        hideSystemBars();
        if (pickupNotices == null) pickupNotices = new PickupNotices(this);
        pickupNotices.prepare();
    }

    private static boolean uiGpuSetting() {
        File settings = new File(sharedAppDir(), "settings.txt");
        // Native migrates storage after the permission flow. Preserve the first window's
        // existing UI setting while an old installation is waiting to be migrated.
        if (!settings.isFile()) {
            File downloads = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS);
            File nativeSettings = new File(downloads, "DSRNative/settings.txt");
            File reforgedSettings = new File(downloads, "Reforged/settings.txt");
            settings = nativeSettings.isFile() ? nativeSettings : reforgedSettings;
        }
        try (java.io.BufferedReader r = new java.io.BufferedReader(new java.io.FileReader(settings))) {
            for (String line; (line = r.readLine()) != null;) {
                String t = line.trim();
                if (t.startsWith("ui_gpu")) {
                    int eq = t.indexOf('=');
                    return eq > 0 && t.substring(eq + 1).trim().startsWith("1");
                }
            }
        } catch (Exception e) {
            // no settings yet, or no storage access yet
        }
        return false;
    }

    private android.os.PowerManager.OnThermalStatusChangedListener thermalListener;
    private final android.os.Handler thermalHandler = new android.os.Handler(android.os.Looper.getMainLooper());
    private final java.util.concurrent.ExecutorService thermalWorker =
        java.util.concurrent.Executors.newSingleThreadExecutor(task -> {
            Thread thread = new Thread(task,"dsr-thermal-poll");
            thread.setDaemon(true);
            return thread;
        });
    private int thermalGeneration;
    private int thermalStatus, thermalForecast;
    private final Runnable thermalPoll = new Runnable() {
        @Override public void run() {
            if (thermalListener == null || !resumed || isDestroyed() || Build.VERSION.SDK_INT < 30) return;
            android.os.PowerManager power = getSystemService(android.os.PowerManager.class);
            if (power == null) return;
            final int generation=thermalGeneration;
            thermalWorker.execute(() -> {
                float headroom=Float.NaN;
                try{headroom=power.getThermalHeadroom(10);}catch(RuntimeException ignored){}
                final float sample=headroom;
                thermalHandler.post(() -> {
                    if(generation!=thermalGeneration||thermalListener==null||!resumed||isDestroyed())return;
                    // Keep the original thresholds and hysteresis; only the binder query moves off UI.
                    if(Float.isFinite(sample)){
                        if(sample>=1.0f)thermalForecast=2;
                        else if(sample<0.75f)thermalForecast=0;
                    }else thermalForecast=0;
                    SettingsMenu.nativeThermal(Math.max(thermalStatus,thermalForecast));
                    thermalHandler.postDelayed(thermalPoll,15000);
                });
            });
        }
    };

    void setThermalControl(boolean enabled) {
        runOnUiThread(() -> {
            android.os.PowerManager power = getSystemService(android.os.PowerManager.class);
            if (power == null) return;
            thermalHandler.removeCallbacks(thermalPoll);
            ++thermalGeneration;
            thermalForecast = 0;
            if (thermalListener != null) {
                power.removeThermalStatusListener(thermalListener);
                thermalListener = null;
            }
            if (enabled && !isDestroyed()) {
                thermalStatus = power.getCurrentThermalStatus();
                SettingsMenu.nativeThermal(thermalStatus);
                thermalListener = status -> {
                    if (thermalListener != null) {
                        thermalStatus = status;
                        SettingsMenu.nativeThermal(Math.max(thermalStatus, thermalForecast));
                    }
                };
                power.addThermalStatusListener(getMainExecutor(), thermalListener);
                if (resumed && Build.VERSION.SDK_INT >= 30) thermalHandler.postDelayed(thermalPoll, 15000);
            } else {
                SettingsMenu.nativeThermal(0);
            }
        });
    }

    private static final int REQ_ROOM_MICROPHONE = 4301;
    // The native runtime owns detached guest threads for the lifetime of
    // the process. A recreated Activity is not a fresh game launch.
    private static boolean destroyedWithRuntime;
    private MultiplayerClient multiplayer;
    private CommunicationOverlay communicationOverlay;
    private boolean resumed, microphoneGranted, personalReloadRequested;
    private GlobalAnnouncements announcements;
    GlobalAnnouncements announcements(){
        if(announcements==null)announcements=new GlobalAnnouncements(this);
        return announcements;
    }
    boolean updateVisible(){return resumed&&!isFinishing()&&!isDestroyed();}
    boolean updateSafe(){
        if(!updateVisible()||personalReloadRequested||
                (multiplayer!=null&&multiplayer.room!=null))return false;
        try{return SettingsMenu.nativeClientReturn(-1)==0;}catch(UnsatisfiedLinkError e){return false;}
    }
    boolean reloadPersonalSave(){
        if(!resumed||isFinishing()||isDestroyed())return false;
        if(personalReloadRequested)return true;
        try{
            Intent restart=new Intent(this,SaveReloadActivity.class);
            restart.putExtra(SaveReloadActivity.OLD_PID,android.os.Process.myPid());
            restart.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_CLEAR_TASK);
            startActivity(restart);
            personalReloadRequested=true;
            KeepAliveService.apply(this,false);
            return true;
        }catch(RuntimeException e){
            android.util.Log.e("DSRM-Save","Could not launch isolated reload",e);
            return false;
        }
    }
    private PickupNotices pickupNotices;
    private AchievementNotices achievementNotices;
    private String voiceRequestRoom;

    private RuntimePanel runtimePanel;
    private PlayerHealthOverlay playerHealthOverlay;
    boolean developerActive(){return multiplayer!=null&&multiplayer.developer.active();}

    RuntimePanel runtimePanel() {
        if (runtimePanel == null) runtimePanel = new RuntimePanel(this, resumed);
        return runtimePanel;
    }

    String playerStateReport(){return multiplayer==null?"P2P transporte: sem sessão":multiplayer.playerStateReport();}
    MultiplayerClient multiplayer() {
        if (multiplayer == null) {
            multiplayer = new MultiplayerClient(this);
            multiplayer.developer.onRevoked(()->{if(runtimePanel!=null)runtimePanel.revokeDeveloper();SettingsMenu.refreshDeveloperAccess(this);});
            multiplayer.developer.onGranted(()->SettingsMenu.refreshDeveloperAccess(this));
            multiplayer.onRoomEntered(()->{if(runtimePanel!=null)runtimePanel.stopOfflineBot();});
            multiplayer.gameplayForeground(resumed);
            communicationOverlay = new CommunicationOverlay(this, multiplayer.communication);
            communicationOverlay.foreground(resumed);
        }
        return multiplayer;
    }

    CommunicationOverlay communicationOverlay() {
        multiplayer();
        return communicationOverlay;
    }

    void toggleRoomVoice() {
        MultiplayerCommunication chat = multiplayer().communication;
        if (chat.voiceOn()) { chat.setVoice(false); return; }
        if (!chat.ready() || !resumed || voiceRequestRoom != null) return;
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED) {
            chat.setVoice(true);
        } else {
            voiceRequestRoom = chat.roomId();
            requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO}, REQ_ROOM_MICROPHONE);
        }
    }

    private void finishVoiceRequest() {
        if (!resumed || !microphoneGranted || voiceRequestRoom == null) return;
        MultiplayerCommunication chat = multiplayer().communication;
        if (voiceRequestRoom.equals(chat.roomId())) chat.setVoice(true);
        voiceRequestRoom = null;
        microphoneGranted = false;
    }

    @Override
    protected void onStart() {
        super.onStart();
        // Do not advertise a stale native world while restarting a reused process.
        if(!destroyedWithRuntime)multiplayer().foreground(true);
    }

    @Override
    protected void onStop() {
        if (multiplayer != null) multiplayer.foreground(false);
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        if (optimizationOverlay != null) optimizationOverlay.hide();
        try{destroyedWithRuntime|=SettingsMenu.nativeFrames()>0;}catch(UnsatisfiedLinkError ignored){}
        mCancel = true;
        if (mImportDialog != null) mImportDialog.dismiss();
        if(announcements!=null)announcements.close();
        if (pickupNotices != null) pickupNotices.close();
        if (achievementNotices != null) achievementNotices.close();
        if (runtimePanel != null) runtimePanel.close();
        if (playerHealthOverlay != null) playerHealthOverlay.close();
        if (communicationOverlay != null) communicationOverlay.close();
        if (multiplayer != null) multiplayer.shutdown();
        if (thermalListener != null) setThermalControl(false);
        thermalWorker.shutdownNow();
        FpsCounter.apply(this, "0");
        KeepAliveService.apply(this, false);  // the notification goes with the game
        super.onDestroy();
    }

    @Override
    protected void onResume() {
        super.onResume();
        resumed = true;
        ++androidPerformanceGeneration;
        performancePollCount=0;
        thermalHandler.removeCallbacks(androidPerformancePoll);
        thermalHandler.post(androidPerformancePoll);
        refreshAndroidGameMode();
        lastReportedLoading=null;lastReportedGameState=-1;
        reportAndroidGameState();
        if(destroyedWithRuntime){
            if(!reloadPersonalSave()){
                android.widget.Toast.makeText(this,"Reopen Reforged to start a clean game session.",android.widget.Toast.LENGTH_LONG).show();
                finishAndRemoveTask();
            }
            return;
        }
        // A return completed in background must also perform the clean reload.
        try{if(SettingsMenu.nativeClientReturn(-1)==5&&reloadPersonalSave())return;}catch(UnsatisfiedLinkError ignored){}
        if (pickupNotices == null) pickupNotices = new PickupNotices(this);
        pickupNotices.start();
        if (achievementNotices == null) achievementNotices = new AchievementNotices(this);
        achievementNotices.start();
        if (thermalListener != null && Build.VERSION.SDK_INT >= 30) {
            thermalHandler.removeCallbacks(thermalPoll);
            thermalHandler.postDelayed(thermalPoll, 15000);
        }
        if (runtimePanel != null) runtimePanel.foreground(true);
        if(multiplayer!=null)multiplayer.gameplayForeground(true);
        if (playerHealthOverlay == null) playerHealthOverlay = new PlayerHealthOverlay(this, () -> multiplayer);
        playerHealthOverlay.foreground(true);
        if (communicationOverlay != null) communicationOverlay.foreground(true);
        finishVoiceRequest();
        // Back from the "All files access" settings screen: on, the game starts; still off, asked again.
        if (mAsked && mPausedSinceAsk && Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            mAsked = false;
            if (hasStorageAccess()) sStorage = 1;
            else if (sStorage == 0) showStorageDialog();
        }
        hideSystemBars();
        announcements().onResume();
    }

    // Observe the OEM/user-selected mode without opting out of OEM interventions.
    private boolean nativeStartupLoading;
    private EnhancedOptimizationOverlay optimizationOverlay;
    private Boolean lastReportedLoading;
    private int nativeWorldActivity;
    private int androidPerformanceGeneration;
    private int performancePollCount;
    // State poll is cheap JNI (one atomic read); memory/service queries are
    // infrequent and run on the existing background worker.
    private final Runnable androidPerformancePoll = new Runnable() {
        @Override public void run() {
            if(!resumed || isDestroyed() || isFinishing())return;
            try{
                nativeWorldActivity=SettingsMenu.nativeWorldActivity();
                long optimizationProgress = SettingsMenu.nativeVesperProgress();
                if (optimizationProgress != 0 && optimizationOverlay == null)
                    optimizationOverlay = new EnhancedOptimizationOverlay(GameActivity.this);
                if (optimizationOverlay != null) {
                    String optimizationSummary = SettingsMenu.nativeOptimizationSummary();
                    optimizationOverlay.update(optimizationProgress, optimizationSummary);
                }
                reportAndroidGameState();
            }catch(UnsatisfiedLinkError ignored){}
            if(performancePollCount++%40==0){
                final int generation=androidPerformanceGeneration;
                thermalWorker.execute(()->{
                    android.app.ActivityManager.MemoryInfo info=new android.app.ActivityManager.MemoryInfo();
                    try {
                        android.app.ActivityManager manager=getSystemService(android.app.ActivityManager.class);
                        if(manager!=null){
                            manager.getMemoryInfo(info);
                            thermalHandler.post(()->{
                                if(!resumed||generation!=androidPerformanceGeneration||isDestroyed())return;
                                try{SettingsMenu.nativeMemoryBudget(info.availMem,info.threshold,info.totalMem,info.lowMemory);}
                                catch(UnsatisfiedLinkError ignored){}
                            });
                        }
                    } catch(RuntimeException ignored){}
                });
                refreshAndroidGameMode();
            }
            thermalHandler.postDelayed(this,250);
        }
    };
    private int lastReportedGameState = -1;
    private boolean verifiedMultiplayer;
    private long lastOnlineGameStateSample;
    // Called from the existing main-looper state tick. Brief missing samples
    // during streaming should not repeatedly toggle the system game state.
    void reportAndroidMultiplayer(boolean verified) {
        if(Build.VERSION.SDK_INT < 33) return;
        long now = android.os.SystemClock.elapsedRealtime();
        if(verified) lastOnlineGameStateSample = now;
        else if(verifiedMultiplayer && now-lastOnlineGameStateSample < 500) return;
        if(verifiedMultiplayer == verified) return;
        verifiedMultiplayer = verified;
        reportAndroidGameState();
    }
    void clearAndroidMultiplayer() {
        verifiedMultiplayer = false;
        lastOnlineGameStateSample = 0;
        reportAndroidGameState();
    }

    // Native glue creates this helper; the dedicated host worker owns it.
    // It retains the application context, not the Activity.
    public Object createAndroidHintFallback() {
        if(Build.VERSION.SDK_INT < 31) return null;
        return new AndroidHintFallback(getApplicationContext());
    }
    private static final class AndroidHintFallback {
        private final android.content.Context context;
        private android.os.PerformanceHintManager.Session session;
        private int tid, recorder, copy;
        private long target;
        private boolean unavailable;
        AndroidHintFallback(android.content.Context context) { this.context = context; }
        public void reset() {
            closeSession();
            unavailable = false;
        }
        private void closeSession() {
            if(session != null) {
                try { session.close(); } catch(RuntimeException | LinkageError ignored) { }
            }
            session = null;
            tid = recorder = copy = 0;
            target = 0;
        }
        public void report(int threadId, int recordId, int copyId, long workNs, long targetNs) {
            if(unavailable || threadId <= 0 || workNs <= 0 || targetNs <= 0) return;
            try {
                if(session != null && (tid != threadId || recorder != recordId || copy != copyId)) closeSession();
                if(session == null) {
                    android.os.PerformanceHintManager manager =
                        context.getSystemService(android.os.PerformanceHintManager.class);
                    if(manager==null){unavailable=true;return;}
                    int[] group=new int[3];int count=0;
                    group[count++]=threadId;
                    if(recordId>0&&recordId!=threadId)group[count++]=recordId;
                    if(copyId>0&&copyId!=threadId&&copyId!=recordId)group[count++]=copyId;
                    if(count>1){
                        try{session=manager.createHintSession(java.util.Arrays.copyOf(group,count),targetNs);}
                        catch(RuntimeException|LinkageError ignored){}
                    }
                    if(session==null){count=1;session=manager.createHintSession(new int[]{threadId},targetNs);}
                    if(session == null) { unavailable = true; return; }
                    tid = threadId;recorder=recordId;copy=copyId;
                    target = targetNs;
                    android.util.Log.i("DSRNative", "ADPF Java fallback active on render thread " + tid + " (group=" + count + ")");
                }
                if(target != targetNs) {
                    session.updateTargetWorkDuration(targetNs);
                    target = targetNs;
                }
                session.reportActualWorkDuration(workNs);
            } catch(RuntimeException | LinkageError ignored) {
                closeSession();
                unavailable = true;
            }
        }
    }
    // Called only for the native file/module loading phase, not the file picker.
    public void nativeStartupLoading(boolean loading) {
        runOnUiThread(() -> {
            if(isDestroyed() || isFinishing()) return;
            nativeStartupLoading=loading;
            reportAndroidGameState();
        });
    }
    private boolean sustainedActive, sustainedSession;
    private Boolean sustainedSupported;
    private void updateSustainedPerformance() {
        if(!resumed) sustainedSession=false;
        else if(nativeStartupLoading || (optimizationOverlay != null && optimizationOverlay.isShowing()) || nativeWorldActivity==1 || nativeWorldActivity==2) sustainedSession=true;
        // OEM performance/custom modes already manage their own peak policy.
        boolean desired=resumed && sustainedSession && lastGameMode!=2 && lastGameMode!=4;
        if(desired==sustainedActive) return;
        try {
            if(sustainedSupported==null){
                android.os.PowerManager power=getSystemService(android.os.PowerManager.class);
                sustainedSupported=power!=null && power.isSustainedPerformanceModeSupported();
            }
            if(sustainedSupported) {
                getWindow().setSustainedPerformanceMode(desired);
                sustainedActive=desired;
                android.util.Log.i("DSRNative","Sustained performance="+desired);
            }
        } catch(RuntimeException|LinkageError ignored) {}
    }
    private void reportAndroidGameState() {
        updateSustainedPerformance();
        if(Build.VERSION.SDK_INT<33) return;
        boolean loading=resumed&&(nativeStartupLoading||(optimizationOverlay != null && optimizationOverlay.isShowing())||nativeWorldActivity==1);
        int mode=android.app.GameState.MODE_UNKNOWN;
        if(resumed&&!loading){
            if(verifiedMultiplayer)mode=android.app.GameState.MODE_GAMEPLAY_UNINTERRUPTIBLE;
            else if(nativeWorldActivity==2&&(multiplayer==null||multiplayer.room==null))
                mode=android.app.GameState.MODE_GAMEPLAY_INTERRUPTIBLE;
        }
        if(lastReportedLoading!=null&&lastReportedLoading==loading&&lastReportedGameState==mode)return;
        try {
            android.app.GameManager manager=getSystemService(android.app.GameManager.class);
            if(manager!=null){
                // Report only observed native transitions/gameplay; unknown builds and menus retain fallback.
                manager.setGameState(new android.app.GameState(loading,mode));
                lastReportedLoading=loading;
                lastReportedGameState=mode;
                android.util.Log.i("DSRNative","Android game state: loading="+loading+" mode="+mode);
            }
        } catch(RuntimeException|LinkageError ignored) { }
    }
    private int lastGameMode = -1;
    void refreshAndroidGameMode() {
        int mode = 0;
        if (Build.VERSION.SDK_INT >= 31) {
            try {
                android.app.GameManager manager = getSystemService(android.app.GameManager.class);
                if (manager != null) mode = manager.getGameMode();
            } catch (RuntimeException | LinkageError ignored) { }
        }
        try {
            SettingsMenu.nativeAndroidBatteryMode(mode == 3); // GAME_MODE_BATTERY
            if (mode != lastGameMode) android.util.Log.i("DSRNative", "Android game mode=" + mode);
            lastGameMode = mode;
            updateSustainedPerformance();
        } catch (UnsatisfiedLinkError ignored) { /* native settings are not registered yet */ }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {refreshAndroidGameMode();hideSystemBars();}
        if (communicationOverlay != null) communicationOverlay.render();
        if(announcements!=null)announcements.focusChanged();
    }

    @Override public void onConfigurationChanged(Configuration configuration) {
        super.onConfigurationChanged(configuration);
        if (communicationOverlay != null) communicationOverlay.reposition();
        if (playerHealthOverlay != null) playerHealthOverlay.reposition();
        if(announcements!=null)announcements.reposition();
    }

    private void hideSystemBars() {
        hideBars(getWindow(), true);
    }

    @SuppressWarnings("deprecation")
    static void hideBars(Window w, boolean underBars) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            if (underBars) w.setDecorFitsSystemWindows(false);
            WindowInsetsController c = w.getInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            w.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        }
    }
}
