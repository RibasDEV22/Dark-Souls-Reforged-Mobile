package com.dsrnative.app;

import android.app.Activity;
import android.app.Dialog;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.res.ColorStateList;
import android.database.Cursor;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.net.Uri;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.util.DisplayMetrics;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowManager;
import android.widget.EditText;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.FileWriter;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.Iterator;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import org.json.JSONObject;

/**
 * The in-game settings menu, opened by holding - and + for a second (controller or on-screen buttons). Tabs:
 * Driver (the GPU driver used from the next start), Settings, Touch (touch controls and their layout) and Language
 * (the game's language, and the menu's at once). Choices are saved to settings.txt at once; those
 * that can change while the game runs are applied at once (native code), the others at the next start (a message
 * says so). The game is held while the menu shows. Works with touch and with a controller (D-pad / stick to move,
 * B to choose, A to close, L / R to switch tabs).
 */
public final class SettingsMenu {
    /** Applies a setting now if it can be; false = at the next start. */
    static native boolean nativeApply(String key, String value);
    private static native void nativeAudioRestoration(int percent);
    private static int audioStrength(String value) {
        try { return Math.max(0, Math.min(150, Integer.parseInt(value))); }
        catch (RuntimeException e) { return 100; }
    }
    private static native void nativeDeveloperAccess(boolean allowed);
    private static native boolean nativeRenderTraceRequest();
    private static native String nativeRenderTraceStatus();
    private static native byte[] nativeRenderTraceReport();
    private static boolean sEnhancedVisualTest = false, sEnhancedUnlitTest = false;
    /** The menu opened (true) or closed: the game is held while it shows. */
    static native void nativeMenuOpen(boolean open);
    private static native void nativeMenuState(boolean open, boolean hold, boolean live, boolean blur);
    private static boolean normalHold, updaterHold, admissionFrames, multiplayerSession;
    // Experimental, process-local and intentionally off after a restart.
    private static boolean livePauseExperiment;
    private static void applyMenuState(){
        // Input ownership is independent of simulation. Never pause an online
        // room or its admission/return, even on a different settings tab.
        boolean open=normalHold||updaterHold;
        boolean multiplayerTab=sOpen!=null&&sOpen.mTab==TAB_MULTIPLAYER;
        boolean hold=MenuPausePolicy.hold(normalHold,updaterHold,
                multiplayerTab,multiplayerSession,admissionFrames);
        boolean live=MenuPausePolicy.live(normalHold,updaterHold,multiplayerTab,
                multiplayerSession,admissionFrames,livePauseExperiment)&&sOpen!=null&&!TouchControls.sEditing;
        boolean blur=sOpen==null||AmethystUi.blurEnabled(sOpen.mA);
        nativeMenuState(open,hold,live,blur);
        SettingsMenu menu=sOpen;
        if(menu!=null&&menu.mBackdrop!=null)menu.mA.runOnUiThread(()->{
            if(sOpen==menu&&menu.mBackdrop!=null)menu.mBackdrop.refresh();
        });
    }
    static void multiplayerSession(boolean active){
        if(multiplayerSession==active)return;
        multiplayerSession=active;
        applyMenuState();
    }
    private static void menuHeld(boolean open){
        normalHold=open;applyMenuState();
    }
    static void roomAdmissionFrames(boolean preparing){
        if(admissionFrames==preparing)return;
        admissionFrames=preparing;
        applyMenuState();
    }
    static void updaterHeld(boolean open){
        updaterHold=open;applyMenuState();
        if(open)TouchControls.releaseForMenu();
    }
    static boolean menuSimulationHeld(){
        return MenuPausePolicy.hold(normalHold,updaterHold,sOpen!=null&&sOpen.mTab==TAB_MULTIPLAYER,
                multiplayerSession,admissionFrames);
    }
    static boolean canAutoUpdate(){return !normalHold&&!updaterHold&&!admissionFrames&&!TouchControls.sEditing;}
    static boolean worldInvasionMayAdvertise(){
        return !updaterHold&&!TouchControls.sEditing&&(!normalHold||(sOpen!=null&&sOpen.mTab==TAB_MULTIPLAYER));
    }
    /** Frames shown on screen so far (the FPS counter). */
    static native long nativeFrames();
    static native long nativePresentedFrames();
    static native long nativeGeneratedFrames();
    static native void nativeMemoryPressure();
    static native void nativeMemoryBudget(long avail,long threshold,long total,boolean low);
    static native int nativeWorldActivity();
    static native long nativeVesperProgress();
    static native String nativeOptimizationSummary();
    static native void nativeOptimizationCancel();
    static native void nativeWorldDiagnostics(boolean enabled);
    static native boolean nativeEntityLabPrepare();
    static native boolean nativeEntityLabSpawn(int index,int team,int distanceCm);
    static native boolean nativeEntityLabBatch(int action);
    static native String nativeEntityLabCatalog();
    static native String nativeEntityLabStatus();

    static native int nativeWalkingEstus(int action);
    static native void nativeHacTrial();
    static native byte[] nativePlayerSnapshot(boolean includeMimicDraft);
    static native void nativePlayerMimic(boolean enabled);
    static native void nativePlayerMimicInvader(boolean enabled);
    static native boolean nativePlayerMimicMode(boolean enabled,int palette);
    static native boolean nativePlayerMimicPresent();
    static native void nativePlayerMimicAttacks(boolean enabled);
    static native void nativePlayerMimicDefense(boolean enabled);
    static native int nativePlayerMimicDefenseCapture(int kind);
    static native long[] nativePlayerHealth();
    static native void nativeNetworkEnabled(boolean enabled);
    static native int nativeClientReturn(int action);
    static native int nativeVictoryBanner(int action);
    static native int[] nativeInvasionReward(int action,int token,int souls,int humanity,int resin);
    static native void nativeInvasionRoster(boolean blocked);
    static native byte[] nativeNetworkReport();
    static native int[] nativeNetworkLocal();
    static native byte[] nativeSessionMap();
    static native int[] nativeCombatReceipts();
    static native int[] nativeEnemyHealthSample();
    static native boolean nativeEnemyHealthSubmit(int[] values);
    static native int[] nativePvpReceipts();
    static native boolean nativePvpSubmit(int slot,int generation,int map,int damage,int reaction,int reactionSlot,
                                          int pairParam,int pairStates,int age,int sequence,int pairInstance,
                                          int impact,int stabilityBefore,int stabilityAfter,int reactionToken,int presentationStages,
                                          String participant,String session);
    static native int[] nativePvpAlignmentReceipts();
    static native boolean nativePvpAlignmentSubmit(int slot,int generation,int map,int damage,int reaction,int reactionSlot,
                                          int pairParam,int pairStates,int age,int sequence,int pairInstance,
                                          int impact,int stabilityBefore,int stabilityAfter,int reactionToken,int presentationStages,
                                          String participant,String session,int valid,int x,int y,int z,int yaw,int alignmentFrame);
    static native void nativeGroundSession(int token);
    static native int[] nativeGroundPoll(int token);
    static native boolean nativeGroundSubmit(int token,int[] values);
    static native String nativeGroundStatus();
    static native int[] nativePickupNotices();
    static native int[] nativeAchievementTriggers();
    static native String nativeItemTextureNames();
    static String itemGameDirectory() { return sGameDir; }
    static native int[] nativeWorldProbe();
    static native void nativeWorldReset(int map);
    static native int[] nativeWorldResetStatus();
    static native int[] nativeWorldRegistrySample();
    static native int nativeWorldRegistrySubmit(int[] values);
    static native int[] nativeWorldGateStatus();
    static native void nativeWorldGateSubmit(int[] values);
    static native void nativeNetworkSubmit(int[] values);
    static native void nativeOverlay(boolean enabled);
    static native int[] nativeFrameSamples();
    static native int[] nativeBenchmark(boolean start);
    static native int nativeOutputSize();
    static native void nativeThermal(int status);
    static native void nativeAndroidBatteryMode(boolean enabled);

    /** 1: the GPU samples BC textures itself, 0: it does not (converted on the CPU), -1: not known yet. */
    static native int nativeGpuHasBc();

    // Cheats (native runtime/cheats.h); text as UTF-8 bytes.
    /** "build\tID\tfile" then per cheat "on\tmaster\tname\terror"; empty before the game has started. */
    static native byte[] nativeCheats();
    static native boolean nativeCheatSet(int index, boolean on);
    /** "+added\tunusable", or why nothing was added. */
    static native byte[] nativeCheatAdd(byte[] text);
    /** The first problem with the cheats in `text`, or empty. */
    static native byte[] nativeCheatCheck(byte[] text);
    static native boolean nativeCheatDelete(int index);
    static native byte[] nativeCheatText(int index);
    /** "" until the cheats start, "-" if nothing to report, else the cheats turned off after a crash. */
    static native byte[] nativeCheatWarning();
    static native byte[] nativeProfilePath();
    static native int nativeObservedCharacterSlot();
    static native byte[] nativeProfileRead(String path) throws IOException;

    static final int REQ_DRIVER = 4101, REQ_FOLDER = 4102, REQ_GRAPHICS_IMPORT = 4103, REQ_GRAPHICS_EXPORT = 4104;

    private static String sSettingsPath = "", sDriversDir = "", sRunningDriver = "system", sGameDir = "",
            sDefaultGameDir = "";
    private static volatile String sSaveDir = "";
    private static SettingsMenu sOpen;
    private static SessionDashboard sDashboard;

    static void showDashboard(Activity activity) {
        activity.runOnUiThread(() -> {
            if (sOpen != null || sDashboard != null || TouchControls.sEditing || updaterHold || activity.isFinishing()) return;
            try {
                menuHeld(true);
                TouchControls.releaseForMenu();
                sDashboard = new SessionDashboard(activity, () -> {
                    sDashboard = null;
                    if (sOpen == null && !TouchControls.sEditing) menuHeld(false);
                });
                sDashboard.show();
            } catch (RuntimeException error) {
                android.util.Log.w("DSRNative", "session dashboard unavailable", error);
                sDashboard = null;
                menuHeld(false);
            }
        });
    }
    /** Called by native code at game start. */
    public static void configure(Activity activity, String settingsPath, String driversDir, String runningDriver,
            String gameDir, String defaultGameDir, String saveDir) {
        sSettingsPath = settingsPath;
        sDriversDir = driversDir;
        sRunningDriver = runningDriver == null || runningDriver.isEmpty() ? "system" : runningDriver;
        sGameDir = gameDir;
        sDefaultGameDir = defaultGameDir;
        sSaveDir = saveDir == null ? "" : saveDir;
        Map<String, String> v = readSettings();
        try { nativeAudioRestoration(audioStrength(v.get("vesper_audio_strength"))); }
        catch (UnsatisfiedLinkError e) { android.util.Log.w("DSRNative", "Vesper audio unavailable", e); }
        // Performance mode used to set the geometry cache to 64 MB, now 96 MB: a 64 it set (the value from before it
        // is kept) becomes 96 from the next start.
        if ("1".equals(v.get("performance_mode")) && "64".equals(v.get("geo_cache_mb"))
                && v.get("geo_cache_mb_before_perf") != null && !v.get("geo_cache_mb_before_perf").isEmpty())
            writeSetting("geo_cache_mb", "96");
        Strings.setLanguage(v.containsKey("language") ? v.get("language") : "en-US");
        TouchControls.sRecenter = !"0".equals(v.get("touch_camera_recenter"));
        TouchControls.sSwipe = !"stick".equals(v.get("touch_camera_mode"));  // swipe by default
        TouchControls.setMobileExperience("1".equals(v.get("mobile_experience")));
        TouchControls.sGpuDraw = "gpu".equals(v.get("touch_draw"));
        TouchControls.setLayout(v.get("touch_layout"));
        TouchControls.prepareSkinsDir(settingsPath);
        TouchControls.setSkin(activity, v.get("touch_skin"), settingsPath);
        FpsCounter.apply(activity, v.get("fps_counter"));
        ((GameActivity) activity).setThermalControl("1".equals(v.get("thermal_control")));
        ((GameActivity) activity).refreshAndroidGameMode();
        if (!"0".equals(v.get("keep_alive"))) {  // on unless turned off
            KeepAliveService.apply(activity, true);
            KeepAliveService.askNotificationPermission(activity);
        }
        showFirstLaunchTip(activity);
        checkCheatWarning(activity, 0);
    }

    /**
     * The game crashed last time soon after cheats started: they were turned off (runtime/cheats.cpp). Tells the
     * player once, when the cheats have started (polled for up to a minute).
     */
    private static void checkCheatWarning(final Activity activity, final int attempt) {
        new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(() -> {
            if (activity.isFinishing()) return;
            String w;
            try {
                w = str(nativeCheatWarning());
            } catch (Throwable e) {
                return;
            }
            if (w.isEmpty()) {
                if (attempt < 30) checkCheatWarning(activity, attempt + 1);
                return;
            }
            if (w.equals("-")) return;
            if (sOpen != null || sDashboard != null || TouchControls.sEditing || updaterHold) {  // after the menu or editor closes
                final String names = w;
                new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(
                        () -> showCheatWarning(activity, names), 3000);
                return;
            }
            showCheatWarning(activity, w);
        }, attempt == 0 ? 2500 : 2000);
    }

    private static void showCheatWarning(final Activity activity, final String names) {
        if (activity.isFinishing()) return;
        try {
            EnhancedDialog d = new EnhancedDialog.Builder(activity)
                    .setTitle(Strings.t("cheat_crash_t"))
                    .setMessage(Strings.t("cheat_crash", names))
                    .setPositiveButton(Strings.t("ok"), null)
                    .create();
            d.setOnDismissListener(x -> {
                if (sOpen == null && !TouchControls.sEditing) menuHeld(false);
            });
            menuHeld(true);  // the game waits while it shows
            GameActivity.showImmersive(d);
        } catch (Exception e) {
            android.util.Log.w("DSRNative", "cheats: could not show the crash warning", e);
        }
    }

    /** The first time the game starts: how to open this menu. */
    private static void showFirstLaunchTip(final Activity activity) {
        final SharedPreferences prefs = activity.getSharedPreferences("dsrnative", Context.MODE_PRIVATE);
        if (prefs.getBoolean("menu_tip_shown", false)) return;
        activity.runOnUiThread(() -> new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(() -> {
            if (activity.isFinishing() || sOpen != null || sDashboard != null || TouchControls.sEditing || updaterHold) return;
            try {
                EnhancedDialog d = new EnhancedDialog.Builder(activity)
                        .setTitle(Strings.t("tip_t"))
                        .setMessage(Strings.t("tip") + " " + Strings.t("tip_swipe"))
                        .setPositiveButton(Strings.t("ok"), null)
                        .create();
                d.setOnDismissListener(x -> {
                    if (sOpen == null && !TouchControls.sEditing) menuHeld(false);
                });
                menuHeld(true);  // the game waits while the tip shows
                GameActivity.showImmersive(d);
                prefs.edit().putBoolean("menu_tip_shown", true).apply();
            } catch (Exception e) {
                android.util.Log.w("DSRNative", "settings menu: could not show the first-launch tip", e);
            }
        }, 1500));
    }

    /** Called by native code for the back gesture, edge swipe and controller shortcut. */
    public static void show(final Activity activity) {
        showDashboard(activity);
    }

    static void showSettings(final Activity activity) {
        activity.runOnUiThread(() -> {
            if (sOpen != null || sDashboard != null || TouchControls.sEditing || updaterHold) return;
            try {
                new SettingsMenu(activity).open(1);
            } catch (Exception e) {
                android.util.Log.w("DSRNative", "settings menu: could not open", e);
                sOpen = null;
                menuHeld(false);
            }
        });
    }

    /** From GameActivity.onActivityResult: true if the result was for the menu. */
    static boolean onActivityResult(Activity activity, int requestCode, int resultCode, Intent data) {
        if (requestCode != REQ_DRIVER && requestCode != REQ_FOLDER && requestCode != REQ_GRAPHICS_IMPORT && requestCode != REQ_GRAPHICS_EXPORT) return false;
        Uri uri = resultCode == Activity.RESULT_OK && data != null ? data.getData() : null;
        if (sOpen == null || uri == null) return true;
        if (requestCode == REQ_GRAPHICS_IMPORT) sOpen.importGraphicsPackage(uri);
        else if (requestCode == REQ_GRAPHICS_EXPORT) sOpen.exportGraphicsPackage(uri);
        else if (requestCode == REQ_DRIVER)
            sOpen.importDriver(uri);
        else
            sOpen.chooseGameFolder(uri);
        return true;
    }

    // ---- settings.txt -------------------------------------------------------------------------------------------

    /** key -> value of settings.txt (the last line for a key wins, as in native code). */
    static Map<String, String> readSettings() {
        Map<String, String> m = new HashMap<>();
        try (BufferedReader r = new BufferedReader(new FileReader(sSettingsPath))) {
            String line;
            while ((line = r.readLine()) != null) {
                String t = line.trim();
                if (t.isEmpty() || t.startsWith("#")) continue;
                int eq = t.indexOf('=');
                if (eq <= 0) continue;
                m.put(t.substring(0, eq).trim(), t.substring(eq + 1).trim());
            }
        } catch (IOException e) {
            android.util.Log.w("DSRNative", "settings menu: cannot read " + sSettingsPath, e);
        }
        return m;
    }

    /** Sets key = value in settings.txt: every line of the key is replaced, or a line appended. */
    static boolean writeSetting(String key, String value) {
        return writeSettings(java.util.Collections.singletonMap(key, value));
    }

    private static synchronized boolean writeSettings(Map<String, String> values) {
        Map<String, String> missing = new java.util.LinkedHashMap<>(values);
        List<String> lines = new ArrayList<>();
        File f = new File(sSettingsPath);
        if (f.exists()) {
            try (BufferedReader r = new BufferedReader(new FileReader(f))) {
                String line;
                while ((line = r.readLine()) != null) lines.add(line);
            } catch (IOException e) {
                return false;
            }
        }

        for (int i = lines.size() - 1; i >= 0; i--) {
            String t = lines.get(i).trim();
            if (t.startsWith("#")) continue;
            int eq = t.indexOf('=');
            if (eq <= 0) continue;
            String key = t.substring(0, eq).trim();
            if (!values.containsKey(key)) continue;
            if (values.get(key) == null) lines.remove(i);
            else lines.set(i, key + " = " + values.get(key));
            missing.remove(key);
        }
        for (Map.Entry<String, String> entry : missing.entrySet())
            if (entry.getValue() != null) lines.add(entry.getKey() + " = " + entry.getValue());
        File tmp = null;
        try {
            tmp = File.createTempFile("settings-", ".tmp", f.getParentFile());
            try (FileWriter w = new FileWriter(tmp)) {
                for (String line : lines) {
                    w.write(line);
                    w.write('\n');
                }
            }
            java.nio.file.Files.move(tmp.toPath(), f.toPath(),
                    java.nio.file.StandardCopyOption.ATOMIC_MOVE, java.nio.file.StandardCopyOption.REPLACE_EXISTING);
            return true;
        } catch (IOException e) {
            if (tmp != null) tmp.delete();
            android.util.Log.w("DSRNative", "settings menu: cannot write " + sSettingsPath, e);
            return false;
        }
    }

    // ---- folders ------------------------------------------------------------------------------------------------

    /** A folder picked with ACTION_OPEN_DOCUMENT_TREE as a file path (the app has "All files access"). */
    static String treeToPath(Uri uri) {
        try {
            String id = DocumentsContract.getTreeDocumentId(uri);
            if (id == null) return null;
            if (id.startsWith("raw:")) return id.substring(4);
            if ("com.android.providers.downloads.documents".equals(uri.getAuthority()) && "downloads".equals(id))
                return Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS).getPath();
            int c = id.indexOf(':');
            if (c < 0) return null;
            String volume = id.substring(0, c), rel = id.substring(c + 1);
            String root = "primary".equalsIgnoreCase(volume) ? Environment.getExternalStorageDirectory().getPath()
                                                             : "/storage/" + volume;
            while (rel.endsWith("/")) rel = rel.substring(0, rel.length() - 1);
            return rel.isEmpty() ? root : root + "/" + rel;
        } catch (Exception e) {
            return null;
        }
    }

    /** The files a game folder must hold: the program and the data archives the game opens at start-up. */
    static final String[] GAME_FILES = {"exefs/main", "dvdbnd0.bhd5", "dvdbnd0.bdt", "dvdbnd1.bhd5", "dvdbnd1.bdt"};

    /** The required game files missing from a folder, comma separated ("" when complete). */
    static String missingGameFiles(String dir) {
        StringBuilder b = new StringBuilder();
        for (String f : GAME_FILES)
            if (!validGameFile(new File(dir, f))) b.append(b.length() == 0 ? "" : ", ").append(f);
        return b.toString();
    }

    private static boolean validGameFile(File f) {
        return f.isFile() && f.canRead() && f.length() > 0;
    }

    private static int presentGameFiles(File dir) {
        int n = 0;
        for (String f : GAME_FILES)
            if (validGameFile(new File(dir, f))) n++;
        return n;
    }

    /** The folder itself, its game/ subfolder or (for an exefs folder) its parent. */
    private static File[] gameRootCandidates(String path) {
        File p = new File(path);
        File parent = p.getName().equals("exefs") ? p.getParentFile() : null;
        return new File[] {p, new File(p, "GameData"), new File(p, "game"), parent};
    }

    /** The game's root in or around a chosen folder (holding exefs/main and the data archives), or null. */
    static String findGameRoot(String path) {
        if (path == null) return null;
        for (File c : gameRootCandidates(path))
            if (c != null && presentGameFiles(c) == GAME_FILES.length) return c.getPath();
        return null;
    }

    /** A folder in or around the chosen one with part of the game (not all of it), or null. */
    static String findPartialGameRoot(String path) {
        if (path == null) return null;
        for (File c : gameRootCandidates(path))
            if (c != null && presentGameFiles(c) > 0) return c.getPath();
        return null;
    }

    // ---- the menu -----------------------------------------------------------------------------------------------

    static final int GOLD = AmethystUi.ACCENT, PANEL = AmethystUi.PANEL, CARD = AmethystUi.CARD,
            TEXT = AmethystUi.TEXT, DIM = AmethystUi.DIM; // Legacy name retained for callers.

    private final Activity mA;
    private final float mDp;
    private Dialog mDialog;
    private LinearLayout mBody;
    private ScrollView mScroll;
    private ScrollView mTabScroll;
    private TextView mPageTitle;
    private AmethystUi.Backdrop mBackdrop;
    private static final int[] NAV_ORDER = {1, 2, 0, 3, 5, 6, 4};
    private MultiplayerTab multiplayerTab;
    private static final String[] TAB_KEYS = {"tab_driver", "tab_settings", "tab_graphics", "tab_touch",
            "tab_language", "tab_multiplayer", "tab_updates"};
    private static final int TAB_GRAPHICS = 2, TAB_TOUCH = 3, TAB_LANGUAGE = 4, TAB_MULTIPLAYER = 5, TAB_UPDATES = 6;
    private final TextView[] mTabs = new TextView[TAB_KEYS.length];
    private static final String[] TAB_ICONS={"driver","settings","graphics","touch","language","multiplayer","download"};
    private TextView mHint, mBack, mQuit, mScaleLabel;
    private int mTab = 0;
    private boolean mEditingLayout;
    private Map<String, String> mValues = new HashMap<>();

    private SettingsMenu(Activity a) {
        mA = a;
        mDp = a.getResources().getDisplayMetrics().density;
    }

    int dp(float v) {
        return Math.round(v * mDp);
    }

    private void open(int tab) {
        mTab = tab;
        sOpen = this;
        menuHeld(true);
        TouchControls.releaseForMenu();
        mValues = readSettings();

        LinearLayout root = new LinearLayout(mA);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(dp(12), dp(8), dp(12), dp(8));
        root.setBackground(AmethystUi.framed(mA));

        LinearLayout header = new LinearLayout(mA);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        android.widget.ImageView logo = new android.widget.ImageView(mA);
        logo.setImageResource(R.mipmap.ic_launcher_foreground);
        logo.setScaleType(android.widget.ImageView.ScaleType.FIT_CENTER);
        logo.setContentDescription("Reforged Mobile");
        header.addView(logo, new LinearLayout.LayoutParams(dp(52), dp(48)));
        LinearLayout brand = new LinearLayout(mA);
        brand.setOrientation(LinearLayout.VERTICAL);
        TextView title = text("REFORGED MOBILE", 18, TEXT, true);
        title.setSingleLine(true);
        title.setEllipsize(android.text.TextUtils.TruncateAt.END);
        title.setLetterSpacing(0.02f);
        brand.addView(title);
        TextView edition = text("A M E T H Y S T", 10, GOLD, true);
        brand.addView(edition);
        header.addView(brand, new LinearLayout.LayoutParams(0, -2, 1f));
        mBack = chip("", true);
        MenuIcons.apply(mBack, "close");
        mBack.setContentDescription(Strings.t("close"));
        mBack.setOnClickListener(v -> closeAnimated());
        narrow(mBack);
        LinearLayout.LayoutParams blp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        blp.leftMargin = dp(8);
        header.addView(mBack, blp);
        ScrollView tabScroll = mTabScroll = new ScrollView(mA);
        tabScroll.setVerticalScrollBarEnabled(false);
        tabScroll.setFillViewport(true);
        LinearLayout tabs = new LinearLayout(mA);
        tabs.setOrientation(LinearLayout.VERTICAL);
        tabs.setPadding(dp(6),dp(6),dp(6),dp(6));
        tabs.setBackground(AmethystUi.surface(mA, PANEL, 8, AmethystUi.BORDER));
        for (int t : NAV_ORDER) {
            mTabs[t] = chip("", true);
            MenuIcons.apply(mTabs[t],TAB_ICONS[t]);
            mTabs[t].setOnClickListener(v -> { if (mTab != t) showTab(t); });
            mTabs[t].setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
            mTabs[t].setMinHeight(dp(44));
            mTabs[t].setPadding(dp(9),dp(8),dp(6),dp(8));
            LinearLayout.LayoutParams item = new LinearLayout.LayoutParams(-1,-2);
            item.bottomMargin = dp(5);
            tabs.addView(mTabs[t],item);
        }
        tabScroll.addView(tabs,new ScrollView.LayoutParams(-1,-2));
        // Quit: ends the game (TV boxes and controllers have no easy way to close the app). Asks first.
        mQuit = chip("", true);
        MenuIcons.apply(mQuit,"exit");
        mQuit.setOnClickListener(v -> confirmExit());
        narrow(mQuit);
        LinearLayout.LayoutParams qlp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        qlp.leftMargin = dp(8);
        header.addView(mQuit, qlp);
        root.addView(header);
        View divider = new View(mA);
        divider.setBackgroundColor(AmethystUi.BORDER);
        root.addView(divider, new LinearLayout.LayoutParams(-1, dp(1)));
        LinearLayout workspace = new LinearLayout(mA);
        workspace.setOrientation(LinearLayout.HORIZONTAL);
        workspace.setPadding(0,dp(8),0,0);
        root.addView(workspace,new LinearLayout.LayoutParams(-1,0,1));
        int navWidth = Math.min(dp(170), Math.round(mA.getResources().getDisplayMetrics().widthPixels * .26f));
        workspace.addView(tabScroll,new LinearLayout.LayoutParams(navWidth,-1));
        LinearLayout page = new LinearLayout(mA);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setPadding(dp(12),0,0,0);
        workspace.addView(page,new LinearLayout.LayoutParams(0,-1,1));
        mPageTitle = text("",21,TEXT,true);
        mPageTitle.setPadding(0,0,0,dp(5));
        page.addView(mPageTitle);
        mHint = text("", 11, DIM, false);
        mHint.setMaxLines(2);
        mHint.setEllipsize(android.text.TextUtils.TruncateAt.END);
        mHint.setPadding(dp(2), dp(1), dp(2), dp(6));
        page.addView(mHint);
        relabel();

        mScroll = new ScrollView(mA);
        mScroll.setFillViewport(true);
        mBody = new LinearLayout(mA);
        mBody.setOrientation(LinearLayout.VERTICAL);
        mBody.setPadding(dp(2),0,dp(2),dp(8));
        mScroll.setClipToPadding(false);
        mScroll.addView(mBody, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        page.addView(mScroll, new LinearLayout.LayoutParams(-1, 0, 1));

        mDialog = new Dialog(mA);
        mDialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        mDialog.setContentView(root);
        Window w = mDialog.getWindow();
        if (w != null) {
            w.addFlags(WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED);
            w.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
        }
        mDialog.setCanceledOnTouchOutside(false);
        mBackdrop = new AmethystUi.Backdrop(mA, mDialog, root);
        mDialog.setOnDismissListener(d -> {
            if (mBackdrop != null) mBackdrop.dispose();
            stopMultiplayer();
            sOpen = null;
            if (!mEditingLayout) menuHeld(false);  // the layout editor keeps the game held
        });
        mDialog.setOnKeyListener((d, keyCode, e) -> {
            boolean down = e.getAction() == KeyEvent.ACTION_DOWN;
            switch (keyCode) {
                case KeyEvent.KEYCODE_BUTTON_A:
                case KeyEvent.KEYCODE_BACK:
                case KeyEvent.KEYCODE_ESCAPE:
                    if (down && e.getRepeatCount() == 0) closeAnimated();
                    return true;
                case KeyEvent.KEYCODE_BUTTON_B: {
                    if (down && e.getRepeatCount() == 0) {
                        View f = mDialog.getCurrentFocus();
                        if (f instanceof EditText) {
                            android.view.inputmethod.InputMethodManager imm =
                                    (android.view.inputmethod.InputMethodManager)mA.getSystemService(Context.INPUT_METHOD_SERVICE);
                            if (imm != null) imm.showSoftInput(f, android.view.inputmethod.InputMethodManager.SHOW_IMPLICIT);
                        } else if (f != null) f.performClick();
                    }
                    return true;
                }
                case KeyEvent.KEYCODE_BUTTON_L1:
                    if (down && e.getRepeatCount() == 0) showTab(adjacentTab(-1));
                    return true;
                case KeyEvent.KEYCODE_BUTTON_R1:
                    if (down && e.getRepeatCount() == 0) showTab(adjacentTab(1));
                    return true;
                case KeyEvent.KEYCODE_BUTTON_START:
                case KeyEvent.KEYCODE_BUTTON_SELECT:
                    return true;  // the - and + that opened the menu: nothing
                default:
                    return false;
            }
        });
        showTab(tab);
        GameActivity.showImmersive(mDialog);
        if (w != null) {
            DisplayMetrics m = mA.getResources().getDisplayMetrics();
            w.setLayout(Math.round(m.widthPixels * 0.96f), Math.round(m.heightPixels * 0.95f));
        }
        mBackdrop.open();
        mTabs[tab].requestFocus();
    }

    private void closeAnimated() {
        if (mBackdrop != null) mBackdrop.close(); else mDialog.dismiss();
    }

    private int adjacentTab(int direction) {
        for (int i=0;i<NAV_ORDER.length;i++) if (NAV_ORDER[i]==mTab)
            return NAV_ORDER[(i+direction+NAV_ORDER.length)%NAV_ORDER.length];
        return NAV_ORDER[0];
    }

    /** Texts of the tabs, quit action and hint, in the menu's language. */
    private void relabel() {
        for (int i = 0; i < mTabs.length; i++) mTabs[i].setText(Strings.t(TAB_KEYS[i]));
        mQuit.setText(Strings.t("quit"));
        mHint.setText(Strings.t("hint"));
        mPageTitle.setText(Strings.t(TAB_KEYS[mTab]));
    }

    private void showTab(int tab) {
        stopMultiplayer();
        mTab = tab;
        applyMenuState();
        mPageTitle.setText(Strings.t(TAB_KEYS[tab]));
        for (int i = 0; i < mTabs.length; i++) {
            boolean selected = i == tab;
            if (mTabs[i].isSelected() != selected) mTabs[i].setSelected(selected);
        }
        mBody.removeAllViews();
        mScaleLabel = null;
        preset = null;
        presetCards = null;
        mValues = readSettings();
        mValues.put("enhanced_visual_test", sEnhancedVisualTest && enhancedRenderingAvailable() ? "1" : "0");
        mValues.put("enhanced_unlit_test", sEnhancedUnlitTest && enhancedRenderingAvailable() ? "1" : "0");
        switch (tab) {
            case 0: buildDriverTab(); break;
            case 1: buildSettingsTab(); break;
            case TAB_GRAPHICS: buildGraphicsTab(); break;
            case TAB_TOUCH: buildTouchTab(); break;
            case TAB_MULTIPLAYER:
                if (mA instanceof GameActivity) {
                    multiplayerTab = new MultiplayerTab(this, (GameActivity) mA, mBody);
                    requestMultiplayerProfiles(multiplayerTab, false);
                }
                break;
            case TAB_UPDATES: buildUpdatesTab(); break;
            default: buildLanguageTab(); break;
        }
        mScroll.scrollTo(0, 0);
        mTabScroll.post(() -> {
            TextView selected = mTabs[mTab];
            int offset = mTabScroll.getScrollY();
            if (selected.getTop() < offset) mTabScroll.smoothScrollTo(0,selected.getTop());
            else if (selected.getBottom() > offset + mTabScroll.getHeight())
                mTabScroll.smoothScrollTo(0,selected.getBottom()-mTabScroll.getHeight());
        });
    }

    private void stopMultiplayer() {
        if (multiplayerTab == null) return;
        multiplayerTab.close();
        multiplayerTab = null;
    }

    void requestMultiplayerProfiles(MultiplayerTab tab, boolean force) {
        requestMultiplayerProfiles(tab, force, 2);
    }

    private void requestMultiplayerProfiles(MultiplayerTab tab, boolean force, int remaining) {
        if (sOpen != this || multiplayerTab != tab) return;
        final String directory = sSaveDir;
        PROFILE_IO.execute(() -> {
            int before = nativeObservedCharacterSlot();
            String pathBefore = new String(nativeProfilePath(), java.nio.charset.StandardCharsets.UTF_8);
            ProfileSnapshot snapshot = readProfileSnapshot(directory, force);
            int after = nativeObservedCharacterSlot();
            String pathAfter = new String(nativeProfilePath(), java.nio.charset.StandardCharsets.UTF_8);
            final int observedSlot = before == after && !pathBefore.isEmpty()
                    && pathBefore.equals(pathAfter) && new File(pathBefore).getAbsolutePath().equals(snapshot.path)
                    ? after : -1;
            profileHandler.post(() -> {
                if (sOpen != this || multiplayerTab != tab) return;
                if (remaining > 0 && snapshot.result.status == SaveReader.Status.CHANGING) {
                    profileHandler.postDelayed(() -> requestMultiplayerProfiles(tab, false, remaining - 1), 1500);
                } else {
                    tab.showProfiles(snapshot.result, observedSlot);
                }
            });
        });
    }

    // ---- Character profile (local save, no runtime hooks) -----------------------------------------------------
    private static final SaveReader PROFILE_READER = new SaveReader();
    private static final java.util.concurrent.ExecutorService PROFILE_IO =
            java.util.concurrent.Executors.newSingleThreadExecutor(r -> {
                Thread t = new Thread(r, "DSR-save-profile");
                t.setDaemon(true);
                return t;
            });
    private final android.os.Handler profileHandler = new android.os.Handler(android.os.Looper.getMainLooper());
    private static final class ProfileSnapshot {
        final SaveReader.Result result;
        final String path, diagnostic;
        ProfileSnapshot(SaveReader.Result result, String path, String diagnostic) {
            this.result = result;
            this.path = path;
            this.diagnostic = diagnostic;
        }
    }

    // The global world directory must not depend on opening the multiplayer tab.
    // Read the same validated active profile on the existing background worker.
    static void readActiveMultiplayerProfile(java.util.function.Consumer<SaveReader.Profile> callback){
        final String directory=sSaveDir;
        PROFILE_IO.execute(()->{
            SaveReader.Profile found=null;
            try{
                int before=nativeObservedCharacterSlot();
                String pathBefore=new String(nativeProfilePath(),java.nio.charset.StandardCharsets.UTF_8);
                ProfileSnapshot snapshot=readProfileSnapshot(directory,false);
                int after=nativeObservedCharacterSlot();
                String pathAfter=new String(nativeProfilePath(),java.nio.charset.StandardCharsets.UTF_8);
                if(before>=0&&before==after&&!pathBefore.isEmpty()&&pathBefore.equals(pathAfter)&&
                   new File(pathBefore).getAbsolutePath().equals(snapshot.path)&&snapshot.result.status==SaveReader.Status.OK)
                    for(SaveReader.Profile profile:snapshot.result.profiles)
                        if(profile.slot==after){found=profile;break;}
            }catch(RuntimeException|UnsatisfiedLinkError ignored){}
            final SaveReader.Profile result=found;
            new android.os.Handler(android.os.Looper.getMainLooper()).post(()->callback.accept(result));
        });
    }

    private static ProfileSnapshot readProfileSnapshot(String directory, boolean force) {
        String path = directory;
        try {
            String opened = new String(nativeProfilePath(), java.nio.charset.StandardCharsets.UTF_8);
            File save = SaveReader.locate(directory.isEmpty() ? null : new File(directory),
                    opened.isEmpty() ? null : new File(opened));
            if (save != null) path = save.getAbsolutePath();
            SaveReader.Result loaded = PROFILE_READER.read(save, force);
            String diagnostic = null;
            if (save != null && (loaded.status == SaveReader.Status.MISSING
                    || loaded.status == SaveReader.Status.UNREADABLE)) {
                try {
                    loaded = SaveReader.fromNative(nativeProfileRead(path));
                } catch (IOException | SecurityException error) {
                    diagnostic = error.getMessage();
                }
            }
            return new ProfileSnapshot(loaded, path, diagnostic == null ? "" : diagnostic);
        } catch (SecurityException error) {
            return new ProfileSnapshot(SaveReader.fromNative(null), path, "");
        }
    }

    // ---- Graphics tab -------------------------------------------------------------------------------------------

    private TextView preset;
    private TextView[] presetCards;
    private int graphicsPage = 0;
    private static final String[] PROFILE_KEYS = {"render_scale", "fxaa", "shadow_quality", "anisotropy",
            "async_pipelines", "present_mode", "xclipse_enhanced"};
    private static final String[][] PROFILE_VALUES = {
            {"1.00", "2", "3", "8", "0", "fifo", "0"},
            {"0.85", "1", "2", "4", "0", "fifo", "0"},
            {"0.75", "0", "1", "2", "0", "mailbox", "0"},
            {"1.00", "2", "2", "4", "0", "mailbox", "1"}
    };
    private String[] presetNames() {
        return new String[]{Strings.t("quality"), Strings.t("balanced"), Strings.t("performance"), "Xclipse A56"};
    }
    private void refreshPreset() {
        if (preset == null && presetCards == null) return;
        String current = Strings.t("custom");
        for (int i = 0; i < PROFILE_VALUES.length; i++) {
            boolean match = true;
            for (int k = 0; k < PROFILE_KEYS.length; k++) match &= same(PROFILE_VALUES[i][k], mValues.get(PROFILE_KEYS[k]));
            if (match) current = presetNames()[i];
            if (presetCards != null && presetCards[i] != null) presetCards[i].setSelected(match);
        }
        if (preset != null) preset.setText(Strings.t("graphics_preset")+"  /  "+current);
    }
    private boolean enhancedRenderingAvailable() {
        return mA instanceof GameActivity && ((GameActivity)mA).developerActive();
    }
    private void addEnhancedRenderingShortcut() {
        if (!enhancedRenderingAvailable()) return;
        TextView graphics = chip(Strings.t("enhanced_rendering"), false);
        MenuIcons.apply(graphics,"graphics");
        graphics.setOnClickListener(v -> {
            if (enhancedRenderingAvailable()) {graphicsPage=1;showTab(TAB_GRAPHICS);}
        });
        mBody.addView(graphics);
    }
    private void buildEnhancedRenderingControls() {
        if (mA instanceof GameActivity) syncEnhancedDeveloperAccess((GameActivity)mA);
        section("Vesper Graphic Rendering · Experimental");
        toggle("vesper_graphic_rendering",
                pkgText("Enable Vesper Graphic Rendering", "Ativar Vesper Graphic Rendering"),
                pkgText("Experimental Filament world-renderer migration. Phase 1 prepares the control path only; "
                        + "the original Vulkan renderer remains active until Filament is integrated and validated. Restart required.",
                        "Migração experimental do renderizador de mundo para Filament. A fase 1 prepara apenas o controle; "
                        + "o Vulkan original continua ativo até a integração e validação do Filament. Exige reiniciar."),
                "1", "0", "0");
        section("Enhanced Super Resolution (Experimental)");
        choice("esr_quality", Strings.t("esr_quality_t"), Strings.t("esr_quality_n")+" "+Strings.t("graphics_live_note"),
                new String[]{"0","1","2","3","4"}, new String[]{Strings.t("off"),Strings.t("water_low"),Strings.t("water_medium"),Strings.t("water_high"),Strings.t("water_ultra")}, "0");
        choice("esr_precision", Strings.t("esr_precision_t"), Strings.t("esr_precision_n")+" "+Strings.t("graphics_live_note"),
                new String[]{"0","1","2"},new String[]{"Auto","Relaxed","FP32"}, "0");
        toggle("esr_adaptive", Strings.t("esr_adaptive_t"), Strings.t("esr_adaptive_n")+" "+Strings.t("graphics_live_note"), "1", "0", "0");
        choice("esr_depth", Strings.t("esr_depth_t"), Strings.t("esr_depth_n")+" "+Strings.t("graphics_live_note"),
                new String[]{"0","25","50","65","80","100"},new String[]{"0%","25%","50%","65%","80%","100%"}, "65");
        choice("esr_aa", Strings.t("esr_aa_t"), Strings.t("graphics_live_note"),
                new String[]{"0","25","50","75","100"},new String[]{"0%","25%","50%","75%","100%"}, "75");
        choice("esr_sharpness", Strings.t("esr_sharpness_t"), Strings.t("graphics_live_note"),
                new String[]{"0","25","45","60","80","100"},new String[]{"0%","25%","45%","60%","80%","100%"}, "45");
        choice("esr_temporal", Strings.t("esr_temporal_t"), Strings.t("esr_temporal_n")+" "+Strings.t("graphics_live_note"),
                new String[]{"0","25","50","75","100"},new String[]{Strings.t("off"),"25%","50%","75%","100%"}, "0");
        toggle("esr_capture", Strings.t("esr_capture_t"), Strings.t("esr_capture_n") + " " + Strings.t("graphics_live_note"), "1", "0", "0");
        section("Reforged Post-processing");
        choice("fxaa", Strings.t("enhanced_aa_t"), Strings.t("enhanced_aa_n") + " " + Strings.t("graphics_live_note"),
                new String[]{"0","1","2","3","4","5","6","7","8","9"},
                new String[]{Strings.t("off"),
                    "FXAA · "+Strings.t("water_low"), "FXAA · "+Strings.t("water_medium"), "FXAA · "+Strings.t("water_high"),
                    "Directional · "+Strings.t("water_low"), "Directional · "+Strings.t("water_medium"), "Directional · "+Strings.t("water_high"),
                    "Hybrid · "+Strings.t("water_low"), "Hybrid · "+Strings.t("water_medium"), "Hybrid · "+Strings.t("water_high")}, "0");
        choice("shadow_quality", Strings.t("shq_t"), Strings.t("shq_n") + " " + Strings.t("changes_next"),
                new String[] {"0", "1", "2", "3"},
                new String[] {Strings.t("shq_off"), Strings.t("shq_low"), Strings.t("shq_med"), Strings.t("shq_high")}, "3");
        toggle("enhanced_post_fx", Strings.t("enhanced_post_fx_t"), Strings.t("enhanced_post_fx_n") + " " + Strings.t("graphics_live_note"), "1", "0", "1");
        toggle("enhanced_grade", Strings.t("enhanced_grade_t"), Strings.t("graphics_live_note"), "1", "0", "1");
        toggle("enhanced_glow", Strings.t("enhanced_glow_t"), Strings.t("graphics_live_note"), "1", "0", "1");
        toggle("enhanced_detail", Strings.t("enhanced_detail_t"), Strings.t("graphics_live_note"), "1", "0", "1");
        toggle("enhanced_vignette", Strings.t("enhanced_vignette_t"), Strings.t("graphics_live_note"), "1", "0", "0");
        toggle("enhanced_bloom", Strings.t("enhanced_bloom_t"), Strings.t("enhanced_bloom_n") + " " + Strings.t("graphics_live_note"), "1", "0", "1");
        toggle("enhanced_exposure", Strings.t("enhanced_exposure_t"), Strings.t("enhanced_exposure_n") + " " + Strings.t("graphics_live_note"), "1", "0", "0");
        toggle("enhanced_ao", Strings.t("enhanced_ao_t"), Strings.t("enhanced_ao_n") + " " + Strings.t("graphics_live_note"), "1", "0", "1");
        choice("enhanced_ao_intensity", Strings.t("enhanced_ao_intensity_t"), Strings.t("graphics_live_note"),
                new String[]{"0","25","50","75","100","125","150","175","200"},
                new String[]{"0%","25%","50%","75%","100%","125%","150%","175%","200%"}, "100");
        toggle("enhanced_dof", Strings.t("enhanced_dof_t"), Strings.t("enhanced_dof_n") + " " + Strings.t("graphics_live_note"), "1", "0", "1");
        choice("enhanced_dof_focus", Strings.t("enhanced_dof_focus_t"), Strings.t("enhanced_dof_focus_n") + " " + Strings.t("graphics_live_note"),
                new String[]{"0","1","2"}, new String[]{Strings.t("enhanced_focus_near"),Strings.t("enhanced_focus_mid"),Strings.t("enhanced_focus_far")}, "1");
        choice("enhanced_motion_blur", Strings.t("enhanced_motion_blur_t"), Strings.t("enhanced_motion_blur_n") + " " + Strings.t("graphics_live_note"),
                new String[]{"0","1","2","3"}, new String[]{Strings.t("off"),Strings.t("shq_low"),Strings.t("shq_med"),Strings.t("shq_high")}, "1");
        section("Enhanced Phantom");
        choice("enhanced_phantom_quality", Strings.t("enhanced_phantom_quality_t"), Strings.t("enhanced_phantom_quality_n") + " " + Strings.t("graphics_live_note"),
                new String[]{"0","1","2","3","4"}, new String[]{Strings.t("off"),Strings.t("water_low"),Strings.t("water_medium"),Strings.t("water_high"),Strings.t("water_ultra")}, "2");
        section(Strings.t("enhanced_water_section"));
        toggle("enhanced_water", Strings.t("enhanced_water_t"), Strings.t("enhanced_water_n") + " " + Strings.t("graphics_live_note"), "1", "0", "0");
        choice("enhanced_water_quality", Strings.t("enhanced_water_quality_t"), Strings.t("enhanced_water_quality_n") + " " + Strings.t("graphics_live_note"),
                new String[]{"0","1","2","3"}, new String[]{Strings.t("water_low"),Strings.t("water_medium"),Strings.t("water_high"),Strings.t("water_ultra")}, "1");
        if (!enhancedRenderingAvailable()) return;
        toggle("enhanced_unlit_test", Strings.t("enhanced_unlit_test_t"), Strings.t("enhanced_unlit_test_n"), "1", "0", "0");
        toggle("enhanced_visual_test", Strings.t("enhanced_visual_test_t"), Strings.t("enhanced_visual_test_n"), "1", "0", "0");
        section("Native Render Profiler");
        note("One complete frame · metadata and GPU timestamps only · no shader export");
        TextView status = chip("Status: " + nativeRenderTraceStatus(), false);
        status.setOnClickListener(v -> {
            if (enhancedRenderingAvailable()) status.setText("Status: " + nativeRenderTraceStatus());
        });
        mBody.addView(status);
        TextView capture = chip("Capture render diagnostic", false);
        MenuIcons.apply(capture,"pulse");
        capture.setOnClickListener(v -> {
            if (!enhancedRenderingAvailable() || !syncEnhancedDeveloperAccess((GameActivity)mA)) return;
            if (nativeRenderTraceRequest()) {
                mDialog.dismiss();
                toast("Render diagnostic armed. Resume gameplay, then reopen Graphics to export.");
            } else toast("Render diagnostic unavailable or already running.");
        });
        mBody.addView(capture);
        TextView export = chip("Export render diagnostic (.txt)", false);
        MenuIcons.apply(export,"download");
        export.setOnClickListener(v -> {
            if (!enhancedRenderingAvailable() || !syncEnhancedDeveloperAccess((GameActivity)mA)) return;
            byte[] report = nativeRenderTraceReport();
            if (report == null || report.length == 0) {
                status.setText("Status: " + nativeRenderTraceStatus());
                toast("Resume gameplay until the report is ready.");
                return;
            }
            File dest = new File(mA.getFilesDir(),
                    "render_diagnostic_" + System.currentTimeMillis() + ".txt");
            try (FileOutputStream out = new FileOutputStream(dest)) {
                out.write(report);
                popup("Native Render Profiler", "Saved: " + dest.getAbsolutePath());
            } catch (IOException e) {
                popup("Native Render Profiler", "Export failed: " + e.getMessage());
            }
        });
        mBody.addView(export);
    }
    /** Category navigation is separate from the global sidebar; each page creates only its own controls. */
    private void buildGraphicsTab() {
        HorizontalScrollView strip = new HorizontalScrollView(mA);
        strip.setHorizontalScrollBarEnabled(false);
        LinearLayout bar = new LinearLayout(mA);
        bar.setOrientation(LinearLayout.HORIZONTAL);
        String[] labels = {Strings.t("graphics_preset"), "Enhanced / Vesper", Strings.t("sec_display"),
                Strings.t("sec_quality"), Strings.t("sec_gpu"), pkgText("Packages","Pacotes")};
        for(int i=0;i<labels.length;i++){
            final int page=i;
            TextView item=chip(labels[i],true);
            item.setSelected(graphicsPage==i);
            item.setOnClickListener(v->{graphicsPage=page;showTab(TAB_GRAPHICS);});
            LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(-2,-2);
            lp.rightMargin=dp(5);
            bar.addView(item,lp);
        }
        strip.addView(bar);
        mBody.addView(strip,new LinearLayout.LayoutParams(-1,-2));
        strip.post(()->{if(graphicsPage<bar.getChildCount())strip.smoothScrollTo(bar.getChildAt(graphicsPage).getLeft(),0);});
        switch(graphicsPage){
            case 1: buildEnhancedRenderingControls(); break;
            case 2: buildGraphicsDisplay(); break;
            case 3: buildGraphicsQuality(); break;
            case 4: buildGraphicsGpu(); break;
            case 5: buildGraphicsPackages(); break;
            default: buildGraphicsProfiles(); break;
        }
    }

    private LinearLayout panel(){
        LinearLayout v=new LinearLayout(mA);
        v.setOrientation(LinearLayout.VERTICAL);
        v.setPadding(dp(12),dp(10),dp(12),dp(10));
        v.setBackground(AmethystUi.surface(mA,CARD,8,AmethystUi.BORDER));
        return v;
    }

    private void buildGraphicsProfiles(){
        section(Strings.t("graphics_preset"));
        LinearLayout profiles=panel();
        preset=text("",16,GOLD,true);
        profiles.addView(preset);
        presetCards=new TextView[PROFILE_VALUES.length];
        String[] names=presetNames();
        String[] descriptions={pkgText("Visual fidelity","Fidelidade visual"),pkgText("Quality and speed","Qualidade e fluidez"),
                pkgText("Lower GPU load","Menor carga gráfica"),"Samsung Xclipse"};
        for(int rowIndex=0;rowIndex<2;rowIndex++){
            LinearLayout row=new LinearLayout(mA);
            row.setOrientation(LinearLayout.HORIZONTAL);
            for(int col=0;col<2;col++){
                final int index=rowIndex*2+col;
                TextView card=chip(names[index]+"\n"+descriptions[index],false);
                card.setMinHeight(dp(70));
                card.setGravity(Gravity.CENTER);
                MenuIcons.apply(card,index==2?"pulse":index==3?"driver":"graphics");
                card.setOnClickListener(v->applyGraphicsProfile(index));
                presetCards[index]=card;
                LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(0,-2,1);
                lp.setMargins(dp(3),dp(6),dp(3),0);
                row.addView(card,lp);
            }
            profiles.addView(row);
        }
        mBody.addView(profiles,new LinearLayout.LayoutParams(-1,-2));
        refreshPreset();
        note(Strings.t("graphics_mixed_note"));
        section(pkgText("Performance and monitoring","Desempenho e monitoramento"));
        section("Vesper Audio Restoration");
        choice("vesper_audio_strength", pkgText("Restoration strength","Intensidade da restauração"),
                pkgText("Real-time enhancement of original game audio","Melhoria em tempo real do áudio original"),
                new String[]{"0","50","100","150"},
                new String[]{"Original","Soft","Enhanced","Restored"}, "100");
        toggle("low_latency", Strings.t("low_latency"), Strings.t("graphics_live_note"), "1", "0", "0");
        TextView bench = chip("Benchmark · 30 s", false);
        MenuIcons.apply(bench,"pulse");
        bench.setOnClickListener(view -> {
            nativeBenchmark(true);
            mDialog.dismiss();
        });
        mBody.addView(bench);
        int[] run = nativeBenchmark(false);
        if (run != null && run.length == 3) note(String.format(Locale.ROOT,
                "%s · %.1f FPS · 1%% low %.1f FPS · %.1f ms max", Strings.t("last_bench"),
                run[0] / 100.0, run[1] / 100.0, run[2] / 1000.0));
        toggle("adaptive_output", Strings.t("adaptive_output"), Strings.t("adaptive_note"), "1", "0", "0");
        choice("adaptive_output_scale", Strings.t("adaptive_min"), Strings.t("graphics_live_note"),
                new String[] {"0.70", "0.80", "0.85", "0.90", "1.0"},
                new String[] {"70%", "80%", "85%", "90%", "100%"}, "0.85");
        toggle("thermal_control", Strings.t("thermal_control"), Strings.t("thermal_note"), "1", "0", "0");
    }
    private void applyGraphicsProfile(int which){
        Map<String,String> updates=new java.util.LinkedHashMap<>();
        for(int k=0;k<PROFILE_KEYS.length;k++)updates.put(PROFILE_KEYS[k],PROFILE_VALUES[which][k]);
        if(!writeSettings(updates)){cantSave();return;}
        boolean allLive=true;
        for(Map.Entry<String,String> entry:updates.entrySet()){
            try{allLive &= nativeApply(entry.getKey(),entry.getValue());}
            catch(Throwable ignored){allLive=false;}
        }
        showTab(TAB_GRAPHICS);
        toast(Strings.t(allLive?"graphics_live_note":"graphics_mixed_note"));
    }
    private void buildGraphicsDisplay(){
        section(Strings.t("sec_display"));
        choice("fps", Strings.t("fps_t"), Strings.t("fps_auto_n") + " "
                        + Strings.t("fps_unl_n", Math.max(60, Math.min(144, GameActivity.displayMaxHz()))) + " "
                        + Strings.t("changes_now"),
                new String[] {"30", "45", "60", "auto", "unlocked"},
                new String[] {"30 fps", "45 fps", "60 fps", Strings.t("fps_auto"), Strings.t("fps_unl")}, "60");
        toggle("native_frame_repeat", Strings.t("native_frame_repeat_t"), Strings.t("native_frame_repeat_n") + " " + Strings.t("graphics_live_note"), "1", "0", "0");
        choice("efg_quality", Strings.t("efg_quality_t"), Strings.t("efg_quality_n") + " " + Strings.t("graphics_live_note"),
                new String[] {"0","1","2","3","4"},
                new String[] {Strings.t("efg_adaptive"),"Eco","Performance",Strings.t("efg_quality_t"),"Legacy"}, "0");
        choice("efg_multiplier", Strings.t("efg_multiplier_t"), Strings.t("efg_multiplier_n") + " " + Strings.t("graphics_live_note"),
                new String[] {"2","3","4"}, new String[] {"2x (60 FPS)","3x (90 FPS)","4x (120 FPS)"}, "2");
        choice("present_mode", Strings.t("present_t"), Strings.t("graphics_live_note"),
                new String[] {"fifo", "mailbox"},
                new String[] {Strings.t("present_vsync") + " " + Strings.t("default_mark"), Strings.t("present_mailbox")},
                "fifo");
        choice("aspect_ratio", Strings.t("aspect_t"), Strings.t("aspect_n"),
                new String[] {"16:9", "auto", "4:3", "21:9"},
                new String[] {"16:9 " + Strings.t("default_mark"), Strings.t("aspect_fill"), "4:3", "21:9"}, "16:9");
        choice("exposure", Strings.t("bright_t"), Strings.t("changes_now"), new String[] {"1.0", "1.37", "1.7"},
                new String[] {Strings.t("bright_orig"), Strings.t("bright_def"), Strings.t("bright_more")}, "1.37");
        choice("fps_counter", Strings.t("performance_overlay"), Strings.t("overlay_note"),
                new String[]{"0", "1", "2"}, new String[]{Strings.t("off"), Strings.t("compact"), Strings.t("detailed")}, "0");

        toggle("mobile_experience", Strings.t("mobile_experience_t"), Strings.t("mobile_experience_n"),
                "1", "0", "0");
    }
    private void buildGraphicsQuality(){
        section(Strings.t("sec_quality"));
        // Settings with several levels first, then the on / off ones together.
        renderScale();  // performance mode sets 75%; it can be moved freely afterwards
        choice("anisotropy", Strings.t("aniso_t"), Strings.t("aniso_n") + " " + Strings.t("graphics_live_note"),
                new String[] {"-1", "0", "2", "4", "8", "16"},
                new String[] {Strings.t("aniso_game"), Strings.t("off"), "2x", "4x", "8x", "16x"}, "-1");
        toggle("performance_mode", Strings.t("perf_t"), Strings.t("perf_n") + " " + Strings.t("changes_next"), "1", "0",
                "0");
        toggle("fsr", Strings.t("fsr_t"), Strings.t("fsr_n") + " " + Strings.t("graphics_live_note"), "1", "0", "0");
        toggle("rcas_only", Strings.t("rcas_only"), Strings.t("graphics_live_note"), "1", "0", "0");
        choice("fsr_sharpness", Strings.t("rcas_strength"), Strings.t("graphics_live_note"),
                new String[] {"0.0", "0.35", "0.70", "1.0"},
                new String[] {"0%", "35%", "70%", "100%"}, "0.70");
        choice("fsr_half", Strings.t("fsr_precision"), Strings.t("graphics_live_note"),
                new String[] {"1", "0"}, new String[] {"FP16", "FP32"}, "1");
        choice("color_grade", Strings.t("color_grade"), Strings.t("graphics_live_note"),
                new String[] {"0", "1", "2", "3"}, new String[] {Strings.t("grade_original"), Strings.t("grade_vivid"),
                        Strings.t("grade_muted"), Strings.t("grade_cinematic")}, "0");
        toggle("sharp_hud", Strings.t("sharp_t"), Strings.t("sharp_n") + " " + Strings.t("graphics_live_note"), "1", "0", "0");

    }
    private void buildGraphicsGpu(){
        section(Strings.t("sec_gpu"));
        choice("skip_hidden", Strings.t("hidden_t"), Strings.t("hidden_n") + " " + Strings.t("graphics_live_note"),
                new String[] {"0", "1", "2"},
                new String[] {Strings.t("off"), Strings.t("hidden_gentle"), Strings.t("hidden_aggr")}, "0");
        toggle("texture_mip_skip", Strings.t("mip_t"), Strings.t("mip_n") + " " + Strings.t("changes_next"), "1", "0",
                "0");
        choice("geo_cache_mb", Strings.t("geo_t"), Strings.t("geo_n") + " " + Strings.t("changes_next"),
                new String[] {"192", "128", "96", "64"}, new String[] {"192 MB", "128 MB", "96 MB", "64 MB"}, "192");
        // Used by every GPU without BC textures (not only Mali): with the general GPU options.
        choice("tex_cache_mb", Strings.t("texc_t"), Strings.t("texc_n") + " " + Strings.t("changes_next"),
                new String[] {"512", "1024", "256", "0"},
                new String[] {"512 MB", "1024 MB", "256 MB", Strings.t("off")}, "512");
        // Mali fixes: settings for GPUs such as Mali (no BC textures, tile-based), folded away by default.
        final int maliFirst = mBody.getChildCount() + 1;  // after the group's header row
        TextView maliHeader = subsection(Strings.t("sec_mali"));
        note(Strings.t("gpu_n"));
        choice("mali_bc", Strings.t("malibc_t"), Strings.t("malibc_n") + " " + Strings.t("changes_next"),
                new String[] {"0", "1", "2"},
                new String[] {Strings.t("malibc_0"), Strings.t("malibc_1"), Strings.t("malibc_2")}, "0");
        toggle("bc3_etc2", Strings.t("bc3_t"), Strings.t("bc3_n") + " " + Strings.t("changes_next"), "1", "0", "0");
        toggle("bc_astc", Strings.t("astc_t"), Strings.t("astc_n") + " " + Strings.t("changes_next"), "1", "0", "0");
        choice("astc_block", Strings.t("astcb_t"), Strings.t("astcb_n") + " " + Strings.t("changes_next"),
                new String[] {"4", "6", "8"}, new String[] {Strings.t("astcb_4"), Strings.t("astcb_6"), Strings.t("astcb_8")}, "4");
        toggle("mali_barriers", Strings.t("malib_t"), Strings.t("malib_n") + " " + Strings.t("graphics_live_note"), "1", "0",
                "0");
        choice("skip_prepass", Strings.t("prepass_t"), Strings.t("prepass_n") + " " + Strings.t("prepass_alpha_n") + " "
                + Strings.t("graphics_live_note"), new String[] {"0", "2", "1"},
                new String[] {Strings.t("off"), Strings.t("prepass_alpha"), Strings.t("prepass_all")}, "0");
        toggle("mali_tile_turbo", Strings.t("turbo_t"), Strings.t("turbo_n") + " " + Strings.t("graphics_live_note"), "1",
                "0", "0");
        toggle("late_depth", Strings.t("ldepth_t"), Strings.t("ldepth_n") + " " + Strings.t("graphics_live_note"), "1",
                "0", "0");
        foldable(maliHeader, Strings.t("sec_mali"), maliFirst, mBody.getChildCount());
    }

    private static String packageExportFormat = "json";
    private static boolean packageBusy;
    private boolean ptPackages() { return "pt".equals(mValues.get("language")); }
    private String pkgText(String en, String pt) { return ptPackages() ? pt : en; }
    private void packageButton(String label, String icon, Runnable action) {
        TextView b = chip(label, false);
        MenuIcons.apply(b, icon);
        b.setOnClickListener(v -> { if (!packageBusy) action.run(); });
        mBody.addView(b);
    }
    private void buildGraphicsPackages() {
        section(pkgText("Optimization packages", "Pacotes de otimização"));
        note(pkgText("Share graphics presets or ZIP packages with an optional external Vulkan driver.",
                "Compartilhe presets gráficos ou pacotes ZIP com driver Vulkan externo opcional."));
        packageButton(pkgText("Import preset / ZIP", "Importar preset / ZIP"), "download", () -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE); i.setType("*/*");
            try { mA.startActivityForResult(i, REQ_GRAPHICS_IMPORT); }
            catch (Exception e) { packageError(e); }
        });
        packageButton(pkgText("Export current graphics", "Exportar gráficos atuais"), "upload", () ->
            GameActivity.showImmersive(new EnhancedDialog.Builder(mA)
                .setTitle(pkgText("Export format", "Formato de exportação"))
                .setItems(new String[]{"JSON", "TXT", "ZIP (preset)", "ZIP (preset + external driver)"}, (d, which) -> {
                    packageExportFormat = new String[]{"json","txt","zip","zip-driver"}[which];
                    String ext = which >= 2 ? "zip" : packageExportFormat;
                    Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
                    i.addCategory(Intent.CATEGORY_OPENABLE);
                    i.setType(ext.equals("zip") ? "application/zip" : ext.equals("json") ? "application/json" : "text/plain");
                    i.putExtra(Intent.EXTRA_TITLE, "Reforged-Graphics." + ext);
                    try { mA.startActivityForResult(i, REQ_GRAPHICS_EXPORT); }
                    catch (Exception e) { packageError(e); }
                }).create()));
        if (GraphicsPackages.backupFile(mA).isFile())
            packageButton(pkgText("Restore previous preset", "Restaurar preset anterior"), "settings", () ->
                GameActivity.showImmersive(new EnhancedDialog.Builder(mA)
                    .setTitle(pkgText("Restore previous graphics?", "Restaurar gráficos anteriores?"))
                    .setMessage(pkgText("Only settings changed by the last import will be restored.",
                        "Somente as configurações alteradas pela última importação serão restauradas."))
                    .setNegativeButton(android.R.string.cancel, null)
                    .setPositiveButton(android.R.string.ok, (d,w) -> {
                        try {
                            Map<String,String> previous = GraphicsPackages.readBackup(mA);
                            if (!writeSettings(previous)) { cantSave(); return; }
                            GraphicsPackages.backupFile(mA).delete();
                            applyPackageValues(previous);
                        } catch (Exception e) { packageError(e); }
                    }).create()));
    }
    private void packageError(Exception e) {
        popup(pkgText("Graphics package", "Pacote gráfico"), e.getMessage() == null ? e.toString() : e.getMessage());
    }
    private void exportGraphicsPackage(Uri uri) {
        if (packageBusy) return;
        final String format = packageExportFormat;
        final Map<String,String> values = readSettings();
        packageBusy = true;
        new Thread(() -> {
            Exception error = null;
            try { GraphicsPackages.exportPreset(mA, uri, format, values, new File(sDriversDir), sRunningDriver); }
            catch (Exception e) { error = e; }
            final Exception failure = error;
            mA.runOnUiThread(() -> {
                packageBusy = false;
                if (sOpen != this) return;
                if (failure != null) packageError(failure);
                else toast(pkgText("Graphics exported", "Gráficos exportados"));
            });
        }, "graphics-export").start();
    }
    private void importGraphicsPackage(Uri uri) {
        if (packageBusy) return;
        packageBusy = true;
        new Thread(() -> {
            GraphicsPackages.Import p = null; Exception error = null;
            try { p = GraphicsPackages.readImport(mA, uri); }
            catch (Exception e) { error = e; }
            final GraphicsPackages.Import result = p; final Exception failure = error;
            mA.runOnUiThread(() -> {
                packageBusy = false;
                if (sOpen != this) { if (result != null) result.close(); return; }
                if (failure != null) { packageError(failure); return; }
                previewGraphicsPackage(result);
            });
        }, "graphics-import").start();
    }
    private boolean packageDriverAvailable(String driver) {
        if ("system".equals(driver)) return true;
        if ("RADV_Xclipse_cc87fdf".equals(driver) && android.os.Build.VERSION.SDK_INT < 34) return false;
        if ("PanVK-FristOneRR-V.3.7.0".equals(driver) && android.os.Build.VERSION.SDK_INT < 28) return false;
        return isBundledDriver(driver) ? hasBundledAsset(driver) : new File(sDriversDir, driver).isFile();
    }
    private void previewGraphicsPackage(GraphicsPackages.Import p) {
        String driver = p.values.get("gpu_driver");
        if (p.driver == null && driver != null && !packageDriverAvailable(driver)) {
            p.close(); popup(pkgText("Driver unavailable", "Driver indisponível"), driver); return;
        }
        Map<String,String> old = readSettings();
        StringBuilder msg = new StringBuilder();
        if (!p.device.isEmpty()) msg.append(pkgText("Reference device: ", "Dispositivo de referência: ")).append(p.device).append("\n\n");
        if (p.driver != null || (driver != null && !"system".equals(driver) && !isBundledDriver(driver))) {
            msg.append(pkgText("External drivers contain native code. Only proceed if you trust its source. Compatibility is not guaranteed.",
                "Drivers externos contêm código nativo. Prossiga somente se confiar na origem. A compatibilidade não é garantida.")).append("\n\n");
        }
        for (Map.Entry<String,String> e : p.values.entrySet()) {
            if (!e.getValue().equals(old.get(e.getKey())))
                msg.append(e.getKey()).append(": ").append(old.containsKey(e.getKey()) ? old.get(e.getKey()) : "(default)")
                    .append(" → ").append(e.getValue()).append('\n');
        }
        if (p.ignored > 0) msg.append("\n").append(p.ignored).append(pkgText(" unsupported keys ignored.", " chaves não suportadas ignoradas."));
        msg.append("\n").append(pkgText("Driver and startup-only changes require restarting the game.",
            "Driver e ajustes de inicialização exigem reiniciar o jogo."));
        Dialog dialog = new EnhancedDialog.Builder(mA)
            .setTitle(pkgText("Apply graphics package?", "Aplicar pacote gráfico?"))
            .setMessage(msg.toString())
            .setNegativeButton(android.R.string.cancel, null)
            .setPositiveButton(android.R.string.ok, (d,w) -> {
                try {
                    if (p.driver != null) p.values.put("gpu_driver", GraphicsPackages.installDriver(p, new File(sDriversDir)));
                    GraphicsPackages.saveBackup(mA, readSettings(), p.values);
                    if (!writeSettings(p.values)) { cantSave(); return; }
                    applyPackageValues(p.values);
                } catch (Exception e) { packageError(e); }
            }).create();
        dialog.setOnDismissListener(d -> p.close());
        GameActivity.showImmersive(dialog);
    }
    private void applyPackageValues(Map<String,String> values) {
        boolean restart = false;
        for (Map.Entry<String,String> e : values.entrySet()) {
            String key = e.getKey(), value = e.getValue();
            if (value == null || "gpu_driver".equals(key)) { restart = true; continue; }
            try {
                if ("fps_counter".equals(key)) FpsCounter.apply(mA, value);
                else if ("thermal_control".equals(key)) ((GameActivity)mA).setThermalControl("1".equals(value));
                else if (!nativeApply(key, value)) restart = true;
            } catch (Throwable t) { restart = true; }
        }
        showTab(TAB_GRAPHICS);
        popup(pkgText("Graphics package applied", "Pacote gráfico aplicado"),
                restart ? pkgText("Restart the game to apply remaining changes.", "Reinicie o jogo para aplicar as alterações restantes.")
                        : pkgText("Settings applied.", "Configurações aplicadas."));
    }

    // ---- Driver tab ---------------------------------------------------------------------------------------------

    // Drivers that come with the app (assets/drivers/<name>.zip; the native side copies them out of the APK).
    private static final String[] BUNDLED_DRIVERS = {"Turnip_Gen8_V39", "malisx2", "PanVK-FristOneRR-V.3.7.0", "RADV_Xclipse_cc87fdf"};

    // A bundled driver is offered only when its zip is really in the APK (malisx2.zip is added at build time).
    private boolean hasBundledAsset(String name) {
        try {
            String[] f = mA.getAssets().list("drivers");
            if (f != null) for (String x : f) if (x.equals(name + ".zip")) return true;
        } catch (Exception ignored) {
        }
        return false;
    }

    private static boolean isBundledDriver(String d) {
        for (String b : BUNDLED_DRIVERS) if (b.equals(d)) return true;
        return false;
    }

    private static String driverLabel(String d) {
        if ("PanVK-FristOneRR-V.3.7.0".equals(d)) return "Mesa PanVK 3.7.0 (Mali · Experimental)";
        if ("RADV_Xclipse_cc87fdf".equals(d)) return "Mesa RADV Xclipse (Experimental)";
        return d == null || d.isEmpty() || d.equals("system") ? Strings.t("system_driver") : d;
    }

    private void buildDriverTab() {
        section(Strings.t("gpu_driver"));
        note(Strings.t("driver_note", sDriversDir));
        note(Strings.t("in_use_now", driverLabel(sRunningDriver)));

        String chosen = mValues.containsKey("gpu_driver") ? mValues.get("gpu_driver") : "system";
        if (chosen == null || chosen.isEmpty()) chosen = "system";
        List<String> drivers = new ArrayList<>();
        drivers.add("system");
        for (String b : BUNDLED_DRIVERS) {
            if (b.equals("PanVK-FristOneRR-V.3.7.0") && android.os.Build.VERSION.SDK_INT < 28) continue;
            if (b.equals("RADV_Xclipse_cc87fdf") && android.os.Build.VERSION.SDK_INT < 34) continue;
            if (hasBundledAsset(b) || b.equals(chosen)) drivers.add(b);
        }
        File dir = new File(sDriversDir);
        File[] files = dir.listFiles();
        if (files != null) {
            Arrays.sort(files, (a, b) -> a.getName().compareToIgnoreCase(b.getName()));
            for (File f : files) {
                String n = f.getName().toLowerCase(Locale.ROOT);
                if (f.isFile() && (n.endsWith(".zip") || n.endsWith(".so"))) drivers.add(f.getName());
            }
        }
        if (!drivers.contains(chosen)) drivers.add(chosen);  // chosen, but the file is gone: still shown

        LinearLayout driverWorkspace=new LinearLayout(mA);
        boolean wide=mA.getResources().getDisplayMetrics().widthPixels/mDp>=680;
        driverWorkspace.setOrientation(wide?LinearLayout.HORIZONTAL:LinearLayout.VERTICAL);
        LinearLayout inventory=panel(), details=panel();
        if(wide){
            driverWorkspace.addView(inventory,new LinearLayout.LayoutParams(0,-2,1.35f));
            LinearLayout.LayoutParams dl=new LinearLayout.LayoutParams(0,-2,1f);
            dl.leftMargin=dp(8);driverWorkspace.addView(details,dl);
        }else{
            driverWorkspace.addView(details,new LinearLayout.LayoutParams(-1,-2));
            LinearLayout.LayoutParams il=new LinearLayout.LayoutParams(-1,-2);
            il.topMargin=dp(8);driverWorkspace.addView(inventory,il);
        }
        inventory.addView(text(pkgText("Available drivers","Drivers disponíveis"),15,GOLD,true));
        details.addView(text(pkgText("Driver details","Detalhes do driver"),15,GOLD,true));
        TextView active=text(Strings.t("in_use_now",driverLabel(sRunningDriver)),14,TEXT,true);
        details.addView(active);
        TextView selectedInfo=text("",14,TEXT,false);
        selectedInfo.setPadding(0,dp(8),0,dp(5));details.addView(selectedInfo);
        TextView sourceInfo=text("",12,DIM,false);
        details.addView(sourceInfo);
        TextView apply=chip("",false);
        MenuIcons.apply(apply,"check");
        LinearLayout.LayoutParams al=new LinearLayout.LayoutParams(-1,-2);
        al.topMargin=dp(9);details.addView(apply,al);
        final String[] pending={chosen};
        final List<TextView> rows = new ArrayList<>();
        Runnable renderDetails=()->{
            String d=pending[0];
            selectedInfo.setText(driverLabel(d));
            boolean missing=!d.equals("system")&&!isBundledDriver(d)&&!new File(dir,d).isFile();
            sourceInfo.setText((d.equals("system")?pkgText("Android system driver","Driver do sistema Android"):
                    isBundledDriver(d)?pkgText("Bundled Vulkan driver","Driver Vulkan integrado"):
                    pkgText("External driver","Driver externo"))+"\n"+
                    (missing?Strings.t("mark_missing"):d.equals(sRunningDriver)?Strings.t("mark_in_use"):Strings.t("changes_next")));
            apply.setText(pkgText("Apply driver","Aplicar driver"));
            apply.setEnabled(!missing);
            apply.setAlpha(missing?.5f:1f);
            apply.setSelected(!missing);
        };
        apply.setOnClickListener(v->{
            String d=pending[0];
            if(d.equals("RADV_Xclipse_cc87fdf")&&android.os.Build.VERSION.SDK_INT<34){
                popup("Mesa RADV Xclipse","Android 14+ required.");return;
            }
            if(!writeSetting("gpu_driver",d)){cantSave();return;}
            mValues.put("gpu_driver",d);
            if(d.equals(sRunningDriver))popup(Strings.t("tab_driver"),Strings.t("driver_same",driverLabel(d)));
            else popup(Strings.t("driver_changed_t"),Strings.t("driver_changed",driverLabel(d)));
        });
        for (final String d : drivers) {
            String label = d.equals("system") ? Strings.t("system_driver") + " " + Strings.t("default_mark") : driverLabel(d);
            if (d.equals(sRunningDriver)) label += "   • " + Strings.t("mark_in_use");
            if (!d.equals("system") && !isBundledDriver(d) && !new File(dir, d).isFile())
                label += "   • " + Strings.t("mark_missing");
            final TextView row = chip(label, false);
            MenuIcons.apply(row,d.equals(sRunningDriver)?"check":"driver");
            row.setMinHeight(dp(54));
            row.setSelected(d.equals(chosen));
            row.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
            row.setOnClickListener(v -> {
                pending[0]=d;
                for(TextView r:rows)r.setSelected(r==row);
                renderDetails.run();
            });
            rows.add(row);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.topMargin = dp(6);
            inventory.addView(row, lp);
        }

        TextView add = chip(Strings.t("add_driver"), false);
        MenuIcons.apply(add,"plus");
        add.setGravity(Gravity.CENTER);
        add.setOnClickListener(v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            try {
                mA.startActivityForResult(i, REQ_DRIVER);
            } catch (Exception e) {
                popup(Strings.t("no_picker_t"), Strings.t("no_picker", sDriversDir));
            }
        });
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(14);
        inventory.addView(add, lp);
        renderDetails.run();
        mBody.addView(driverWorkspace,new LinearLayout.LayoutParams(-1,-2));
    }

    private void importDriver(Uri uri) {
        String name = null;
        try (Cursor c = mA.getContentResolver().query(uri, new String[] {OpenableColumns.DISPLAY_NAME}, null, null,
                null)) {
            if (c != null && c.moveToFirst()) name = c.getString(0);
        } catch (Exception ignored) {
        }
        if (name == null) name = uri.getLastPathSegment();
        if (name != null) name = name.substring(name.lastIndexOf('/') + 1);
        String lower = name == null ? "" : name.toLowerCase(Locale.ROOT);
        if (!lower.endsWith(".zip") && !lower.endsWith(".so")) {
            popup(Strings.t("not_driver_t"), Strings.t("not_driver"));
            return;
        }
        File dir = new File(sDriversDir);
        dir.mkdirs();
        File out = new File(dir, name);
        try (InputStream in = mA.getContentResolver().openInputStream(uri);
                OutputStream o = new FileOutputStream(out)) {
            if (in == null) throw new IOException("cannot open the file");
            byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) o.write(buf, 0, n);
        } catch (IOException e) {
            out.delete();
            popup(Strings.t("driver_failed_t"), Strings.t("driver_failed", name, e.getMessage()));
            return;
        }
        if (mTab == 0) showTab(0);
        popup(Strings.t("driver_added_t"), Strings.t("driver_added", name));
    }

    // ---- Settings tab -------------------------------------------------------------------------------------------

    private void buildUpdatesTab() {
        section(Strings.t("tab_updates"));
        note(Strings.t("up_installed",BuildConfig.VERSION_NAME));
        note(Strings.t("up_mp_warning"));
        note(Strings.t("up_install_note"));
        section(Strings.t("notice_latest"));
        if(mA instanceof GameActivity){
            GlobalAnnouncements announcements=((GameActivity)mA).announcements();
            LinearLayout notice=panel();
            mBody.addView(notice);
            announcements.bindLatest(notice);
            TextView refresh=chip(Strings.t("notice_refresh"),false);
            refresh.setOnClickListener(v->announcements.refreshLatest());
            mBody.addView(refresh);
        }
    }

    private void buildSettingsTab() {
        LinearLayout overview = new LinearLayout(mA);
        overview.setOrientation(LinearLayout.VERTICAL);
        overview.setPadding(dp(14),dp(12),dp(14),dp(12));
        overview.setBackground(AmethystUi.surface(mA,CARD,8,AmethystUi.BORDER));
        overview.addView(text("REFORGED  /  AMETHYST",12,GOLD,true));
        overview.addView(text(android.os.Build.MANUFACTURER+" "+android.os.Build.MODEL,18,TEXT,true));
        overview.addView(text("Android "+android.os.Build.VERSION.RELEASE+"  ·  "+BuildConfig.VERSION_NAME,12,DIM,false));
        overview.addView(text(Strings.t("in_use_now",driverLabel(sRunningDriver)),13,TEXT,false));
        LinearLayout dashboard=new LinearLayout(mA);
        dashboard.setOrientation(LinearLayout.HORIZONTAL);
        dashboard.addView(overview,new LinearLayout.LayoutParams(0,-2,1));
        LinearLayout quick=panel();
        quick.addView(text(pkgText("Quick access","Acesso rápido"),14,GOLD,true));
        int[] destinations={TAB_GRAPHICS,0,TAB_MULTIPLAYER,TAB_UPDATES};
        for(int dest:destinations){
            TextView link=chip(Strings.t(TAB_KEYS[dest]),true);
            MenuIcons.apply(link,TAB_ICONS[dest]);
            link.setGravity(Gravity.START|Gravity.CENTER_VERTICAL);
            link.setOnClickListener(v->showTab(dest));
            LinearLayout.LayoutParams qp=new LinearLayout.LayoutParams(-1,-2);
            qp.topMargin=dp(4);quick.addView(link,qp);
        }
        LinearLayout.LayoutParams quickParams=new LinearLayout.LayoutParams(0,-2,1);
        quickParams.leftMargin=dp(8);
        dashboard.addView(quick,quickParams);
        mBody.addView(dashboard,new LinearLayout.LayoutParams(-1,-2));
        TextView blur = chip("",false);
        Runnable paintBlur = () -> {
            boolean enabled = AmethystUi.blurEnabled(mA);
            blur.setText(pkgText("Menu background blur","Desfoque do menu")+"  ·  "+Strings.t(enabled?"on":"off"));
            blur.setSelected(enabled);
        };
        blur.setOnClickListener(v -> {
            AmethystUi.setBlurEnabled(mA,!AmethystUi.blurEnabled(mA));
            paintBlur.run();
            applyMenuState();
        });
        paintBlur.run();
        MenuIcons.apply(blur,"graphics");
        LinearLayout.LayoutParams blurParams = new LinearLayout.LayoutParams(-1,-2);
        blurParams.topMargin=dp(8);
        mBody.addView(blur,blurParams);
        section(Strings.t("up_compat_title"));
        note(Strings.t("up_game_compat"));
        if (mA instanceof GameActivity && ((GameActivity)mA).developerActive()) {
            TextView reader = chip("Runtime · Diagnóstico", false);
        MenuIcons.apply(reader,"pulse");
            reader.setOnClickListener(v -> {
                mDialog.dismiss();
                ((GameActivity) mA).runtimePanel().open();
            });
            mBody.addView(reader);
            addEnhancedRenderingShortcut();
        }
        section(Strings.t("sec_game"));
        toggle("skip_intro", Strings.t("skip_t"), Strings.t("skip_n"), "1", "0", "0");
        toggle("keep_alive", Strings.t("keep_t"), Strings.t("keep_n") + " " + Strings.t("changes_now"), "1", "0", "1");
        if(mA instanceof GameActivity && ((GameActivity)mA).developerActive()) toggle("detailed_logs", Strings.t("logs_t"), Strings.t("logs_n") + " " + Strings.t("changes_next"), "1", "0",
                "0");

        section(Strings.t("sec_controls"));
        toggle("face_buttons", Strings.t("swap_t"), Strings.t("swap_n") + " " + Strings.t("changes_now"),
                "position", "label", "label");

        section(Strings.t("sec_folder"));
        String custom = mValues.containsKey("game_dir") ? mValues.get("game_dir") : "";
        note(Strings.t("folder_inuse", sGameDir));
        note(Strings.t("folder_note", sDefaultGameDir)
                + (custom == null || custom.isEmpty() ? "" : "\n" + Strings.t("folder_chosen", custom)));
        TextView pick = chip(Strings.t("folder_pick"), false);
        MenuIcons.apply(pick,"folder");
        pick.setGravity(Gravity.CENTER);
        pick.setOnClickListener(v -> {
            try {
                mA.startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), REQ_FOLDER);
            } catch (Exception e) {
                popup(Strings.t("no_fm_t"), Strings.t("no_fm"));
            }
        });
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(8);
        mBody.addView(pick, lp);
        if (mA instanceof GameActivity) {
            note(Strings.t("install_n"));
            TextView inst = chip(Strings.t("install_pkg"), false);
        MenuIcons.apply(inst,"download");
            inst.setGravity(Gravity.CENTER);
            inst.setOnClickListener(v -> ((GameActivity) mA).installFromMenu(sGameDir));
            LinearLayout.LayoutParams ilp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT);
            ilp.topMargin = dp(8);
            mBody.addView(inst, ilp);
        }
        note(Strings.t("saved_in", sSettingsPath));
        if(mA instanceof GameActivity){
            section(Strings.t("dev_title"));
            buildDeveloperAccess();
        }
    }

    private void confirmExit() {
        try {
            EnhancedDialog d = new EnhancedDialog.Builder(mA)
                    .setTitle(Strings.t("exit_t"))
                    .setMessage(Strings.t("exit_q"))
                    .setPositiveButton(Strings.t("exit_yes"), (dlg, w) -> exitApp(mA))
                    .setNegativeButton(Strings.t("cancel"), null)
                    .create();
            GameActivity.showImmersive(d);
        } catch (Exception e) {
            exitApp(mA);
        }
    }

    /** Ends the game: the keep-alive notification, the task and the process (the game's threads do not stop). */
    static void exitApp(Activity a) {
        try {
            KeepAliveService.apply(a, false);
        } catch (Exception ignored) {
        }
        try {
            a.finishAndRemoveTask();
        } catch (Exception ignored) {
        }
        new android.os.Handler(android.os.Looper.getMainLooper())
                .postDelayed(() -> android.os.Process.killProcess(android.os.Process.myPid()), 300);
    }

    // ---- render scale -------------------------------------------------------------------------------------------

    private static final float SCALE_MIN = 0.25f, SCALE_STEP = 0.05f;
    private static final int SCALE_STEPS = 15;  // 0.25 .. 1.0

    /** The screen's long side / short side (what "Fill screen" uses). */
    private float screenAspect() {
        DisplayMetrics m = new DisplayMetrics();
        mA.getWindowManager().getDefaultDisplay().getRealMetrics(m);
        float a = Math.max(m.widthPixels, m.heightPixels), b = Math.min(m.widthPixels, m.heightPixels);
        return b > 0 ? a / b : 16f / 9f;
    }

    /** The game's render size for a scale, worked out as native code does (hooks.cpp). */
    private int[] renderSize(float scale) {
        String ar = mValues.containsKey("aspect_ratio") ? mValues.get("aspect_ratio") : "16:9";
        float aspect = 16f / 9f;
        if ("auto".equalsIgnoreCase(ar)) {
            aspect = screenAspect();
        } else if (ar != null) {
            int c = ar.indexOf(':');
            try {
                float w = Float.parseFloat(c > 0 ? ar.substring(0, c) : ar);
                float h = c > 0 ? Float.parseFloat(ar.substring(c + 1)) : 1f;
                if (w > 0 && h > 0 && w / h >= 1.0f && w / h <= 4.0f) aspect = w / h;
            } catch (NumberFormatException ignored) {
            }
        }
        float s = Math.max(0.25f, Math.min(1.0f, scale));
        int h = Math.max(184, Math.min(720, Math.round(720f * s / 8f) * 8));
        int w = Math.max(320, Math.min(1920, Math.round(h * aspect / 8f) * 8));
        if (Math.abs(aspect - 16f / 9f) < 0.01f && h == 720) w = 1280;
        return new int[] {w, h};
    }

    private void updateScaleLabel(float scale) {
        if (mScaleLabel == null) return;
        int[] r = renderSize(scale);
        mScaleLabel.setText(String.format(Locale.ROOT, "%d%%   ·   ", Math.round(scale * 100))
                + Strings.t("scale_res", r[0], r[1]));
    }

    private void renderScale() {
        final String title = Strings.t("scale_t");
        LinearLayout group = new LinearLayout(mA);
        group.setOrientation(LinearLayout.VERTICAL);
        group.setPadding(dp(12),dp(9),dp(12),dp(10));
        group.setBackground(AmethystUi.surface(mA,CARD,7,AmethystUi.BORDER));
        TextView t = text(title, 15, TEXT, true);
        group.addView(t);
        group.addView(text(Strings.t("scale_n"), 12, DIM, false));
        float cur = parse(mValues.get("render_scale"), 1.0f);
        cur = Math.max(SCALE_MIN, Math.min(1.0f, cur));
        mScaleLabel = text("", 14, GOLD, true);
        mScaleLabel.setPadding(0, dp(6), 0, 0);
        group.addView(mScaleLabel);
        updateScaleLabel(cur);

        final SeekBar bar = new SeekBar(mA);
        bar.setMax(SCALE_STEPS);
        bar.setProgress(Math.round((cur - SCALE_MIN) / SCALE_STEP));
        bar.setFocusable(true);
        bar.setPadding(dp(18), dp(12), dp(18), dp(12));
        bar.setProgressTintList(ColorStateList.valueOf(GOLD));
        bar.setThumbTintList(ColorStateList.valueOf(GOLD));
        bar.setProgressBackgroundTintList(ColorStateList.valueOf(0xFF555555));
        StateListDrawable bg = new StateListDrawable();
        bg.addState(new int[] {android.R.attr.state_focused}, AmethystUi.surface(mA,0xFF39294F,7,GOLD));
        bg.addState(new int[] {}, AmethystUi.surface(mA,CARD,7,AmethystUi.BORDER));
        bar.setBackground(bg);
        final boolean[] touching = {false};
        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar b, int progress, boolean fromUser) {
                float s = SCALE_MIN + progress * SCALE_STEP;
                updateScaleLabel(s);
                if (fromUser && !touching[0]) save(s, false);  // D-pad: saved at each step
            }

            @Override
            public void onStartTrackingTouch(SeekBar b) {
                touching[0] = true;
            }

            @Override
            public void onStopTrackingTouch(SeekBar b) {
                touching[0] = false;
                save(SCALE_MIN + b.getProgress() * SCALE_STEP, true);
            }

            private void save(float s, boolean tell) {
                String v = String.format(Locale.ROOT, "%.2f", s);
                if (same(v, mValues.get("render_scale")) || (!mValues.containsKey("render_scale") && same(v, "1.0")))
                    return;
                if (!writeSetting("render_scale", v)) {
                    cantSave();
                    return;
                }
                mValues.put("render_scale", v);
                refreshPreset();
                toast(Strings.t("changes_next"));
            }
        });
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(6);
        group.addView(bar, lp);
        LinearLayout.LayoutParams cardParams=new LinearLayout.LayoutParams(-1,-2);
        cardParams.topMargin=dp(7);
        mBody.addView(group,cardParams);
    }

    // ---- Touch tab ----------------------------------------------------------------------------------------------

    private void buildTouchTab() {
        section(Strings.t("sec_touch"));
        toggle("touch_controls", Strings.t("touch_t"), Strings.t("changes_now") + " " + Strings.t("tip_swipe"), "1",
                "0", "1");
        List<String> folders = TouchControls.folderSkins(sSettingsPath);
        String[] skinValues = new String[2 + folders.size()], skinLabels = new String[2 + folders.size()];
        skinValues[0] = TouchControls.SKIN_DEFAULT;
        skinLabels[0] = Strings.t("skin_ds");
        skinValues[1] = TouchControls.SKIN_CLASSIC;
        skinLabels[1] = Strings.t("skin_classic");
        for (int i = 0; i < folders.size(); i++) skinValues[2 + i] = skinLabels[2 + i] = folders.get(i);
        choice("touch_skin", Strings.t("skin_t"), Strings.t("skin_n"), skinValues, skinLabels,
                TouchControls.SKIN_DEFAULT);
        choice("touch_opacity", Strings.t("opacity_t"), null, new String[] {"0.3", "0.5", "0.7", "1.0"},
                new String[] {"30%", "50%", "70%", "100%"}, "0.7");
        choice("touch_camera_mode", Strings.t("cammode_t"), Strings.t("cammode_n"), new String[] {"stick", "swipe"},
                new String[] {Strings.t("cammode_stick"), Strings.t("cammode_swipe")}, "swipe");
        choice("touch_camera_speed", Strings.t("camspeed_t"), null, new String[] {"0.5", "0.75", "1.0", "1.5", "2.0"},
                new String[] {Strings.t("speed_vslow"), Strings.t("speed_slow"), Strings.t("speed_normal"), Strings.t("speed_fast"),
                        Strings.t("speed_faster")}, "1.0");
        toggle("touch_camera_invert", Strings.t("invert_t"), null, "1", "0", "0");
        toggle("touch_camera_recenter", Strings.t("drift_t"), Strings.t("drift_n"), "0", "1", "1");

        section(Strings.t("sec_layout"));
        note(Strings.t("layout_n"));
        TextView edit = chip(Strings.t("edit_layout"), false);
        MenuIcons.apply(edit,"edit");
        edit.setGravity(Gravity.CENTER);
        edit.setOnClickListener(v -> editLayout());
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(8);
        mBody.addView(edit, lp);
        TextView reset = chip(Strings.t("reset_layout"), false);
        MenuIcons.apply(reset,"refresh");
        reset.setGravity(Gravity.CENTER);
        reset.setOnClickListener(v -> {
            if (!writeSetting("touch_layout", "")) {
                cantSave();
                return;
            }
            mValues.put("touch_layout", "");
            TouchControls.setLayout("");
            toast(Strings.t("layout_reset_done"));
        });
        LinearLayout.LayoutParams lp2 = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        lp2.topMargin = dp(8);
        mBody.addView(reset, lp2);

        section(Strings.t("sec_presets"));
        note(Strings.t("presets_n"));
        TextView savePreset = chip(Strings.t("preset_save"), false);
        MenuIcons.apply(savePreset,"check");
        savePreset.setGravity(Gravity.CENTER);
        savePreset.setOnClickListener(v -> savePresetDialog());
        LinearLayout.LayoutParams lp3 = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        lp3.topMargin = dp(8);
        mBody.addView(savePreset, lp3);
        JSONObject presets = loadPresets(mA);
        List<String> names = new ArrayList<>();
        for (Iterator<String> it = presets.keys(); it.hasNext();) names.add(it.next());
        java.util.Collections.sort(names, String.CASE_INSENSITIVE_ORDER);
        String current = mValues.containsKey("touch_layout") ? mValues.get("touch_layout") : "";
        for (final String name : names) {
            final String layout = presets.optString(name, "");
            TextView row = chip(name, false);
            row.setGravity(Gravity.CENTER);
            row.setSelected(same(layout, current) || (layout.isEmpty() && (current == null || current.isEmpty())));
            row.setOnClickListener(v -> presetDialog(name, layout));
            LinearLayout.LayoutParams rl = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT);
            rl.topMargin = dp(6);
            mBody.addView(row, rl);
        }
    }

    // ---- touch layout presets (app preferences, "touch_presets": a JSON object of name -> touch_layout) -------------

    static JSONObject loadPresets(Context c) {
        try {
            return new JSONObject(c.getSharedPreferences("dsrnative", Context.MODE_PRIVATE).getString("touch_presets", "{}"));
        } catch (Exception e) {
            return new JSONObject();
        }
    }

    static void storePresets(Context c, JSONObject presets) {
        c.getSharedPreferences("dsrnative", Context.MODE_PRIVATE).edit().putString("touch_presets", presets.toString())
                .apply();
    }

    private void savePresetDialog() {
        final EditText name = new EditText(mA);
        name.setSingleLine(true);
        name.setHint(Strings.t("preset_name"));
        name.setTextColor(TEXT);
        name.setHintTextColor(DIM);
        LinearLayout box = new LinearLayout(mA);
        box.setPadding(dp(20), dp(8), dp(20), 0);
        box.addView(name, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        EnhancedDialog d = new EnhancedDialog.Builder(mA)
                .setTitle(Strings.t("preset_save"))
                .setView(box)
                .setPositiveButton(Strings.t("save"), (dlg, w) -> {
                    String n = name.getText().toString().trim();
                    if (n.isEmpty()) n = Strings.t("sec_presets") + " " + (loadPresets(mA).length() + 1);
                    if (n.length() > 40) n = n.substring(0, 40);
                    String layout = mValues.containsKey("touch_layout") ? mValues.get("touch_layout") : "";
                    JSONObject presets = loadPresets(mA);
                    try {
                        presets.put(n, layout == null ? "" : layout);
                    } catch (Exception e) {
                        return;
                    }
                    storePresets(mA, presets);
                    toast(Strings.t("preset_saved", n));
                    if (mTab == TAB_TOUCH) showTab(TAB_TOUCH);
                })
                .setNegativeButton(Strings.t("cancel"), null)
                .create();
        GameActivity.showImmersive(d);
    }

    private void presetDialog(final String name, final String layout) {
        EnhancedDialog d = new EnhancedDialog.Builder(mA)
                .setTitle(name)
                .setPositiveButton(Strings.t("preset_use"), (dlg, w) -> {
                    if (!writeSetting("touch_layout", layout)) {
                        cantSave();
                        return;
                    }
                    mValues.put("touch_layout", layout);
                    TouchControls.setLayout(layout);
                    toast(Strings.t("preset_loaded", name));
                    if (mTab == TAB_TOUCH) showTab(TAB_TOUCH);
                })
                .setNeutralButton(Strings.t("preset_delete"), (dlg, w) -> {
                    JSONObject presets = loadPresets(mA);
                    presets.remove(name);
                    storePresets(mA, presets);
                    toast(Strings.t("preset_deleted", name));
                    if (mTab == TAB_TOUCH) showTab(TAB_TOUCH);
                })
                .setNegativeButton(Strings.t("cancel"), null)
                .create();
        GameActivity.showImmersive(d);
    }

    /** Closes the menu (the game stays held), lets the player move the controls, then opens the menu again. */
    private void editLayout() {
        mEditingLayout = true;
        TouchControls.sEditing = true;  // no menu from - and + meanwhile
        final Activity a = mA;
        mDialog.dismiss();
        TouchControls.editLayout(a, () -> {
            try {
                new SettingsMenu(a).open(TAB_TOUCH);
            } catch (Exception e) {
                android.util.Log.w("DSRNative", "settings menu: could not open again", e);
                sOpen = null;
                menuHeld(false);
            }
        });
    }


    // ---- Developer access and shared text helpers ---------------------------------------------------------------------------------------------

    private static final java.nio.charset.Charset UTF8 = java.nio.charset.StandardCharsets.UTF_8;

    private static String str(byte[] b) {
        return b == null ? "" : new String(b, UTF8);
    }

    private static boolean syncEnhancedDeveloperAccess(GameActivity game) {
        boolean allowed = game.developerActive();
        if (!allowed) {
            sEnhancedVisualTest = sEnhancedUnlitTest = false;
            if(livePauseExperiment){livePauseExperiment=false;applyMenuState();}
        }
        try { nativeDeveloperAccess(allowed); }
        catch (Throwable e) {
            sEnhancedVisualTest = sEnhancedUnlitTest = false;
            livePauseExperiment=false;
            try { applyMenuState(); } catch (Throwable ignored) {}
            android.util.Log.w("DSRNative", "Enhanced developer gate unavailable", e);
            return false;
        }
        return allowed;
    }
    static void refreshDeveloperAccess(GameActivity game){
        syncEnhancedDeveloperAccess(game);
        if(sOpen!=null && sOpen.mA==game && (sOpen.mTab==1 || sOpen.mTab==TAB_GRAPHICS))sOpen.showTab(sOpen.mTab);
    }
    private void buildDeveloperAccess(){
        if(!(mA instanceof GameActivity))return;
        GameActivity game=(GameActivity)mA;
        MultiplayerClient client=game.multiplayer();
        TextView access=chip(client.developer.active()?Strings.t("dev_on"):Strings.t("dev_title"),false);
        MenuIcons.apply(access,"lock");
        mBody.addView(access);
        if(game.developerActive()){
            TextView livePause=chip("Live Pause · Experimental: "+Strings.t(livePauseExperiment?"on":"off"),false);
            livePause.setOnClickListener(v->{
                if(!syncEnhancedDeveloperAccess(game))return;
                livePauseExperiment=!livePauseExperiment;
                livePause.setText("Live Pause · Experimental: "+Strings.t(livePauseExperiment?"on":"off"));
                applyMenuState();
                if(livePauseExperiment)toast("Live Pause: test in offline gameplay. Unsupported states use the original pause.");
            });
            mBody.addView(livePause);
            TextView world=chip("World Research · Eventos do mundo",false);
            world.setOnClickListener(v->{if(!game.developerActive())return;mDialog.dismiss();game.runtimePanel().openWorld();});
            mBody.addView(world);
            TextView entityLab=chip("Entity Lab · Spawn de inimigos",false);
            entityLab.setOnClickListener(v->{if(!game.developerActive())return;mDialog.dismiss();game.runtimePanel().openEntityLab();});
            mBody.addView(entityLab);

            TextView hac=chip("HAC Research · Animações nativas",false);
            hac.setOnClickListener(v->{if(!game.developerActive())return;mDialog.dismiss();game.runtimePanel().openWorld();});
            mBody.addView(hac);
            TextView estus=chip("Enhanced Estus · Experimental",false);
            estus.setOnClickListener(v->{if(!game.developerActive())return;mDialog.dismiss();game.runtimePanel().openEstus();});
            mBody.addView(estus);
            TextView uiLab=chip("UI Research · Laboratório de avisos",false);
            uiLab.setOnClickListener(v->{if(!game.developerActive())return;mDialog.dismiss();game.runtimePanel().openUiLab();});
            mBody.addView(uiLab);
        }
        access.setOnClickListener(v->{
            if(client.developer.active()){
                new EnhancedDialog.Builder(mA).setTitle("Developer mode").setMessage("Desativar e esquecer a autorização salva neste dispositivo? A senha será necessária para ativar novamente.").setPositiveButton(Strings.t("ok"),(dlg,w)->{client.lockDeveloper();refreshDeveloperAccess(game);}).setNegativeButton(Strings.t("cancel"),null).create().show();return;
            }
            EditText code=new EditText(mA);
            code.setSingleLine(true);
            code.setHint(Strings.t("dev_code"));
            code.setInputType(android.text.InputType.TYPE_CLASS_TEXT|android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD);
            code.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
            code.setImeOptions(android.view.inputmethod.EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING);
            code.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(256)});
            EnhancedDialog.styleField(code);
            EnhancedDialog dialog=new EnhancedDialog.Builder(mA).setTitle(Strings.t("dev_title")).setView(code)
                .setPositiveButton(Strings.t("ok"),(dlg,w)->{
                    String secret=code.getText().toString();code.setText("");
                    if(!client.unlockDeveloper(secret,allowed->{
                        access.setText(Strings.t(allowed?"dev_on":"dev_title"));
                        toast(Strings.t(allowed?"dev_unlocked":"dev_denied"));
                        if(allowed)refreshDeveloperAccess(game);
                    }))toast(Strings.t("dev_unavailable"));
                }).setNegativeButton(Strings.t("cancel"),null).create();
            GameActivity.showImmersive(dialog);
        });
    }

    // ---- Language tab -------------------------------------------------------------------------------------------

    private void buildLanguageTab() {
        section(Strings.t("tab_language"));
        note(Strings.t("lang_n"));
        String cur = mValues.containsKey("language") ? mValues.get("language") : "en-US";
        int curIndex = Strings.indexOf(cur);
        for (int i = 0; i < Strings.CODES.length; i++) {
            final String code = Strings.CODES[i];
            final TextView row = chip(Strings.NAMES[i], false);
            row.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
            row.setSelected(i == curIndex);
            row.setOnClickListener(v -> {
                if (row.isSelected()) return;
                if (!writeSetting("language", code)) {
                    cantSave();
                    return;
                }
                mValues.put("language", code);
                Strings.setLanguage(code);
                relabel();
                showTab(TAB_LANGUAGE);
                mBody.post(() -> {  // keep the controller's focus on the chosen language
                    for (int k = 0; k < mBody.getChildCount(); k++) {
                        View c = mBody.getChildAt(k);
                        if (c.isSelected()) {
                            c.requestFocus();
                            break;
                        }
                    }
                });
                toast(Strings.t("lang_changed"));
            });
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.topMargin = dp(6);
            mBody.addView(row, lp);
        }
    }

    private void chooseGameFolder(Uri uri) {
        String path = treeToPath(uri);
        String root = findGameRoot(path);
        if (root == null) {
            String partial = findPartialGameRoot(path);
            if (partial != null)
                popup(Strings.t("incomplete_t"), Strings.t("incomplete", partial, missingGameFiles(partial)));
            else
                popup(Strings.t("nofiles_t"), Strings.t("nofiles", path == null ? Strings.t("that_folder") : path));
            return;
        }
        if (!writeSetting("game_dir", root)) {
            cantSave();
            return;
        }
        if (mTab == 1) showTab(1);
        popup(Strings.t("sec_folder"), Strings.t("folder_set", root, sDefaultGameDir));
    }

    // ---- building blocks ----------------------------------------------------------------------------------------

    private static boolean same(String a, String b) {
        if (a == null || b == null) return false;
        if (a.equalsIgnoreCase(b)) return true;
        try {
            return Math.abs(Float.parseFloat(a) - Float.parseFloat(b)) < 1e-3f;
        } catch (NumberFormatException e) {
            return false;
        }
    }

    /** A row of choices for one settings.txt key. */
    private void choice(final String key, final String title, String noteText, final String[] values,
            String[] labels, String def) {
        String cur = mValues.containsKey(key) ? mValues.get(key) : def;
        LinearLayout group = new LinearLayout(mA);
        group.setOrientation(LinearLayout.VERTICAL);
        group.setPadding(dp(12),dp(9),dp(12),dp(10));
        group.setBackground(AmethystUi.surface(mA,CARD,7,AmethystUi.BORDER));
        TextView t = text(title, 15, TEXT, true);
        group.addView(t);
        if (noteText != null) {
            TextView n = text(noteText, 12, DIM, false);
            group.addView(n);
        }
        HorizontalScrollView hs = new HorizontalScrollView(mA);
        hs.setHorizontalScrollBarEnabled(false);
        LinearLayout row = new LinearLayout(mA);
        row.setOrientation(LinearLayout.HORIZONTAL);
        hs.addView(row);
        final List<TextView> chips = new ArrayList<>();
        for (int i = 0; i < values.length; i++) {
            final String value = values[i];
            final TextView c = chip(labels[i], true);
            c.setSelected(same(value, cur));
            c.setOnClickListener(v -> {
                if (c.isSelected()) return;
                if (!writeSetting(key, value)) {
                    cantSave();
                    return;
                }
                for (TextView o : chips) o.setSelected(o == c);
                mValues.put(key, value);
                applyChoice(key, title, value);
            });
            chips.add(c);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.rightMargin = dp(8);
            lp.topMargin = dp(6);
            row.addView(c, lp);
        }
        group.addView(hs);
        LinearLayout.LayoutParams groupParams=new LinearLayout.LayoutParams(-1,-2);
        groupParams.topMargin=dp(7);
        mBody.addView(group,groupParams);
    }

    /** An on / off switch for one settings.txt key. */
    private void toggle(final String key, final String title, String noteText, final String onValue,
            final String offValue, String def) {
        String cur = mValues.containsKey(key) ? mValues.get(key) : def;
        LinearLayout row = new LinearLayout(mA);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(14), dp(10), dp(14), dp(10));
        row.setFocusable(true);
        row.setClickable(true);
        StateListDrawable bg = new StateListDrawable();
        bg.addState(new int[] {android.R.attr.state_focused}, AmethystUi.surface(mA,0xFF39294F,7,GOLD));
        bg.addState(new int[] {android.R.attr.state_pressed}, AmethystUi.surface(mA,0xFF39294F,7,AmethystUi.BORDER));
        bg.addState(new int[] {}, AmethystUi.surface(mA,CARD,7,AmethystUi.BORDER));
        row.setBackground(bg);
        LinearLayout texts = new LinearLayout(mA);
        texts.setOrientation(LinearLayout.VERTICAL);
        texts.addView(text(title, 15, TEXT, true));
        if (noteText != null) texts.addView(text(noteText, 12, DIM, false));
        row.addView(texts, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        final TextView state = new TextView(mA);
        state.setTextSize(14);
        state.setTypeface(Typeface.DEFAULT_BOLD);
        state.setGravity(Gravity.CENTER);
        state.setMinWidth(dp(64));
        state.setPadding(dp(12), dp(6), dp(12), dp(6));
        state.setDuplicateParentStateEnabled(false);
        final boolean[] on = {same(cur, onValue)};
        final Runnable paint = () -> {
            state.setText(on[0] ? Strings.t("on") : Strings.t("off"));
            state.setTextColor(on[0] ? 0xFFF4E8FF : DIM);
            state.setBackground(AmethystUi.surface(mA,on[0]?AmethystUi.SELECTED:0xFF34313D,6,on[0]?GOLD:AmethystUi.BORDER));
        };
        paint.run();
        LinearLayout.LayoutParams slp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        slp.leftMargin = dp(12);
        row.addView(state, slp);
        row.setOnClickListener(v -> {
            String value = on[0] ? offValue : onValue;
            if ("detailed_logs".equals(key) && (!(mA instanceof GameActivity) || !syncEnhancedDeveloperAccess((GameActivity)mA))) return;
            if ("enhanced_visual_test".equals(key) || "enhanced_unlit_test".equals(key)) {
                if (!(mA instanceof GameActivity) || !syncEnhancedDeveloperAccess((GameActivity)mA)) {
                    showTab(mTab);
                    return;
                }
                boolean accepted = false;
                try { accepted = nativeApply(key, value); }
                catch (Throwable e) { android.util.Log.w("DSRNative", "Enhanced visual test unavailable", e); }
                if (!accepted) { toast(Strings.t("dev_unavailable")); return; }
                on[0] = "1".equals(value);
                if ("enhanced_unlit_test".equals(key)) sEnhancedUnlitTest = on[0];
                else sEnhancedVisualTest = on[0];
                paint.run();
                mValues.put(key, value);
                toast(Strings.t("graphics_live_note"));
                return;
            }
            if (!writeSetting(key, value)) {
                cantSave();
                return;
            }
            on[0] = !on[0];
            paint.run();
            mValues.put(key, value);
            applyChoice(key, title, value);
        });
        state.setOnClickListener(v -> row.performClick());
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(10);
        mBody.addView(row, lp);
    }

    /** Render scale performance mode sets (the player can move it afterwards; turning the mode off restores theirs). */
    private static final String PERF_SCALE = "0.75";

    /** 1: the GPU has no BC support (performance mode then turns texture_mip_skip on too). */
    private static boolean gpuLacksBc() {
        try {
            return nativeGpuHasBc() == 0;
        } catch (Throwable e) {
            return false;
        }
    }

    /**
     * Performance mode on: remembers the render scale and sets 75%, and on GPUs without BC support remembers
     * texture_mip_skip and turns it on; off: puts the remembered values back.
     */
    private void performanceScale(boolean on) {
        // On GPUs without BC support (the weaker ones: Mali), performance mode also turns on texture mip skip and
        // lighter post-processing; turning it off puts back what they were.
        for (String key : new String[] {"texture_mip_skip"}) {
            if (on && gpuLacksBc()) {
                String was = mValues.containsKey(key) ? mValues.get(key) : "0";
                writeSetting(key + "_before_perf", was);
                mValues.put(key + "_before_perf", was);
                if (writeSetting(key, "1")) mValues.put(key, "1");
            } else if (!on) {
                String before = mValues.get(key + "_before_perf");
                if (before != null && !before.isEmpty()) {  // performance mode had turned it on: restored
                    if (writeSetting(key, before)) mValues.put(key, before);
                    writeSetting(key + "_before_perf", "");
                    mValues.put(key + "_before_perf", "");
                }
            }
        }
        // Performance mode also shrinks the geometry cache to 96 MB (less RAM for 4 GB phones; 64 MB re-copied geometry
        // too often); off puts back what it was.
        if (on) {
            String was = mValues.containsKey("geo_cache_mb") ? mValues.get("geo_cache_mb") : "192";
            writeSetting("geo_cache_mb_before_perf", was);
            mValues.put("geo_cache_mb_before_perf", was);
            if (writeSetting("geo_cache_mb", "96")) mValues.put("geo_cache_mb", "96");
        } else {
            String before = mValues.get("geo_cache_mb_before_perf");
            if (before != null && !before.isEmpty()) {
                if (writeSetting("geo_cache_mb", before)) mValues.put("geo_cache_mb", before);
                writeSetting("geo_cache_mb_before_perf", "");
                mValues.put("geo_cache_mb_before_perf", "");
            }
        }
        String cur = mValues.containsKey("render_scale") ? mValues.get("render_scale") : "1.00";
        String scale;
        if (on) {
            writeSetting("render_scale_before_perf", cur);
            mValues.put("render_scale_before_perf", cur);
            scale = PERF_SCALE;
        } else {
            String before = mValues.get("render_scale_before_perf");
            scale = before == null || before.isEmpty() ? "1.00" : before;
            writeSetting("render_scale_before_perf", "");
            mValues.put("render_scale_before_perf", "");
        }
        if (!writeSetting("render_scale", scale)) {
            cantSave();
            return;
        }
        mValues.put("render_scale", scale);
        showTab(TAB_GRAPHICS);  // the slider shows the new scale
    }

    private static boolean isLiveGraphics(String key) {
        switch (key) {
            case "original_post_fx":
            case "enhanced_post_fx":
            case "enhanced_grade":
            case "enhanced_glow":
            case "enhanced_detail":
            case "enhanced_vignette":
            case "enhanced_visual_test":
            case "enhanced_unlit_test":
            case "enhanced_bloom":
            case "enhanced_exposure":
            case "enhanced_ao":
            case "enhanced_ao_intensity":
            case "enhanced_dof":
            case "enhanced_dof_focus":
            case "esr_quality":
            case "esr_sharpness":
            case "esr_aa":
            case "esr_depth":
            case "esr_precision":
            case "esr_adaptive":
            case "esr_temporal":
            case "esr_capture":
            case "native_frame_repeat":
            case "efg_quality":
            case "efg_multiplier":
            case "enhanced_water":
            case "enhanced_water_quality":
            case "enhanced_phantom_quality":
            case "enhanced_motion_blur":
            case "fxaa":
            case "fsr":
            case "rcas_only":
            case "fsr_half":
            case "fsr_sharpness":
            case "color_grade":
            case "sharp_hud":
            case "anisotropy":
            case "skip_hidden":
            case "skip_prepass":
            case "mali_barriers":
            case "mali_tile_turbo":
            case "late_depth":
            case "low_latency":
            case "present_mode":
            case "adaptive_output":
            case "adaptive_output_scale":
                return true;
            default: return false;
        }
    }
    private void applyChoice(String key, String title, String value) {
        refreshPreset();
        if (key.equals("performance_mode")) performanceScale("1".equals(value));
        boolean now = false;
        try {
            if ("vesper_audio_strength".equals(key)) {
                nativeAudioRestoration(audioStrength(value));
                now = true;
            } else now = nativeApply(key, value);
        } catch (Throwable e) {
            android.util.Log.w("DSRNative", "settings menu: nativeApply failed", e);
        }
        if (key.equals("thermal_control")) {
            ((GameActivity) mA).setThermalControl("1".equals(value));
            now = true;
        } else if (key.equals("fps_counter")) {
            FpsCounter.apply(mA, value);
            now = true;
        } else if (key.equals("keep_alive")) {
            boolean on = "1".equals(value);
            KeepAliveService.apply(mA, on);
            if (on) KeepAliveService.askNotificationPermission(mA);
            now = true;
        } else if (key.equals("touch_skin")) {
            TouchControls.setSkin(mA, value, sSettingsPath);
            now = true;
        } else if (key.equals("touch_camera_recenter")) {
            TouchControls.sRecenter = !"0".equals(value);
            now = true;
        } else if (key.equals("touch_camera_mode")) {
            TouchControls.sSwipe = "swipe".equals(value);
            now = true;
        } else if (key.equals("mobile_experience")) {
            TouchControls.setMobileExperience("1".equals(value));
            now = true;
        } else if (key.startsWith("touch_") && !key.equals("touch_camera_invert")) {
            boolean on = !"0".equals(mValues.get("touch_controls"));
            TouchControls.applySettings(mA, on, parse(mValues.get("touch_opacity"), 0.7f),
                    parse(mValues.get("touch_camera_speed"), 1.0f));
            now = true;
        }
        if (key.equals("aspect_ratio")) updateScaleLabel(parse(mValues.get("render_scale"), 1.0f));
        // Settings that apply at the next start say so in their note: a short toast, not a dialog to dismiss each time.
        toast(now ? (isLiveGraphics(key) ? Strings.t("graphics_live_note") : Strings.t("applied", title)) : Strings.t("changes_next"));
    }

    private void cantSave() {
        popup(Strings.t("cant_save_t"), Strings.t("cant_save", sSettingsPath));
    }

    private static float parse(String s, float def) {
        try {
            return s == null ? def : Float.parseFloat(s);
        } catch (NumberFormatException e) {
            return def;
        }
    }

    void section(String title) {
        TextView t = text(title.toUpperCase(Locale.getDefault()), 13, GOLD, true);
        t.setLetterSpacing(0.09f);
        t.setPadding(dp(3), dp(mBody.getChildCount() == 0 ? 4 : 16), dp(3), dp(5));
        mBody.addView(t);
    }

    // A sub-heading row that folds the settings below it away (tap or A to open / close).
    private static boolean sMaliOpen = false;  // remembered while the app runs

    private TextView subsection(String title) {
        TextView t = text("", 14, GOLD, true);
        t.setPadding(dp(14), dp(12), dp(14), dp(12));
        t.setFocusable(true);
        t.setClickable(true);
        StateListDrawable bg = new StateListDrawable();
        bg.addState(new int[] {android.R.attr.state_focused}, AmethystUi.surface(mA,0xFF39294F,7,GOLD));
        bg.addState(new int[] {android.R.attr.state_pressed}, AmethystUi.surface(mA,0xFF39294F,7,AmethystUi.BORDER));
        bg.addState(new int[] {}, AmethystUi.surface(mA,CARD,7,AmethystUi.BORDER));
        t.setBackground(bg);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(12);
        mBody.addView(t, lp);
        return t;
    }

    // Views [first, end) of mBody are shown or hidden by `header`.
    private void foldable(final TextView header, final String title, int first, int end) {
        final List<View> kids = new ArrayList<>();
        for (int i = first; i < end && i < mBody.getChildCount(); i++) kids.add(mBody.getChildAt(i));
        final Runnable paint = () -> {
            header.setText((sMaliOpen ? "\u25BE  " : "\u25B8  ") + title);
            for (View k : kids) k.setVisibility(sMaliOpen ? View.VISIBLE : View.GONE);
        };
        paint.run();
        header.setOnClickListener(v -> {
            sMaliOpen = !sMaliOpen;
            paint.run();
        });
    }

    private void note(String s) {
        TextView n = text(s, 12, DIM, false);
        n.setPadding(dp(3), dp(4), dp(3), dp(3));
        n.setLineSpacing(dp(2),1f);
        mBody.addView(n);
    }

    TextView text(String s, float sp, int color, boolean bold) {
        TextView t = new TextView(mA);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        return t;
    }

    GradientDrawable rounded(int fill, float radiusDp, int stroke) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(fill);
        g.setCornerRadius(dp(radiusDp));
        if (stroke != 0) g.setStroke(dp(1.5f), stroke);
        return g;
    }

    /** Header chips: less padding and spacing, so the tabs, Close and Quit fit in one row. */
    private void narrow(TextView c) {
        c.setPadding(dp(12), dp(8), dp(12), dp(8));
        c.setMinHeight(dp(36));
        c.setGravity(Gravity.CENTER);
    }

    /** A focusable, clickable choice: gold when chosen, outlined when it has the controller's focus. */
    TextView chip(String label, boolean compact) {
        TextView c = new TextView(mA);
        c.setText(label);
        c.setTextSize(compact ? 14 : 15);
        c.setPadding(dp(compact ? 14 : 16), dp(compact ? 8 : 12), dp(compact ? 14 : 16), dp(compact ? 8 : 12));
        c.setFocusable(true);
        c.setClickable(true);
        StateListDrawable bg = new StateListDrawable();
        bg.addState(new int[] {android.R.attr.state_selected, android.R.attr.state_focused}, AmethystUi.surface(mA,AmethystUi.SELECTED,7,0xFFF0DCFF));
        bg.addState(new int[] {android.R.attr.state_selected}, AmethystUi.surface(mA,AmethystUi.SELECTED,7,GOLD));
        bg.addState(new int[] {android.R.attr.state_focused}, AmethystUi.surface(mA,0xFF39294F,7,GOLD));
        bg.addState(new int[] {android.R.attr.state_pressed}, AmethystUi.surface(mA,0xFF39294F,7,AmethystUi.BORDER));
        bg.addState(new int[] {}, AmethystUi.surface(mA,CARD,7,AmethystUi.BORDER));
        c.setBackground(bg);
        c.setTextColor(new ColorStateList(new int[][] {{android.R.attr.state_selected}, {}},
                new int[] {0xFFF4E8FF, TEXT}));
        if (compact) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.leftMargin = dp(8);
            c.setLayoutParams(lp);
        }
        return c;
    }

    // One message at a time: a new one replaces the one on screen (Android queues toasts, so changing several settings
    // in a row showed "Changes at the next start" again and again long after).
    private Toast mToast;

    private void toast(String text) {
        if (mToast != null) mToast.cancel();
        mToast = Toast.makeText(mA, text, Toast.LENGTH_SHORT);
        mToast.show();
    }

    private void popup(String title, String message) {
        EnhancedDialog d = new EnhancedDialog.Builder(mA)
                .setTitle(title)
                .setMessage(message)
                .setPositiveButton(Strings.t("ok"), null)
                .create();
        GameActivity.showImmersive(d);
    }
}

