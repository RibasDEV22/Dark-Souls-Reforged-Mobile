package com.dsrnative.app;

import android.app.Activity;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.PixelFormat;
import android.graphics.RectF;
import android.hardware.input.InputManager;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * On-screen controls drawn in a transparent panel window over the game. A fixed stick at the bottom left
 * moves, a smaller stick appears wherever the right side of the screen is touched (not on a button) and turns
 * the camera, and the Switch buttons sit around the edges.
 * They hide when a game controller is connected or used, and come back with a double tap on the screen.
 * State goes to native code (nativeState), which merges it with the controller.
 * The player can move and resize the controls (editLayout, from the settings menu): each group (face buttons, d-pad,
 * stick, each shoulder button, ...) keeps an offset from its default spot in layout units (a tenth of the screen's
 * short side), a size factor and a button mode. Stored in settings.txt as
 * `touch_layout = control:dx,dy[,size[,toggle]];...`. Older face and d-pad entries still set the cluster layout.
 */
public final class TouchControls extends View implements InputManager.InputDeviceListener {
    // nn::hid button bits (src/hle/input.h).
    static final int A = 1, B = 1 << 1, X = 1 << 2, Y = 1 << 3, L3 = 1 << 4, R3 = 1 << 5, L = 1 << 6, R = 1 << 7,
            ZL = 1 << 8, ZR = 1 << 9, PLUS = 1 << 10, MINUS = 1 << 11, LEFT = 1 << 12, UP = 1 << 13, RIGHT = 1 << 14,
            DOWN = 1 << 15;
    private static final int TOGGLE_MODE = 3;  // index of the mode in a layout entry

    static native void nativeState(int buttons, float lx, float ly, float rx, float ry, int menuButtons, int menuToken, boolean legacyMode);
    static native int nativeContext();
    static native int nativeRoute(float x,float y);
    static native boolean nativeTouchSelect(float x,float y,int contextToken);
    static native boolean nativeTouchOutside(float x,float y,int contextToken);
    static native void nativeVisible(boolean visible);
    static native void nativeLog(String text);  // a line for our log (diagnostics)

    private static TouchControls sView;
    /** settings.txt touch_camera_recenter: a thumb resting on the camera stick brings it back to the centre. */
    static volatile boolean sRecenter = true;
    /**
     * settings.txt touch_camera_mode = swipe: the right side of the screen turns the camera the way a mobile game
     * does, by how fast the thumb moves (no stick: the camera stops when the thumb stops). stick (default): the
     * floating camera stick.
     */
    static volatile boolean sSwipe = true;  // touch_camera_mode: swipe unless set to stick
    /** Direct native-menu touch gestures are experimental and opt-in; the virtual gamepad is the default. */
    static volatile boolean sMobileExperience = false;
    /**
     * settings.txt touch_draw = gpu: the controls' window is drawn by Android's OpenGL renderer again (GameActivity
     * itself is not hardware accelerated, see the manifest). Default cpu (an Adreno 630 with Turnip striped the
     * stick and lost its GPU context); a test of whether CPU drawing makes the swipe camera judder on other devices.
     */
    static volatile boolean sGpuDraw = false;
    /** Offsets of the groups from their default spots, in layout units (settings.txt touch_layout). */
    private static volatile Map<String, float[]> sLayout = new HashMap<>();
    private static volatile boolean sLegacyLayout;
    private boolean mEditLegacyLayout;
    /** Groups that can be moved, in settings.txt. */
    static final String[] GROUPS = {"face", "dpad", "stick", "zl", "l", "zr", "r", "minus", "plus", "l3", "lock",
            "a", "b", "x", "y", "dpad_up", "dpad_down", "dpad_left", "dpad_right",
            "attack", "dodge_run", "interact", "quick_item", "defend", "parry", "alternate"};

    /** Size factors a group can have (layout editor: pinch, or - / +). */
    static final float SIZE_MIN = 0.5f, SIZE_MAX = 2.0f, SIZE_STEP = 0.1f;

    /** settings.txt touch_layout -> {dx, dy, size, toggle} per control (unknown groups and bad numbers are skipped). */
    static Map<String, float[]> parseLayout(String s) {
        Map<String, float[]> m = new HashMap<>();
        if (s == null) return m;
        for (String part : s.split(";")) {
            int c = part.indexOf(':');
            if (c <= 0) continue;
            String g = part.substring(0, c).trim().toLowerCase(Locale.ROOT);
            boolean known = false;
            for (String x : GROUPS) known |= x.equals(g);
            if (!known) continue;
            String[] n = part.substring(c + 1).split(",");
            if (n.length < 2) continue;
            try {
                float dx = Float.parseFloat(n[0].trim());
                float dy = Float.parseFloat(n[1].trim());
                float size = n.length > 2 ? Float.parseFloat(n[2].trim()) : 1f;
                float toggle = n.length > TOGGLE_MODE && "1".equals(n[TOGGLE_MODE].trim()) ? 1f : 0f;
                if (Float.isFinite(dx) && Float.isFinite(dy) && Math.abs(dx) < 50 && Math.abs(dy) < 50
                        && Float.isFinite(size))
                    m.put(g, new float[] {dx, dy, Math.max(SIZE_MIN, Math.min(SIZE_MAX, size)), toggle});
            } catch (NumberFormatException ignored) {
            }
        }
        return m;
    }

    static String formatLayout(Map<String, float[]> m) {
        StringBuilder b = new StringBuilder();
        for (String g : GROUPS) {
            float[] o = m.get(g);
            if (o == null) continue;
            float size = o.length > 2 ? o[2] : 1f;
            boolean moved = Math.abs(o[0]) >= 0.005f || Math.abs(o[1]) >= 0.005f, sized = Math.abs(size - 1f) >= 0.005f;
            boolean toggle = isToggle(m, g);
            if (!moved && !sized && !toggle) continue;
            if (b.length() > 0) b.append(';');
            b.append(String.format(Locale.ROOT, "%s:%.2f,%.2f", g, o[0], o[1]));
            if (sized || toggle) b.append(String.format(Locale.ROOT, ",%.2f", size));
            if (toggle) b.append(",1");
        }
        return b.toString();
    }

    private static boolean isToggle(Map<String, float[]> layout, String control) {
        float[] entry = layout.get(control);
        return entry != null && entry.length > TOGGLE_MODE && entry[TOGGLE_MODE] == 1f;
    }

    /** The saved layout (settings.txt touch_layout): applied to the controls at once. */
    static void setLayout(String s) {
        sLayout = parseLayout(s);
        sLegacyLayout = s != null && !s.trim().isEmpty() && !s.startsWith("v2;");
        final TouchControls v = sView;
        if (v != null) v.post(() -> {
            v.releaseAll();
            v.relayout();
        });
    }

    /** Find space for the room chat without taking over a control in a saved layout. */
    static int chatDockX(int left, int y, int width, int height, int gap) {
        TouchControls controls = sView;
        if (controls == null || !controls.mShown || controls.mH <= 0) return left;
        // The session menu belongs to the overlay, not mButtons.
        float menuStart = SESSION_MENU_INSET_DP * controls.mDensity;
        float menuEnd = menuStart + 48f * controls.mDensity;
        if (left < menuEnd + gap && left + width > menuStart - gap && y < menuEnd + gap)
            left = Math.max(left, (int) Math.ceil(menuEnd + gap));
        for (int x = left; x + width <= controls.mW; x += Math.max(1, gap)) {
            boolean overlap = false;
            for (Button button : controls.mButtons) {
                float halfW = button.w / 2 + gap;
                float halfH = (button.round ? button.w : button.h) / 2 + gap;
                if (x < button.cx + halfW && x + width > button.cx - halfW
                        && y < button.cy + halfH && y + height > button.cy - halfH) {
                    overlap = true;
                    break;
                }
            }
            float stickReach = controls.mStickRadius + gap;
            if (x < controls.mStickBaseX + stickReach && x + width > controls.mStickBaseX - stickReach
                    && y < controls.mStickBaseY + stickReach && y + height > controls.mStickBaseY - stickReach)
                overlap = true;
            if (!overlap) return x;
        }
        return -1;
    }

    /** Find vertical space for chat previews and the player-health overlay. */
    static int chatDockY(int x, int top, int width, int height, int gap) {
        TouchControls controls = sView;
        if (controls == null || !controls.mShown || controls.mH <= 0) return top;
        // The session menu belongs to the overlay, not mButtons.
        float menuStart = SESSION_MENU_INSET_DP * controls.mDensity;
        float menuEnd = menuStart + 48f * controls.mDensity;
        if (x < menuEnd + gap && x + width > menuStart - gap && top < menuEnd + gap)
            top = Math.max(top, (int) Math.ceil(menuEnd + gap));
        for (int y = top; y + height <= controls.mH / 2f; y += Math.max(1, height + gap)) {
            boolean overlap = false;
            for (Button button : controls.mButtons) {
                float halfW = button.w / 2 + gap;
                float halfH = (button.round ? button.w : button.h) / 2 + gap;
                if (x < button.cx + halfW && x + width > button.cx - halfW
                        && y < button.cy + halfH && y + height > button.cy - halfH) {
                    overlap = true;
                    break;
                }
            }
            float stickReach = controls.mStickRadius + gap;
            if (x < controls.mStickBaseX + stickReach && x + width > controls.mStickBaseX - stickReach
                    && y < controls.mStickBaseY + stickReach && y + height > controls.mStickBaseY - stickReach)
                overlap = true;
            if (!overlap) return y;
        }
        return -1;
    }

    /** True while the player moves the controls. */
    static volatile boolean sEditing;

    // ---- skins (settings.txt touch_skin) ---------------------------------------------------------------------------
    // A skin is a set of PNG images drawn in place of the plain shapes: built in (assets/skins/<id>/) or the
    // player's own (Games/Reforged/ControlSkins/<folder>/). Names: a b x y l r zl zr minus plus l3 lock dpad_up dpad_down
    // dpad_left dpad_right stick_base stick_nub ring (the camera stick). Pressed feedback uses a cached procedural
    // shader, not alternate images. Each image is fitted into its button, keeping its proportions; a missing
    // image falls back to the plain shape. The Dark Souls skin (by v39192503-ux, issue #33) is the default.
    static final String SKIN_DEFAULT = "dark_souls", SKIN_CLASSIC = "classic";
    static final String[] SKIN_IMAGES = {"a", "b", "x", "y", "l", "r", "zl", "zr", "minus", "plus", "l3", "lock",
            "dpad_up", "dpad_down", "dpad_left", "dpad_right", "stick_base", "stick_nub", "ring",
            "attack", "dodge_run", "interact", "quick_item", "defend", "parry", "alternate"};
    /** The images of the skin in use (name -> bitmap); empty: the plain shapes. */
    private static volatile Map<String, Bitmap> sSkin = new HashMap<>();
    private static volatile Bitmap sSessionMenuIcon;
    private static String sSkinName = "";

    /** The player's skins folder (next to settings.txt). */
    static File skinsDir(String settingsPath) {
        File parent = new File(settingsPath == null ? "" : settingsPath).getParentFile();
        return new File(parent == null ? new File(".") : parent, "ControlSkins");
    }

    /** The player's own skins: folders of the skins folder with at least one known image. */
    static List<String> folderSkins(String settingsPath) {
        List<String> out = new ArrayList<>();
        File[] dirs = skinsDir(settingsPath).listFiles();
        if (dirs == null) return out;
        for (File d : dirs) {
            if (!d.isDirectory() || d.getName().equals(SKIN_DEFAULT) || d.getName().equals(SKIN_CLASSIC)) continue;
            for (String n : SKIN_IMAGES)
                if (new File(d, n + ".png").isFile()) {
                    out.add(d.getName());
                    break;
                }
        }
        java.util.Collections.sort(out, String.CASE_INSENSITIVE_ORDER);
        return out;
    }

    /** Creates the skins folder with a short README the first time (where to put a skin, and its file names). */
    static void prepareSkinsDir(String settingsPath) {
        try {
            File dir = skinsDir(settingsPath);
            File readme = new File(dir, "README.txt");
            if (readme.exists() || (!dir.isDirectory() && !dir.mkdirs())) return;
            StringBuilder b = new StringBuilder();
            b.append("Touch control skins. Make a folder here for each skin (its name is shown in the settings menu,\n")
                    .append("Touch tab, Skin) and put PNG images in it, named:\n\n");
            for (String n : SKIN_IMAGES) b.append("  ").append(n).append(".png\n");
            b.append("\nring.png is the camera stick, which appears where the right side of the screen is touched.\n")
                    .append("Pressed feedback is generated by the Ember shader; legacy _lit.png files are ignored.\n")
                    .append("Images are fitted into their button keeping their proportions,\n")
                    .append("and any image left out is drawn as the plain button. Square images of 160 to 384 pixels\n")
                    .append("work well (larger ones are reduced).\n");
            try (FileOutputStream o = new FileOutputStream(readme)) {
                o.write(b.toString().getBytes("UTF-8"));
            }
        } catch (Exception ignored) {
        }
    }

    /** Loads a skin (on a worker thread) and redraws the controls with it. */
    static void setSkin(final Context context, final String name, final String settingsPath) {
        final String n = name == null || name.isEmpty() ? SKIN_DEFAULT : name;
        if (n.equals(sSkinName)) return;
        sSkinName = n;
        final Context app = context.getApplicationContext();
        new Thread(() -> {
            Map<String, Bitmap> m = new HashMap<>();
            Bitmap menuIcon = loadSkinImage(app, SKIN_DEFAULT, null, "session_menu");
            if (!n.equals(SKIN_CLASSIC)) {
                File dir = n.equals(SKIN_DEFAULT) ? null : new File(skinsDir(settingsPath), n);
                for (String base : SKIN_IMAGES) {
                    Bitmap bm = loadSkinImage(app, n, dir, base);
                    if (bm != null) m.put(base, bm);
                }
            }
            android.util.Log.i("DSRNative", "touch controls: skin " + n + " (" + m.size() + " images)");
            synchronized (TouchControls.class) {
                if (!n.equals(sSkinName)) return;  // another skin was picked meanwhile
                sSkin = m;
                sSessionMenuIcon = menuIcon;
            }
            final TouchControls v = sView;
            if (v != null) v.postInvalidate();
        }, "dsr-skin").start();
    }

    /** One image of a skin, or null: built in (dir null) from the APK's assets, else from the folder. */
    private static Bitmap loadSkinImage(Context app, String skin, File dir, String img) {
        try {
            BitmapFactory.Options o = new BitmapFactory.Options();
            if (dir == null) {
                String path="skins/" + skin + "/" + img + ".png";
                o.inJustDecodeBounds=true;
                try(InputStream in=app.getAssets().open(path)){BitmapFactory.decodeStream(in,null,o);}
                o.inJustDecodeBounds=false;o.inSampleSize=1;
                while(Math.max(o.outWidth,o.outHeight)/o.inSampleSize>512)o.inSampleSize*=2;
                try(InputStream in=app.getAssets().open(path)){return BitmapFactory.decodeStream(in,null,o);}
            }
            File f = new File(dir, img + ".png");
            if (!f.isFile()) return null;
            o.inJustDecodeBounds = true;
            BitmapFactory.decodeFile(f.getPath(), o);
            o.inJustDecodeBounds = false;
            o.inSampleSize = 1;
            while (Math.max(o.outWidth, o.outHeight) / o.inSampleSize > 512) o.inSampleSize *= 2;  // memory bound
            return BitmapFactory.decodeFile(f.getPath(), o);
        } catch (Exception | OutOfMemoryError e) {
            return null;  // missing or unreadable: the plain shape
        }
    }

    private static boolean isLegacyOnlyBit(int bit) {
        return bit == ZR || bit == L3;
    }

    private static String buttonLabel(Button b) {
        if (sMobileExperience) return b.label;
        switch (b.bit) {
            case A: return "A";
            case B: return "B";
            case X: return "X";
            case Y: return "Y";
            case L: return "Z";
            case R: return "R";
            case ZL: return "ZL";
            case ZR: return "ZR";
            case L3: return "L3";
            default: return b.label;
        }
    }

    /** The skin image name of a button, selected for the active control mode. */
    private static String skinName(int bit) {
        if (!sMobileExperience) {
            switch (bit) {
                case A: return "a";
                case B: return "b";
                case X: return "x";
                case Y: return "y";
                // Prefer the action-specific artwork when the selected skin provides it.
                // Older custom skins keep working through their original shoulder-image names.
                case L: return sSkin.containsKey("defend") ? "defend" : "l";
                case R: return sSkin.containsKey("attack") ? "attack" : "r";
                case ZL: return sSkin.containsKey("parry") ? "parry" : "zl";
                case ZR: return "zr";
                case MINUS: return "minus";
                case PLUS: return "plus";
                case L3: return "l3";
                case R3: return "lock";
                case UP: return "dpad_up";
                case DOWN: return "dpad_down";
                case LEFT: return "dpad_left";
                case RIGHT: return "dpad_right";
                default: return "";
            }
        }
        switch (bit) {
            case A: return "dodge_run";
            case B: return "interact";
            case X: return "alternate";
            case Y: return "quick_item";
            case L: return "defend";
            case R: return "attack";
            case ZL: return "parry";
            case ZR: return "zr";
            case MINUS: return "minus";
            case PLUS: return "plus";
            case L3: return "l3";
            case R3: return "lock";
            case UP: return "dpad_up";
            case DOWN: return "dpad_down";
            case LEFT: return "dpad_left";
            case RIGHT: return "dpad_right";
            default: return "";
        }
    }
    /**
     * Lets the player move the controls (shown for it even when they are off or hidden). Save writes the layout to
     * settings.txt; `done` runs on the UI thread when the editor closes (saved or not).
     */
    static void editLayout(final Activity activity, final Runnable done) {
        activity.runOnUiThread(() -> {
            TouchControls v = sView;
            boolean temp = v == null;
            if (temp) v = new TouchControls(activity, 1f, 1f);
            sEditing = true;
            v.startEdit(temp, done);
            if (temp) v.addTo(activity, 0);
        });
    }

    /** Called by native code once the game starts. */
    public static void attach(final Activity activity, final float opacity, final float cameraSpeed,
            final boolean enabled) {
        activity.runOnUiThread(() -> {
            if (sView != null || !enabled || sEditing) return;
            final TouchControls v = new TouchControls(activity, opacity, cameraSpeed);
            v.addTo(activity, 0);
        });
    }

    /**
     * Settings menu: turns the controls on or off and changes their opacity and camera stick speed, at once.
     */
    public static void applySettings(final Activity activity, final boolean enabled, final float opacity,
            final float cameraSpeed) {
        activity.runOnUiThread(() -> {
            if (!enabled) {
                if (sView != null) {
                    TouchControls v = sView;
                    sView = null;
                    v.releaseAll();
                    nativeVisible(false);
                    v.unregisterInputDeviceListener();
                    try {
                        activity.getWindowManager().removeView(v);
                    } catch (Exception e) {
                        android.util.Log.w("DSRNative", "touch controls: could not remove the overlay", e);
                    }
                }
                return;
            }
            if (sView == null) {
                if (sEditing) return;
                final TouchControls v = new TouchControls(activity, opacity, cameraSpeed);
                v.mShown = true;  // turned on by the player: shown even with a controller connected
                v.addTo(activity, 0);
                return;
            }
            sView.mOpacity = Math.max(0.1f, Math.min(1.0f, opacity));
            sView.mCameraSpeed = Math.max(0.1f, Math.min(10f, cameraSpeed));
            sView.invalidate();
        });
    }

    /** Switches the experimental direct-touch menu path without disturbing the legacy virtual gamepad. */
    static void setMobileExperience(final boolean enabled) {
        sMobileExperience=enabled;
        final TouchControls v=sView;
        if(v==null)return;
        v.mActivity.runOnUiThread(() -> {
            if(sView!=v)return;
            v.mHandler.removeCallbacks(v.mContextPoll);
            v.releaseAll();
            v.mAwaitingGameplay=enabled;
            v.mGameplayContextSamples=0;
            v.mMajorUiContext=enabled;
            if(enabled && v.isAttachedToWindow())v.mHandler.postDelayed(v.mContextPoll,100);
            v.relayout();
            v.invalidate();
        });
    }

    /** The settings menu opened: everything held is let go (its releases go to the menu). */
    public static void releaseForMenu() {
        if (sView != null) {
            sView.releaseAll();
            sView.invalidate();
        }
    }

    /** Called by native code when a controller is used while the controls show. */
    public static void controllerUsed(final Activity activity) {
        activity.runOnUiThread(() -> {
            if (sView != null && !sView.mEditing) sView.setShown(false);
        });
    }

    private final Activity mActivity;
    private final float mDensity;
    private final Handler mHandler = new Handler(Looper.getMainLooper());
    private boolean mInputListenerRegistered;
    private boolean mShown = true;
    // Visual alpha is independent from mShown: input stops immediately, while the overlay fades out.
    private float mVisibilityAlpha = 1f;
    private float mFadeStartAlpha = 1f, mFadeTargetAlpha = 1f;
    private long mFadeStartTime;
    private static final long VISIBILITY_FADE_MS = 220;
    private int mSessionMenuPointer = -1;
    private static final float SESSION_MENU_INSET_DP = 12f;

    private boolean onSessionMenu(float x, float y) {
        float size = 48f * mDensity;
        float inset = SESSION_MENU_INSET_DP * mDensity;
        return x >= inset && x <= inset + size && y >= inset && y <= inset + size;
    }

    private static final int K_BUTTON = 0, K_STICK = 1, K_RSTICK = 2, K_NONE = 3, K_ACTION = 4;

    private static final class Button {
        final String label;
        final int bit;
        boolean round;
        final String group;  // moved together in the layout editor
        float cx, cy, w, h;  // centre and size (px)
        int pressCount;
        float visualPress;
        boolean visualTarget;
        long visualHoldUntilMs;
        Button(String label, int bit, boolean round, String group) {
            this.label = label;
            this.bit = bit;
            this.round = round;
            this.group = group;
        }
        boolean hit(float x, float y, float slop) {
            if (sMobileExperience && isLegacyOnlyBit(bit)) return false;
            if (round) {
                float r = w / 2 + slop, dx = x - cx, dy = y - cy;
                return dx * dx + dy * dy <= r * r;
            }
            return Math.abs(x - cx) <= w / 2 + slop && Math.abs(y - cy) <= h / 2 + slop;
        }
    }

    private final List<Button> mButtons = new ArrayList<>();

    // Android pointer IDs range from 0 through 31; keep one slot per possible ID.
    private static final int MAX_POINTERS = 32;
    private final int[] mKind = new int[MAX_POINTERS];
    private final Button[] mOn = new Button[MAX_POINTERS];
    private final float[] mLastX = new float[MAX_POINTERS], mLastY = new float[MAX_POINTERS];
    // Attack is resolved from the duration of this finger's press. A short
    // release emits the native light-attack bit; a held press emits heavy.
    private static final long ATTACK_HOLD_MS = 190, ATTACK_TAP_PULSE_MS = 65;
    private final long[] mAttackDownAt = new long[MAX_POINTERS];
    private final boolean[] mAttackHeavy = new boolean[MAX_POINTERS];
    private boolean mAttackTapPulse;
    private final Runnable mAttackTapRelease = () -> {
        mAttackTapPulse = false;
        sendState();
    };
    // Second fingers placed while others are down (ACTION_POINTER_DOWN) arrived at wrong places on an OPPO Pad Air
    // (Android 13): their position in that one event was the panel's own, not turned with the screen (finger on
    // the A button at 91%, 70% reported at 18%, 152%), while every later event had it right, so the second button
    // never registered. A new finger's first move is compared with where it came down: when it is far off and one
    // of the three turns of the screen puts the down where the move is, the finger is placed again where it really
    // is, and from then on that turn is applied to every such down at once (sPointerTurn: 1 = 90, 2 = 180, 3 = 270).
    private static int sPointerTurn = 0;
    private final boolean[] mFresh = new boolean[MAX_POINTERS];
    private final float[] mFreshX = new float[MAX_POINTERS], mFreshY = new float[MAX_POINTERS];
    private final long[] mFreshAt = new long[MAX_POINTERS];

    private float[] turned(int turn, float x, float y) {
        final float w = getWidth(), h = getHeight();
        switch (turn) {
            case 1: return new float[] {y, h - x};
            case 2: return new float[] {w - x, h - y};
            case 3: return new float[] {w - y, x};
            default: return new float[] {x, y};
        }
    }

    // A finger's first move (see sPointerTurn). True when it was placed again.
    private boolean checkFreshPointer(int id, float x, float y) {
        if (id < 0 || id >= MAX_POINTERS || !mFresh[id]) return false;
        mFresh[id] = false;
        if (android.os.SystemClock.uptimeMillis() - mFreshAt[id] > 250) return false;
        final float diag = (float) Math.hypot(getWidth(), getHeight());
        float[] placed = turned(sPointerTurn, mFreshX[id], mFreshY[id]);
        if (Math.hypot(placed[0] - x, placed[1] - y) < 0.12f * diag) return false;
        for (int turn = 1; turn <= 3; turn++) {
            float[] t = turned(turn, mFreshX[id], mFreshY[id]);
            if (Math.hypot(t[0] - x, t[1] - y) < 0.06f * diag) {
                if (turn != sPointerTurn)
                    touchLog("finger " + id + " came down at the wrong place (" + Math.round(100f * mFreshX[id] / getWidth())
                            + "%, " + Math.round(100f * mFreshY[id] / getHeight()) + "%; Android's position turned "
                            + (90 * turn) + " degrees): placed where it is, and such positions are turned from now on");
                sPointerTurn = turn;
                up(id);
                down(id, x, y);
                return true;
            }
        }
        return false;
    }

    // Stick: fixed in place; a finger that comes down on it (or near it) drives it.
    private int mStickPointer = -1;
    private float mStickBaseX, mStickBaseY, mStickX, mStickY, mStickRadius;
    // Camera stick: shown faintly only while touched; it appears under a finger that touches the right side and
    // its base follows a finger that goes past its edge. Smaller than the left stick; `camera speed` = deflection
    // per distance.
    private int mRStickPointer = -1;
    private float mRBaseX, mRBaseY, mRX, mRY, mRRadius;
    // A thumb resting on it: the base slides under the thumb, so the camera eases to a stop instead of turning
    // on and on. The slide fades in over the first moments of stillness (no jolt when it starts) and runs every
    // display frame (Choreographer), with a short time constant.
    private long mRLastMove;
    private long mRLastFrameNs;
    private static final float REST_START_S = 0.012f, REST_RAMP_S = 0.045f;  // stillness before / to full slide
    private static final float RECENTER_TIME_S = 0.06f;  // time constant of the slide at full strength
    private final android.view.Choreographer.FrameCallback mRecenter = new android.view.Choreographer.FrameCallback() {
        @Override
        public void doFrame(long frameNs) {
            if (mRStickPointer < 0) return;
            if (redirectCameraToMenu()) { sendState(); requestVisualFrame(); return; }
            float dt = mRLastFrameNs == 0 ? 0.016f : Math.min(0.05f, (frameNs - mRLastFrameNs) / 1e9f);
            mRLastFrameNs = frameNs;
            float still = (android.os.SystemClock.uptimeMillis() - mRLastMove) / 1000f;
            float ramp = sRecenter ? Math.max(0f, Math.min(1f, (still - REST_START_S) / REST_RAMP_S)) : 0f;
            ramp = ramp * ramp * (3f - 2f * ramp);  // smoothstep
            if (ramp > 0f && (mRX != mRBaseX || mRY != mRBaseY)) {
                snapshot();
                float k = 1f - (float) Math.exp(-dt * ramp / RECENTER_TIME_S);
                mRBaseX += (mRX - mRBaseX) * k;
                mRBaseY += (mRY - mRBaseY) * k;
                float dx = mRX - mRBaseX, dy = mRY - mRBaseY;
                if (dx * dx + dy * dy < 0.25f) {
                    mRBaseX = mRX;
                    mRBaseY = mRY;
                }
                sendState();
                invalidateChanges();
            }
            android.view.Choreographer.getInstance().postFrameCallback(this);
        }
    };
    private float mCameraSpeed;

    // Swipe camera (sSwipe): the game only has a stick, so the thumb's speed becomes the stick's tilt. Movement is
    // gathered between display frames, turned into a speed (smoothed over a few frames: touch events and display
    // frames do not line up), and full tilt is reached at SWIPE_FULL_DP_S dp per second (divided by the camera
    // speed setting), through a curve that favours the lower half (SWIPE_CURVE). The game ignores small tilts
    // (its own dead zone, and its camera turns slowly near it), so any movement starts at SWIPE_MIN_TILT: a slow
    // drag still turns the camera. When the thumb stops the tilt falls to zero within a few frames.
    // A swipe faster than full tilt can follow would be cut short (the game caps its turn rate): what the cap cut
    // off is kept as a debt and paid back at full tilt once the thumb slows or lifts (at most SWIPE_DEBT_MAX_S), so
    // a fast flick still turns the camera about as far as the thumb went.
    private static final float STICK_DEAD_ZONE = 0.37f, STICK_SCALE = 1f / 1.7241380f;  // the stick vector's: full at 0.95
    // While swiping, the camera turns by the tilt times its slowest turn speed (native code skips the game's turn ramp),
    // so the tilt follows the thumb's speed linearly: the camera turns the same angle for the same thumb travel at any
    // speed. Curve and minimum tilt are off (they made the turn per distance change with speed); smoothing is a little
    // longer (thumb speed measured per display frame jitters, and that now shows directly as camera judder).
    private static final float SWIPE_FULL_DP_S = 220f, SWIPE_MIN_TILT = 0f, SWIPE_CURVE = 1f,
            SWIPE_SMOOTH_S = 0.04f, SWIPE_DEBT_MAX_S = 0f, SWIPE_MAX_TILT = 8f;  // carry-over off: it kept turning after the thumb lifted
    private float mSwipeDebtX, mSwipeDebtY;  // full-tilt seconds the cap cut off, per axis (signed)
    private float mSwipeAccX, mSwipeAccY;  // pixels moved since the last display frame
    private float mSwipeVelX, mSwipeVelY;  // smoothed, pixels per second
    private float mSwipeRX, mSwipeRY;      // the tilt sent to the game
    private float mSwipeDirX, mSwipeDirY;  // the last swipe direction (unit), for a held thumb
    private static final float SWIPE_HOLD_TILT = 1e-3f;  // clear of the pad value rounding (1/32767)
    private long mSwipeLastNs;
    private final android.view.Choreographer.FrameCallback mSwipeFrame = new android.view.Choreographer.FrameCallback() {
        @Override
        public void doFrame(long frameNs) {
            if (redirectCameraToMenu()) { sendState(); requestVisualFrame(); return; }
            float dt = mSwipeLastNs == 0 ? 0.016f : Math.max(0.004f, Math.min(0.05f, (frameNs - mSwipeLastNs) / 1e9f));
            mSwipeLastNs = frameNs;
            float k = 1f - (float) Math.exp(-dt / SWIPE_SMOOTH_S);
            mSwipeVelX += (mSwipeAccX / dt - mSwipeVelX) * k;
            mSwipeVelY += (mSwipeAccY / dt - mSwipeVelY) * k;
            mSwipeAccX = mSwipeAccY = 0;
            float full = SWIPE_FULL_DP_S * mDensity / mCameraSpeed;
            float wx = mSwipeVelX / full, wy = -mSwipeVelY / full;  // wanted tilt, may be past 1
            float len = (float) Math.sqrt(wx * wx + wy * wy);
            float rx = 0, ry = 0;
            if (len < 0.01f) {
                mSwipeVelX = mSwipeVelY = 0;
            } else {
                // Lift past the game's dead zone and keep the direction. Past full tilt the value goes on rising
                // with the thumb's speed (up to SWIPE_MAX_TILT): the game's pad code does not cap it, so a fast
                // flick may turn the camera faster than a stick can (native code lets touch go to 6x, the camera 8x).
                // The camera reads the right stick through actions with no dead zone in the input mapping (18 / 19,
                // logged), then the stick vector's radial dead zone of 0.37: length (len - 0.37) * 1.724, capped at 1
                // (lifted for the swipe camera past full tilt). Sending 0.37 + 0.58 * d makes the camera see d.
                float want = len > 1f ? Math.min(len, SWIPE_MAX_TILT)
                        : SWIPE_MIN_TILT + (1f - SWIPE_MIN_TILT) * (SWIPE_CURVE == 1f ? len : (float) Math.pow(len, SWIPE_CURVE));
                float t = STICK_DEAD_ZONE + STICK_SCALE * want;
                rx = wx / len * t;
                ry = wy / len * t;
                if (len > SWIPE_MAX_TILT) {  // past the most we send: keep what is cut off
                    mSwipeDebtX += (wx - wx / len * SWIPE_MAX_TILT) * dt;
                    mSwipeDebtY += (wy - wy / len * SWIPE_MAX_TILT) * dt;
                    float d = (float) Math.sqrt(mSwipeDebtX * mSwipeDebtX + mSwipeDebtY * mSwipeDebtY);
                    if (d > SWIPE_DEBT_MAX_S) {
                        mSwipeDebtX *= SWIPE_DEBT_MAX_S / d;
                        mSwipeDebtY *= SWIPE_DEBT_MAX_S / d;
                    }
                }
            }
            // Pay the debt back at full tilt while the thumb is slower than that (or lifted). A swipe the other way
            // cancels it.
            if (mSwipeDebtX != 0 || mSwipeDebtY != 0) {
                if (rx * mSwipeDebtX + ry * mSwipeDebtY < 0) {
                    mSwipeDebtX = mSwipeDebtY = 0;
                } else if (len <= SWIPE_MAX_TILT) {
                    float d = (float) Math.sqrt(mSwipeDebtX * mSwipeDebtX + mSwipeDebtY * mSwipeDebtY);
                    float pay = Math.min(d, dt);
                    rx = mSwipeDebtX / d;
                    ry = mSwipeDebtY / d;
                    mSwipeDebtX -= rx * pay;
                    mSwipeDebtY -= ry * pay;
                    if (pay >= d) mSwipeDebtX = mSwipeDebtY = 0;
                }
            }
            // While the thumb is down the game must keep seeing camera input, as with a stick held: when the camera
            // input is exactly zero the game lets its camera follow the character again (it swung back and forth
            // between swipes while walking). A held, still thumb sends the smallest tilt past the game's dead zone in
            // the last direction (the camera sees 1/1000 of full tilt: no visible turn).
            if (rx != 0 || ry != 0) {
                float l = (float) Math.sqrt(rx * rx + ry * ry);
                mSwipeDirX = rx / l;
                mSwipeDirY = ry / l;
            } else if (mRStickPointer >= 0 && (mSwipeDirX != 0 || mSwipeDirY != 0)) {
                float t = STICK_DEAD_ZONE + STICK_SCALE * SWIPE_HOLD_TILT;
                rx = mSwipeDirX * t;
                ry = mSwipeDirY * t;
            }
            if (rx != mSwipeRX || ry != mSwipeRY) {
                mSwipeRX = rx;
                mSwipeRY = ry;
                sendState();
            }
            // Runs while the thumb is down and until the camera has stopped.
            if (mRStickPointer >= 0 || rx != 0 || ry != 0) {
                android.view.Choreographer.getInstance().postFrameCallback(this);
            } else {
                mSwipeLastNs = 0;
            }
        }
    };

    // Double tap (to show the controls again).
    private long mLastTapTime;
    private float mLastTapX, mLastTapY;

    private final Paint mFill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint mStroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint mText = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF mRect = new RectF();

    private TouchControls(Activity activity, float opacity, float cameraSpeed) {
        super(activity);
        mActivity = activity;
        mCameraSpeed = Math.max(0.1f, Math.min(10f, cameraSpeed));
        mDensity = activity.getResources().getDisplayMetrics().density;
        mOpacity = Math.max(0.1f, Math.min(1.0f, opacity));
        mStroke.setStyle(Paint.Style.STROKE);
        mEmber.warm();
        mStroke.setColor(0xFFFFFFFF);
        mText.setColor(0xFFFFFFFF);
        mText.setTextAlign(Paint.Align.CENTER);
        mText.setFakeBoldText(true);
        // Preserve the original DSRM control identities and editor groups.
        // Keep the original legacy labels as a fallback when a skin image is unavailable.
        mButtons.add(new Button("A", A, true, "a"));
        mButtons.add(new Button("B", B, true, "b"));
        mButtons.add(new Button("X", X, true, "x"));
        mButtons.add(new Button("Y", Y, true, "y"));
        mButtons.add(new Button("", L, false, "l"));
        mButtons.add(new Button("", ZL, false, "zl"));
        mButtons.add(new Button("", R, false, "r"));
        mButtons.add(new Button("", ZR, false, "zr"));
        mButtons.add(new Button("−", MINUS, true, "minus"));
        mButtons.add(new Button("+", PLUS, true, "plus"));
        mButtons.add(new Button("▲", UP, false, "dpad_up"));
        mButtons.add(new Button("▼", DOWN, false, "dpad_down"));
        mButtons.add(new Button("◀", LEFT, false, "dpad_left"));
        mButtons.add(new Button("▶", RIGHT, false, "dpad_right"));
        mButtons.add(new Button("L3", L3, true, "l3"));
        mButtons.add(new Button("LOCK", R3, true, "lock"));
        for (int i = 0; i < MAX_POINTERS; i++) mKind[i] = K_NONE;
        // A recognized physical controller already connected: start hidden without an initial flash.
        if (controllerConnected()) mShown = false;
        mVisibilityAlpha = mShown ? 1f : 0f;
        mFadeStartAlpha = mFadeTargetAlpha = mVisibilityAlpha;
        InputManager im = (InputManager) activity.getSystemService(Context.INPUT_SERVICE);
        if (im != null) {
            im.registerInputDeviceListener(this, mHandler);
            mInputListenerRegistered = true;
        }
    }

    private void addTo(final Activity activity, final int attempt) {
        final View decor = activity.getWindow().getDecorView();
        if (decor.getWindowToken() == null) {  // the game's window is not attached yet
            if (attempt < 50) mHandler.postDelayed(() -> addTo(activity, attempt + 1), 100);
            else unregisterInputDeviceListener();
            return;
        }
        WindowManager.LayoutParams lp = new WindowManager.LayoutParams(
                WindowManager.LayoutParams.MATCH_PARENT, WindowManager.LayoutParams.MATCH_PARENT,
                WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN
                        | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                PixelFormat.TRANSLUCENT);
        lp.token = decor.getWindowToken();
        if (sGpuDraw) lp.flags |= WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P)
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        try {
            activity.getWindowManager().addView(this, lp);
            if (mEditTemp) return;  // only for the layout editor
            post(() -> touchLog("touch controls drawn on the " + (isHardwareAccelerated() ? "GPU" : "CPU")));
            sView = this;
            nativeVisible(mShown);
            mMajorUiContext=sMobileExperience && (mAwaitingGameplay || isMajorUiContext(guestContext()));
            mHandler.removeCallbacks(mContextPoll);
            if(sMobileExperience) mHandler.postDelayed(mContextPoll,100);
        } catch (Exception e) {
            unregisterInputDeviceListener();
            android.util.Log.w("DSRNative", "touch controls: could not add the overlay", e);
        }
    }

    private void unregisterInputDeviceListener() {
        if (!mInputListenerRegistered) return;
        mInputListenerRegistered = false;
        InputManager im = (InputManager) mActivity.getSystemService(Context.INPUT_SERVICE);
        if (im != null) im.unregisterInputDeviceListener(this);
    }

    private boolean controllerConnected() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (d == null || d.isVirtual()) continue;
            int s = d.getSources();
            if ((s & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                    || (s & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK)
                return true;
        }
        return false;
    }

    @Override
    public void onInputDeviceAdded(int deviceId) {
        // Re-scan all devices: the callback can arrive before getDevice() exposes the new descriptor.
        refreshControllerVisibility();
    }

    @Override
    public void onInputDeviceRemoved(int deviceId) {
        refreshControllerVisibility();
    }

    @Override
    public void onInputDeviceChanged(int deviceId) {
        refreshControllerVisibility();
    }

    private void refreshControllerVisibility() {
        setShown(!controllerConnected());
    }

    void setShown(boolean shown) {
        if (mEditing) {  // shown while the player moves the controls; restored to `shown` after
            mSavedShown = shown;
            return;
        }
        if (mShown == shown) return;
        mShown = shown; // input ownership changes immediately; only rendering is animated
        releaseAll();
        nativeVisible(shown);
        mFadeStartAlpha = mVisibilityAlpha;
        mFadeTargetAlpha = shown ? 1f : 0f;
        mFadeStartTime = android.os.SystemClock.uptimeMillis();
        invalidate();
    }

    private int mLatched;

    private boolean pressed(Button b) {
        return b.pressCount > 0 || (mLatched & b.bit) != 0;
    }

    private void releaseAll() {
        resetMenuSwipe();
        mHandler.removeCallbacks(mTapPulseRelease);
        mHandler.removeCallbacks(mTapPulseStart);
        mTapPulseStartPending=false;
        mTapPulseButton=0;
        mTapPulseToken=0;
        mTapPulseHead=mTapPulseCount=0;
        mHandler.removeCallbacks(mAttackTapRelease);
        mAttackTapPulse=false;
        java.util.Arrays.fill(mAttackDownAt,0);
        java.util.Arrays.fill(mAttackHeavy,false);
        mLatched = 0;
        for (int i = 0; i < MAX_POINTERS; i++) {
            mKind[i] = K_NONE;
            mOn[i] = null;
            mFresh[i] = false;
        }
        for (Button b : mButtons) b.pressCount = 0;
        mStickPointer = -1;
        clearCameraTouchInput();
        sendState();
        if (mShown && !mEditing) requestVisualFrame();
        else resetVisuals();
    }

    // ---- layout ---------------------------------------------------------------------------------------------

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        super.onSizeChanged(w, h, ow, oh);
        if (mMenuFinger>=0 || mMenuDynamics.active()) releaseAll();
        layout(w, h);
    }

    private Button find(int bit) {
        for (Button b : mButtons)
            if (b.bit == bit) return b;
        return null;
    }

    private void place(int bit, float cx, float cy, float w, float h) {
        Button b = find(bit);
        b.cx = Math.max(w / 2, Math.min(mW - w / 2, cx));
        b.cy = Math.max(h / 2, Math.min(mH - h / 2, cy));
        mPlaced.put(b.group, new float[] {b.cx, b.cy});
        b.w = w;
        b.h = h;
    }

    private void placeGroupedButton(int bit, float x, float y, float size) {
        Button b = find(bit);
        float[] p = at(b.group, x, y);
        float side = size * sz(b.group);
        place(bit, p[0], p[1], side, side);
    }

    private void relayout() {
        if (getWidth() > 0 && getHeight() > 0) layout(getWidth(), getHeight());
        invalidate();
    }

    private float mU, mW, mH;
    private final Map<String, float[]> mDefault = new HashMap<>();  // default spot of each group (px)
    private final Map<String, float[]> mPlaced = new HashMap<>();   // where it is (px)

    /** A group's size factor (1 = default). */
    private float sz(String group) {
        float[] o = (mEditing ? mEditLayout : sLayout).get(group);
        return o != null && o.length > 2 ? o[2] : 1f;
    }

    /** A group's spot: its default plus the player's offset, kept on screen. */
    private float[] at(String group, float x, float y) {
        mDefault.put(group, new float[] {x, y});
        float[] o = (mEditing ? mEditLayout : sLayout).get(group);
        float px = x, py = y;
        if (o != null) {
            px += o[0] * mU;
            py += o[1] * mU;
        }
        float m = 0.6f * mU;
        px = Math.max(m, Math.min(mW - m, px));
        py = Math.max(m, Math.min(mH - m, py));
        float[] p = {px, py};
        mPlaced.put(group, p);
        return p;
    }

    private void configureButtonShapes() {
        // The original gamepad used rectangular shoulder buttons; the experimental cluster uses circles.
        for (int bit : new int[] {L, R, ZL, ZR}) {
            Button button = find(bit);
            if (button != null) button.round = sMobileExperience;
        }
    }

    /** Exact legacy Switch-style gamepad arrangement, scaled against the screen's short side. */
    /** Exact DSRM legacy geometry from the pre-Mobile-Experience implementation. */
    private void layoutLegacyControls(int w, int h, float u) {
        // Original DSRM face cluster: X top, A right, B bottom, Y left.
        float[] f = at("face", w - 3.0f * u, h - 3.0f * u);
        final float fs = sz("face"), fcx = f[0], fcy = f[1];
        final float d = 1.45f * u * fs, fb = 1.3f * u * fs;
        placeGroupedButton(A, fcx + d, fcy, fb);
        placeGroupedButton(B, fcx, fcy + d, fb);
        placeGroupedButton(X, fcx, fcy - d, fb);
        placeGroupedButton(Y, fcx - d, fcy, fb);

        // Compact combat rail, matching the reference while leaving a clear gap
        // above the face-button cluster. All four controls share one visual footprint.
        // Keep native Switch bits: ZL=parry, L=defend, ZR=strong attack, R=normal attack.
        final float sw = 2.2f * u, sh = 0.82f * u;
        final float combatX = w - 1.55f * u;
        float[] p = at("zl", combatX, 1.0f * u);
        place(ZL, p[0], p[1], sw * sz("zl"), sh * sz("zl"));
        p = at("l", combatX, 2.1f * u);
        place(L, p[0], p[1], sw * sz("l"), sh * sz("l"));
        p = at("zr", combatX, 3.2f * u);
        place(ZR, p[0], p[1], sw * sz("zr"), sh * sz("zr"));
        p = at("r", combatX, 4.3f * u);
        place(R, p[0], p[1], sw * sz("r"), sh * sz("r"));

        // Lock-on sits near the lower-right corner, separated from B and the combat rail.
        p = at("lock", w - 1.1f * u, h - 0.85f * u);
        place(R3, p[0], p[1], 1.05f * u * sz("lock"), 1.05f * u * sz("lock"));

        p = at("minus", w / 2f - 1.3f * u, 0.9f * u);
        place(MINUS, p[0], p[1], 1.0f * u * sz("minus"), 1.0f * u * sz("minus"));
        p = at("plus", w / 2f + 1.3f * u, 0.9f * u);
        place(PLUS, p[0], p[1], 1.0f * u * sz("plus"), 1.0f * u * sz("plus"));

        p = at("dpad", 6.9f * u, h - 2.0f * u);
        final float dps = sz("dpad"), dcx = p[0], dcy = p[1];
        final float ds = 0.95f * u * dps, db = 0.9f * u * dps;
        placeGroupedButton(UP, dcx, dcy - ds, db);
        placeGroupedButton(DOWN, dcx, dcy + ds, db);
        placeGroupedButton(LEFT, dcx - ds, dcy, db);
        placeGroupedButton(RIGHT, dcx + ds, dcy, db);

        p = at("l3", 4.7f * u, h - 0.9f * u);
        place(L3, p[0], p[1], 1.0f * u * sz("l3"), 1.0f * u * sz("l3"));

        mStickRadius = 1.6f * u * sz("stick");
        mRRadius = 1.05f * u;
        p = at("stick", 2.8f * u, h - 3.0f * u);
        mStickBaseX = Math.max(mStickRadius, Math.min(w - mStickRadius, p[0]));
        mStickBaseY = Math.max(mStickRadius, Math.min(h - mStickRadius, p[1]));
        mPlaced.put("stick", new float[] {mStickBaseX, mStickBaseY});
    }

    private void layout(int w, int h) {
        final float u = Math.min(w, h) / 10f;  // layout unit: a tenth of the short side
        mU = u;
        mW = w;
        mH = h;
        final boolean legacy = mEditing ? mEditLegacyLayout : sLegacyLayout;
        configureButtonShapes();
        if (!sMobileExperience) {
            layoutLegacyControls(w, h, u);
        } else {
            // Right-side touch cluster: attack is the visual anchor, with five actions
            // arranged around it as a balanced arc. Lock-on sits separately below-left.
            // Coordinates are relative to the short screen side, so spacing scales with resolution.
            float[] p = at("r", w - 2.8f * u, h - 3.0f * u);
            place(R, p[0], p[1], 1.7825f * u * sz("r"), 1.7825f * u * sz("r"));
    
            p = at("l", w - 2.8f * u, h - 4.85f * u);
            place(L, p[0], p[1], 1.265f * u * sz("l"), 1.265f * u * sz("l"));
    
            p = at("a", w - 1.25f * u, h - 3.95f * u);
            place(A, p[0], p[1], 1.265f * u * sz("a"), 1.265f * u * sz("a"));
    
            p = at("zl", w - 1.25f * u, h - 2.05f * u);
            place(ZL, p[0], p[1], 1.265f * u * sz("zl"), 1.265f * u * sz("zl"));
    
            p = at("y", w - 4.25f * u, h - 2.05f * u);
            place(Y, p[0], p[1], 1.265f * u * sz("y"), 1.265f * u * sz("y"));
    
            p = at("b", w - 4.25f * u, h - 3.95f * u);
            place(B, p[0], p[1], 1.15f * u * sz("b"), 1.15f * u * sz("b"));
    
            p = at("x", w - 2.8f * u, h - 1.15f * u);
            place(X, p[0], p[1], 1.265f * u * sz("x"), 1.265f * u * sz("x"));
    
            // Lock-on is placed just left of the main action cluster, clear of the screen edge.
            p = at("lock", w - 5.55f * u, h - 1.45f * u);
            place(R3, p[0], p[1], 1.38f * u * sz("lock"), 1.38f * u * sz("lock"));
            // Minus / plus at the top centre.
            p = at("minus", w / 2f - 1.3f * u, 0.9f * u);
            place(MINUS, p[0], p[1], 1.0f * u * sz("minus"), 1.0f * u * sz("minus"));
            p = at("plus", w / 2f + 1.3f * u, 0.9f * u);
            place(PLUS, p[0], p[1], 1.0f * u * sz("plus"), 1.0f * u * sz("plus"));
            // D-pad, bottom, right of the stick.
            p = at("dpad", 6.9f * u, h - 2.0f * u);
            final float dps = sz("dpad"), dcx = p[0], dcy = p[1], ds = 0.95f * u * dps, db = (legacy ? 0.9f : 0.8f) * u * dps;
            placeGroupedButton(UP, dcx, dcy - ds, db);
            placeGroupedButton(DOWN, dcx, dcy + ds, db);
            placeGroupedButton(LEFT, dcx - ds, dcy, db);
            placeGroupedButton(RIGHT, dcx + ds, dcy, db);
            // Stick: resting spot, and the area where a finger grabs it.
            mStickRadius = (legacy ? 1.6f : 1.5f) * u * sz("stick");
            mRRadius = 1.05f * u;
            p = at("stick", (legacy ? 2.8f : 2.9f) * u, h - (legacy ? 3.0f : 2.5f) * u);
            mStickBaseX = Math.max(mStickRadius, Math.min(w - mStickRadius, p[0]));
            mStickBaseY = Math.max(mStickRadius, Math.min(h - mStickRadius, p[1]));
            mPlaced.put("stick", new float[] {mStickBaseX, mStickBaseY});
        }
        mText.setTextSize(0.45f * u);
        mStroke.setStrokeWidth(Math.max(2f, 0.05f * u));
        // Layout editor: Save / Reset / Cancel in the middle of the screen, the size row (- size +) below them.
        final float bw = 3.0f * u, bh = 1.0f * u, gap = 0.4f * u;
        final float ty = h * (mToolbarHigh ? 0.20f : 0.56f);
        float dockX = w / 2f + 4.1f * u;
        mDockBtn.set(dockX, ty - 1.25f * u, dockX + u, ty - 0.25f * u);
        for (int i = 0; i < 3; i++) {
            float cx = w / 2f + (i - 1) * (bw + gap);
            mTool[i].set(cx - bw / 2, ty - bh / 2, cx + bw / 2, ty + bh / 2);
        }
        final float sb = 1.0f * u, sy = ty + bh / 2 + 0.35f * u + sb / 2, sx = 2.6f * u;
        mSizeBtn[0].set(w / 2f - sx - sb / 2, sy - sb / 2, w / 2f - sx + sb / 2, sy + sb / 2);
        mSizeBtn[1].set(w / 2f + sx - sb / 2, sy - sb / 2, w / 2f + sx + sb / 2, sy + sb / 2);
        mModeBtn.set(w / 2f - 3.1f * u, sy + 0.7f * u, w / 2f + 3.1f * u, sy + 1.6f * u);
    }

    // ---- layout editor --------------------------------------------------------------------------------------

    private boolean mEditing, mEditTemp, mSavedShown;
    private float mSavedAlpha;
    private Runnable mEditDone;
    private Map<String, float[]> mEditLayout = new HashMap<>();
    private int mDragPointer = -1;
    private String mDragGroup;
    private float mDragX, mDragY;
    private final RectF[] mTool = {new RectF(), new RectF(), new RectF()};  // Save, Reset, Cancel
    private final RectF[] mSizeBtn = {new RectF(), new RectF()};  // smaller, bigger (the selected group)
    private final RectF mModeBtn = new RectF(), mDockBtn = new RectF();
    private boolean mToolbarHigh;
    private String mSelGroup;  // the group last touched: what - / + resize
    private int mPinchPointer = -1;  // a second finger while a group is held: pinch to resize it
    private float mPinchDist, mPinchSize;

    private float[] editEntry(String control) {
        return mEditLayout.computeIfAbsent(control, key -> new float[] {0f, 0f, 1f, 0f});
    }

    private void putOffset(String control, float dx, float dy) {
        float[] entry = editEntry(control);
        entry[0] = dx;
        entry[1] = dy;
    }

    private void putSize(String control, float size) {
        editEntry(control)[2] = Math.max(SIZE_MIN, Math.min(SIZE_MAX, Math.round(size * 100f) / 100f));
        relayout();
    }

    private boolean canToggleSelection() {
        return mSelGroup != null && !"stick".equals(mSelGroup);
    }

    private static float distance(MotionEvent e, int a, int b) {
        float dx = e.getX(a) - e.getX(b), dy = e.getY(a) - e.getY(b);
        return (float) Math.sqrt(dx * dx + dy * dy);
    }

    private void startEdit(boolean temp, Runnable done) {
        mEditTemp = temp;
        mEditDone = done;
        mToolbarHigh = false;
        releaseAll();
        mEditing = true;
        resetVisuals();
        mSavedShown = mShown;
        mShown = true;
        mSavedAlpha = mOpacity;
        mOpacity = Math.max(0.85f, mSavedAlpha);
        mEditLegacyLayout = sLegacyLayout;
        mEditLayout = new HashMap<>();
        for (Map.Entry<String, float[]> e : sLayout.entrySet())
            mEditLayout.put(e.getKey(), e.getValue().clone());
        mDragPointer = -1;
        mDragGroup = null;
        mSelGroup = null;
        mPinchPointer = -1;
        relayout();
    }

    private void endEdit(boolean save) {
        if (!mEditing) return;
        if (save) {
            if (!SettingsMenu.writeSetting("touch_layout", (mEditLegacyLayout ? "" : "v2;") + formatLayout(mEditLayout))) {
                android.widget.Toast.makeText(mActivity, Strings.t("cant_save_t"), android.widget.Toast.LENGTH_SHORT).show();
                return;
            }
            sLayout = mEditLayout;
            sLegacyLayout = mEditLegacyLayout;
        }
        mEditing = false;
        sEditing = false;
        mDragPointer = -1;
        mDragGroup = null;
        mOpacity = mSavedAlpha;
        mShown = mSavedShown;
        if (mEditTemp) {
            unregisterInputDeviceListener();
            try {
                mActivity.getWindowManager().removeView(this);
            } catch (Exception e) {
                android.util.Log.w("DSRNative", "touch controls: could not remove the editor", e);
            }
        } else {
            relayout();
        }
        Runnable done = mEditDone;
        mEditDone = null;
        if (done != null) done.run();
    }

    private String groupAt(float x, float y) {
        Button b = hit(x, y);
        if (b != null) return b.group;
        float dx = x - mStickBaseX, dy = y - mStickBaseY, r = mStickRadius * 1.1f;
        return dx * dx + dy * dy <= r * r ? "stick" : null;
    }

    private void editTouch(MotionEvent e) {
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                int i = e.getActionIndex();
                float x = e.getX(i), y = e.getY(i);
                if (mDragPointer >= 0) {  // a second finger while a group is held: pinch resizes that group
                    int d = e.findPointerIndex(mDragPointer);
                    if (mPinchPointer < 0 && d >= 0 && mDragGroup != null) {
                        mPinchPointer = e.getPointerId(i);
                        mPinchDist = Math.max(1f, distance(e, d, i));
                        mPinchSize = sz(mDragGroup);
                    }
                    break;
                }
                if (mSelGroup != null && mSizeBtn[0].contains(x, y)) {
                    putSize(mSelGroup, sz(mSelGroup) - SIZE_STEP);
                    break;
                }
                if (mSelGroup != null && mSizeBtn[1].contains(x, y)) {
                    putSize(mSelGroup, sz(mSelGroup) + SIZE_STEP);
                    break;
                }
                if (mDockBtn.contains(x, y)) {
                    mToolbarHigh = !mToolbarHigh;
                    relayout();
                    break;
                }
                if (canToggleSelection() && mModeBtn.contains(x, y)) {
                    float[] entry = editEntry(mSelGroup);
                    entry[TOGGLE_MODE] = entry[TOGGLE_MODE] == 1f ? 0f : 1f;
                    break;
                }
                if (mTool[0].contains(x, y)) {
                    endEdit(true);
                    return;
                }
                if (mTool[1].contains(x, y)) {
                    mEditLegacyLayout = false;
                    mEditLayout = new HashMap<>();
                    relayout();
                    break;
                }
                if (mTool[2].contains(x, y)) {
                    endEdit(false);
                    return;
                }
                String g = groupAt(x, y);
                if (g != null) {
                    mDragPointer = e.getPointerId(i);
                    mDragGroup = g;
                    mSelGroup = g;
                    mDragX = x;
                    mDragY = y;
                }
                break;
            }
            case MotionEvent.ACTION_MOVE: {
                if (mDragPointer < 0) break;
                int i = e.findPointerIndex(mDragPointer);
                if (i < 0) break;
                float x = e.getX(i), y = e.getY(i);
                if (mPinchPointer >= 0) {  // pinching: resize, no move
                    int j = e.findPointerIndex(mPinchPointer);
                    if (j >= 0) putSize(mDragGroup, mPinchSize * distance(e, i, j) / mPinchDist);
                    mDragX = x;
                    mDragY = y;
                    break;
                }
                float[] def = mDefault.get(mDragGroup), cur = mPlaced.get(mDragGroup);
                if (def == null || cur == null || mU <= 0) break;
                // New spot = where it is + the finger's move; kept on screen by layout().
                float nx = cur[0] + (x - mDragX), ny = cur[1] + (y - mDragY);
                putOffset(mDragGroup, (nx - def[0]) / mU, (ny - def[1]) / mU);
                mDragX = x;
                mDragY = y;
                relayout();
                float[] placed = mPlaced.get(mDragGroup);  // clamped: keep the offset where it stopped
                if (placed != null)
                    putOffset(mDragGroup, (placed[0] - def[0]) / mU, (placed[1] - def[1]) / mU);
                break;
            }
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP: {
                int id = e.getPointerId(e.getActionIndex());
                if (id == mPinchPointer) {
                    mPinchPointer = -1;
                    int i = e.findPointerIndex(mDragPointer);  // moving again from where the held finger is
                    if (i >= 0) {
                        mDragX = e.getX(i);
                        mDragY = e.getY(i);
                    }
                }
                if (id == mDragPointer) {
                    mDragPointer = -1;
                    mDragGroup = null;
                    mPinchPointer = -1;
                }
                break;
            }
            case MotionEvent.ACTION_CANCEL:
                mDragPointer = -1;
                mDragGroup = null;
                mPinchPointer = -1;
                break;
            default:
                break;
        }
        invalidate();
    }

    private void drawEditor(Canvas c) {
        final float u = mU;
        String[] labels = {Strings.t("save"), Strings.t("reset"), Strings.t("cancel")};
        float size = mText.getTextSize();
        mText.setTextSize(0.4f * u);
        for (int i = 0; i < 3; i++) {
            RectF r = mTool[i];
            mFill.setColor(i == 0 ? 0xFFC9A55C : 0xF0242424);
            c.drawRoundRect(r, 0.25f * u, 0.25f * u, mFill);
            c.drawRoundRect(r, 0.25f * u, 0.25f * u, mStroke);
            mText.setColor(i == 0 ? 0xFF151515 : 0xFFFFFFFF);
            c.drawText(labels[i], r.centerX(), r.centerY() - (mText.descent() + mText.ascent()) / 2, mText);
        }
        // Size row: - / + for the selected group, its size between them.
        for (int i = 0; i < 2; i++) {
            RectF r = mSizeBtn[i];
            mFill.setColor(mSelGroup != null ? 0xF0242424 : 0x90242424);
            c.drawRoundRect(r, 0.25f * u, 0.25f * u, mFill);
            c.drawRoundRect(r, 0.25f * u, 0.25f * u, mStroke);
            mText.setColor(mSelGroup != null ? 0xFFFFFFFF : 0x80FFFFFF);
            mText.setTextSize(0.6f * u);
            c.drawText(i == 0 ? "\u2212" : "+", r.centerX(), r.centerY() - (mText.descent() + mText.ascent()) / 2, mText);
        }
        mText.setTextSize(0.38f * u);
        String sizeText = mSelGroup == null ? Strings.t("size_pick")
                : Strings.t("size_of", Math.round(sz(mSelGroup) * 100f));
        float sw2 = mText.measureText(sizeText), scy = mSizeBtn[0].centerY();
        mRect.set(mW / 2f - sw2 / 2 - 0.3f * u, scy - 0.4f * u, mW / 2f + sw2 / 2 + 0.3f * u, scy + 0.4f * u);
        mFill.setColor(0xD0000000);
        c.drawRoundRect(mRect, 0.2f * u, 0.2f * u, mFill);
        mText.setColor(0xFFFFFFFF);
        c.drawText(sizeText, mW / 2f, scy - (mText.descent() + mText.ascent()) / 2, mText);
        if (canToggleSelection()) {
            boolean toggle = isToggle(mEditLayout, mSelGroup);
            mFill.setColor(toggle ? 0xFFC9A55C : 0xF0242424);
            c.drawRoundRect(mModeBtn, 0.25f * u, 0.25f * u, mFill);
            c.drawRoundRect(mModeBtn, 0.25f * u, 0.25f * u, mStroke);
            mText.setColor(toggle ? 0xFF151515 : 0xFFFFFFFF);
            c.drawText(Strings.t(toggle ? "preset_toggle" : "preset_hold"), mModeBtn.centerX(),
                    mModeBtn.centerY() - (mText.descent() + mText.ascent()) / 2, mText);
        }
        String help = Strings.t("edit_help");
        float tw = mText.measureText(help);
        float ty = mTool[0].top - 0.75f * u;
        mRect.set(mW / 2f - tw / 2 - 0.4f * u, ty - 0.45f * u, mW / 2f + tw / 2 + 0.4f * u, ty + 0.45f * u);
        mFill.setColor(0xD0000000);
        c.drawRoundRect(mRect, 0.2f * u, 0.2f * u, mFill);
        mText.setColor(0xFFFFFFFF);
        c.drawText(help, mW / 2f, ty - (mText.descent() + mText.ascent()) / 2, mText);
        mFill.setColor(0xF0242424);
        c.drawRoundRect(mDockBtn, 0.25f * u, 0.25f * u, mFill);
        c.drawRoundRect(mDockBtn, 0.25f * u, 0.25f * u, mStroke);
        mText.setTextSize(0.52f * u);
        c.drawText(mToolbarHigh ? "\u2193" : "\u2191", mDockBtn.centerX(),
                mDockBtn.centerY() - (mText.descent() + mText.ascent()) / 2, mText);
        mText.setTextSize(size);
    }

    // ---- additive guest menu swipe -------------------------------------------------------------------------
    // Never changes the layout, button bindings or menu visibility. The guest's
    // actual menu state decides whether a free finger is a menu swipe or camera.
    private final MenuNavigationDynamics mMenuDynamics=new MenuNavigationDynamics();
    private int mMenuFinger=-1, mMenuToken;
    private boolean mMenuFramePending, mMenuFingerCancelled, mDrawerTracking;
    private float mMenuStartX,mMenuStartY;
    private long mMenuStartAt;
    private static final int MENU_DPAD=LEFT|UP|RIGHT|DOWN;


    // Large native interfaces visually cover the player controls. Touches are
    // still received by this transparent panel and routed to the native menu.
    // The app opens directly on the title screen. Keep player controls hidden
    // until the native classifier reports stable gameplay, rather than
    // flashing them while the first guest HID samples are still being read.
    private boolean mAwaitingGameplay=sMobileExperience;
    private int mGameplayContextSamples;
    private boolean mMajorUiContext=sMobileExperience;
    private static boolean isMajorUiContext(int token) {
        int kind=token&3, navigation=(token>>>2)&3;
        return kind==3 || (kind==2 && navigation!=0);
    }
    private final Runnable mContextPoll = new Runnable() {
        @Override public void run() {
            if (!sMobileExperience || !isAttachedToWindow()) return;
            int context=guestContext();
            if(mAwaitingGameplay) {
                if(context!=0 && (context&3)==1) {
                    if(++mGameplayContextSamples>=3) mAwaitingGameplay=false;
                } else {
                    mGameplayContextSamples=0;
                }
            }
            boolean next=mAwaitingGameplay || isMajorUiContext(context);
            if(next!=mMajorUiContext) {
                mMajorUiContext=next;
                releaseAll();
                invalidate();
            }
            mHandler.postDelayed(this,100);
        }
    };

    // Short virtual face-button presses are emitted for taps on recognized native UI.
    // A small queue keeps rapid taps/double taps as separate HID button edges.
    private static final int TAP_PULSE_QUEUE_SIZE=8;
    private final int[] mTapPulseQueue=new int[TAP_PULSE_QUEUE_SIZE];
    private int mTapPulseButton,mTapPulseHead,mTapPulseCount;
    // A confirm pulse has its own fresh owner token. Native row selection can
    // update the menu's context between ACTION_UP and the queued A press; the
    // finger's original token must not suppress that confirmation.
    private int mTapPulseToken;
    private boolean mTapPulseStartPending;
    private final Runnable mTapPulseStart = new Runnable() {
        @Override public void run() {
            mTapPulseStartPending=false;
            if(!mShown || mEditing || !isAttachedToWindow()) {
                mTapPulseHead=mTapPulseCount=0;
                return;
            }
            int context=guestContext();
            int kind=context&3;
            if(kind!=2 && kind!=3) {
                mTapPulseHead=mTapPulseCount=0;
                mTapPulseToken=0;
                return;
            }
            if(mTapPulseButton!=0 || mTapPulseCount==0)return;
            // Refresh after the native selected-item byte was written. The
            // title menu may publish a new token for the same still-open UI.
            mTapPulseToken=context;
            int bit=mTapPulseQueue[mTapPulseHead];
            mTapPulseHead=(mTapPulseHead+1)%TAP_PULSE_QUEUE_SIZE;
            mTapPulseCount--;
            mTapPulseButton=bit;
            sendState();
            mHandler.removeCallbacks(mTapPulseRelease);
            mHandler.postDelayed(mTapPulseRelease,70);
        }
    };
    private final Runnable mTapPulseRelease = new Runnable() {
        @Override public void run() {
            mTapPulseButton=0;
            sendState();
            scheduleTapPulse(35);
        }
    };
    private void scheduleTapPulse(long delayMs) {
        if(mTapPulseStartPending || mTapPulseButton!=0 || mTapPulseCount==0)return;
        if(!mShown || mEditing || !isAttachedToWindow())return;
        mTapPulseStartPending=true;
        mHandler.postDelayed(mTapPulseStart,Math.max(0,delayMs));
    }
    private void pulseMenuButton(int bit) {
        pulseMenuButton(bit,0);
    }
    private void pulseMenuButton(int bit,long delayMs) {
        if(!sMobileExperience)return;
        int context=guestContext();
        int kind=context&3;
        if(kind!=2 && kind!=3)return;
        if(mTapPulseCount>=TAP_PULSE_QUEUE_SIZE)return;
        mTapPulseToken=context;
        int tail=(mTapPulseHead+mTapPulseCount)%TAP_PULSE_QUEUE_SIZE;
        mTapPulseQueue[tail]=bit;
        mTapPulseCount++;
        scheduleTapPulse(delayMs);
    }
    private boolean selectNativeMenuAt(float x,float y) {
        if(!sMobileExperience || getWidth()<=0 || getHeight()<=0)return false;
        try {
            return nativeTouchSelect(x/getWidth(),y/getHeight(),mMenuToken);
        } catch(UnsatisfiedLinkError ignored) {
            return false;
        }
    }
    private boolean outsideNativeMenuAt(float x,float y) {
        if(!sMobileExperience || getWidth()<=0 || getHeight()<=0)return false;
        try {
            return nativeTouchOutside(x/getWidth(),y/getHeight(),mMenuToken);
        } catch(UnsatisfiedLinkError ignored) {
            return false;
        }
    }

    private int guestContext() {
        try { return nativeContext(); }
        catch (UnsatisfiedLinkError ignored) { return 0; }
    }
    private int menuAt(float x,float y) {
        if(!sMobileExperience || getWidth()<=0||getHeight()<=0)return 0;
        try { return nativeRoute(x/getWidth(),y/getHeight()); }
        catch (UnsatisfiedLinkError ignored) { return 0; }
    }
    private boolean menuGestureValid() {
        if(!sMobileExperience || mMenuToken==0)return false;
        int live=guestContext();
        if(live==mMenuToken)return true;
        if(live==0)return false;
        // Rebind a republished serial only when the new context still belongs
        // to this menu family; dialog transitions remain strict boundaries.
        if(MenuNavigationDynamics.compatibleContext(mMenuToken,live)){
            if((live>>>2)!=(mMenuToken>>>2))cancelMenuCommands();
            mMenuToken=live;
            return true;
        }
        return false;
    }

    private void resetMenuSwipe() {
        if (mMenuFramePending)
            android.view.Choreographer.getInstance().removeFrameCallback(mMenuFrame);
        mMenuFramePending=false;
        mMenuFinger=-1; mMenuFingerCancelled=false; mMenuToken=0;
        mDrawerTracking=false;
        mMenuDynamics.cancel();
    }

    private void cancelMenuCommands() {
        mMenuDynamics.cancel();
    }

    private void requestMenuSwipeFrame() {
        if (!mMenuFramePending && mShown && !mEditing && isAttachedToWindow()) {
            mMenuFramePending=true;
            android.view.Choreographer.getInstance().postFrameCallback(mMenuFrame);
        }
    }

    // Input ownership only: do not write camera orientation, lock-on, follow
    // state or game simulation. The game receives a neutral right stick and
    // keeps its own ordinary camera behavior.
    private void clearCameraTouchInput() {
        if (mRStickPointer>=0 && mRStickPointer < MAX_POINTERS) {
            mKind[mRStickPointer]=K_NONE;
            mFresh[mRStickPointer]=false;
        }
        mRStickPointer=-1;
        mSwipeAccX=mSwipeAccY=mSwipeVelX=mSwipeVelY=mSwipeRX=mSwipeRY=0;
        mSwipeDebtX=mSwipeDebtY=mSwipeDirX=mSwipeDirY=0;
        mSwipeLastNs=mRLastFrameNs=mRLastMove=0;
        android.view.Choreographer choreographer=android.view.Choreographer.getInstance();
        choreographer.removeFrameCallback(mSwipeFrame);
        choreographer.removeFrameCallback(mRecenter);
    }

    private void beginMenuSwipe(int id,float x,float y,long now,int token) {
        cancelMenuCommands();
        mMenuFinger=id; mMenuFingerCancelled=false; mMenuToken=token;
        mMenuStartX=x; mMenuStartY=y; mMenuStartAt=now;
        mDrawerTracking=false;
        mFresh[id]=false;
        mKind[id]=K_NONE;
        mOn[id]=null;
        mMenuDynamics.begin(token,x/mDensity,y/mDensity,now);
        // Native selection is committed only after a hit-test on MOVE/UP.
    }

    private boolean redirectCameraToMenu() {
        if (!sMobileExperience) return false;
        if (mRStickPointer<0 && mSwipeRX==0 && mSwipeRY==0
                && mSwipeVelX==0 && mSwipeVelY==0 && mSwipeAccX==0 && mSwipeAccY==0
                && mSwipeDebtX==0 && mSwipeDebtY==0) return false;
        // A partial panel can be operated by one finger while another keeps
        // controlling the camera. Never steal that second finger once a menu
        // finger already owns the panel gesture.
        if (mMenuFinger>=0) return false;
        int id=mRStickPointer;
        float x=mRX,y=mRY;
        // An existing camera finger transfers only if its current point is on a menu.
        // A released finger has no owner; never reassign residual motion.
        int context=guestContext();
        int token=id>=0?menuAt(x,y):((context&3)==3?context:0);
        if(token==0)return false;
        clearCameraTouchInput();
        // Rebase at the current touch position. Camera travel before the menu
        // appeared must never count as a menu step.
        if (id >= 0 && id < MAX_POINTERS && mMenuFinger<0)
            beginMenuSwipe(id,x,y,android.os.SystemClock.uptimeMillis(),token);
        return true;
    }

    private void moveMenuSwipe(float x,float y,long now) {
        if (mMenuFingerCancelled) return;
        if (!menuGestureValid()) {
            cancelMenuCommands(); mMenuFingerCancelled=true;
            return;
        }
        if(mMenuFinger>=0 && mMenuFinger < MAX_POINTERS) {
            mLastX[mMenuFinger]=x;
            mLastY[mMenuFinger]=y;
        }
        float travel=(float)Math.hypot(x-mMenuStartX,y-mMenuStartY);
        // A tap naturally moves a little. Do not let that jitter generate a
        // D-pad edge before ACTION_UP has had a chance to resolve the exact
        // element under the fingertip.
        if(!mDrawerTracking && travel<=MenuNavigationDynamics.TAP_SLOP_DP*mDensity){
            cancelMenuCommands();
            return;
        }
        // A drag selects using the real finger coordinate. No interpolation:
        // native rows are discrete hitboxes and even a small lag can land on a
        // neighboring row. Once a row is acquired, keep the gesture in direct
        // selection mode until release.
        if(travel>22f*mDensity || mDrawerTracking) {
            boolean hit=selectNativeMenuAt(x,y);
            if(hit) {
                mDrawerTracking=true;
                cancelMenuCommands();
                sendState();
                return;
            }
            if(mDrawerTracking) {
                cancelMenuCommands();
                return;
            }
        }
        mMenuDynamics.move(x/mDensity,y/mDensity,now);
        // Publish every state transition, including the first direction
        // pulse earned by this move. Ignoring the return value drops the first
        // D-pad press; the next frame sees only the release and the menu never advances.
        int before=mMenuDynamics.held();
        int after=mMenuDynamics.tick(android.os.SystemClock.uptimeMillis());
        if(before!=after)sendState();
        if(mMenuDynamics.active())requestMenuSwipeFrame();
    }

    private final android.view.Choreographer.FrameCallback mMenuFrame=new android.view.Choreographer.FrameCallback() {
        @Override public void doFrame(long ns) {
            mMenuFramePending=false;
            if(!sMobileExperience||!mShown||mEditing||!isAttachedToWindow()||!menuGestureValid()){
                cancelMenuCommands();
                if(mMenuFinger>=0)mMenuFingerCancelled=true;
                sendState();
                return;
            }
            int before=mMenuDynamics.held();
            int after=mMenuDynamics.tick(android.os.SystemClock.uptimeMillis());
            if(before!=after)sendState();
            if(mMenuDynamics.active())requestMenuSwipeFrame();
        }
    };

    // ---- touch ----------------------------------------------------------------------------------------------

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (mEditing) {
            editTouch(e);
            return true;
        }
        final int action = e.getActionMasked();
        if (mShown && (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN)) {
            int index = e.getActionIndex();
            if (mSessionMenuPointer < 0 && onSessionMenu(e.getX(index), e.getY(index))) {
                mSessionMenuPointer = e.getPointerId(index);
                return true;
            }
        }
        if (mSessionMenuPointer >= 0) {
            if (action == MotionEvent.ACTION_CANCEL) {
                mSessionMenuPointer = -1;
                releaseAll();
                sendState();
                invalidate();
                return true;
            }
            if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) {
                int index = e.getActionIndex();
                if (e.getPointerId(index) == mSessionMenuPointer) {
                    boolean open = onSessionMenu(e.getX(index), e.getY(index)) && (e.getFlags() & 0x20) == 0;
                    mSessionMenuPointer = -1;
                    if (open) {
                        releaseAll();
                        sendState();
                        invalidate();
                        SettingsMenu.showDashboard(mActivity);
                    }
                    return true;
                }
            }
        }
        if (edgeSwipe(e)) return true;
        if (!mShown) {
            if (action == MotionEvent.ACTION_DOWN) checkDoubleTap(e.getX(), e.getY());
            return true;
        }
        snapshot();
        redirectCameraToMenu();
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                int i = e.getActionIndex(), id = e.getPointerId(i);
                float x = e.getX(i), y = e.getY(i);
                if (action == MotionEvent.ACTION_POINTER_DOWN && id >= 0 && id < MAX_POINTERS) {
                    mFresh[id] = true;
                    mFreshX[id] = x;
                    mFreshY[id] = y;
                    mFreshAt[id] = android.os.SystemClock.uptimeMillis();
                    float[] t = turned(sPointerTurn, x, y);
                    x = t[0];
                    y = t[1];
                }
                down(id, x, y);
                logTouch(e, i, "down");
                break;
            }
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < e.getPointerCount(); i++) {
                    int id = e.getPointerId(i);
                    if (id==mMenuFinger) {
                        // Feed the resolved finger position once per event.
                        // Historical sub-slop samples are intentionally not
                        // replayed: they used to turn a stationary tap into a
                        // pending directional command.
                        moveMenuSwipe(e.getX(i),e.getY(i),e.getEventTime()); continue;
                    }
                    if (checkFreshPointer(id, e.getX(i), e.getY(i))) continue;
                    move(id, e.getX(i), e.getY(i));
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP: {
                int i = e.getActionIndex();
                logTouch(e, i, "up");
                if (e.getPointerId(i) >= 0 && e.getPointerId(i) < MAX_POINTERS) mFresh[e.getPointerId(i)] = false;
                int id = e.getPointerId(i);
                if (id==mMenuFinger) {
                    long now=android.os.SystemClock.uptimeMillis();
                    boolean valid=(e.getFlags()&0x20)==0 && !mMenuFingerCancelled && menuGestureValid();
                    if (valid) moveMenuSwipe(e.getX(i),e.getY(i),e.getEventTime());
                    else cancelMenuCommands();
                    float travel=(float)Math.hypot(e.getX(i)-mMenuStartX,e.getY(i)-mMenuStartY);
                    boolean tap=valid&&MenuNavigationDynamics.isTap(travel/mDensity,
                            now-mMenuStartAt,false,mDrawerTracking);
                    if(tap) {
                        // Cancel any tiny directional residue and resolve the
                        // exact release point. A tap always gets one native
                        // hit-test even if Android delivered a few jitter moves.
                        cancelMenuCommands();
                        boolean directSelection=selectNativeMenuAt(e.getX(i),e.getY(i));
                        // A tap activates only the native item actually under
                        // the finger. Never confirm an unrelated focused row just
                        // because the touch landed somewhere on a fullscreen,
                        // tab or grid surface. Dialogs retain their deliberate
                        // advance fallback when the game exposes no item rectangle.
                        int menuKind=mMenuToken&3;
                        int menuProfile=(mMenuToken>>>2)&3;
                        boolean dialogFallback=menuKind==2 && menuProfile==2;
                        if(directSelection||dialogFallback) {
                            pulseMenuButton(B,directSelection?45:0);
                        } else if(!directSelection &&
                                outsideNativeMenuAt(e.getX(i),e.getY(i))) {
                            // One verified release-point test is enough: the
                            // native side rejects item hits and distant points.
                            pulseMenuButton(A);
                        }
                    }
                    if(valid && mDrawerTracking) selectNativeMenuAt(e.getX(i),e.getY(i));
                    mMenuDynamics.end(now);
                    mDrawerTracking=false;
                    mMenuFinger=-1; mMenuFingerCancelled=false;
                    break;
                }
                Button actionButton = id >= 0 && id < MAX_POINTERS && mKind[id] == K_ACTION ? mOn[id] : null;
                Button releasedButton = id >= 0 && id < MAX_POINTERS ? mOn[id] : null;
                long attackHeldMs = id >= 0 && id < MAX_POINTERS && mAttackDownAt[id] != 0
                        ? android.os.SystemClock.uptimeMillis() - mAttackDownAt[id] : 0;
                boolean lightAttackTap = id >= 0 && id < MAX_POINTERS && mKind[id] == K_BUTTON
                        && releasedButton != null && "attack".equals(releasedButton.group)
                        && attackHeldMs < ATTACK_HOLD_MS && (e.getFlags() & 0x20) == 0
                        && hit(e.getX(i), e.getY(i)) == releasedButton;
                up(id);
                if (lightAttackTap) {
                    mAttackTapPulse = true;
                    mHandler.removeCallbacks(mAttackTapRelease);
                    mHandler.postDelayed(mAttackTapRelease, ATTACK_TAP_PULSE_MS);
                }
                if (actionButton != null && (e.getFlags() & 0x20) == 0
                        && hit(e.getX(i), e.getY(i)) == actionButton) {
                    mLatched ^= actionButton.bit;
                }
                break;
            }
            case MotionEvent.ACTION_CANCEL:
                logTouch(e, -1, "cancel");
                releaseAll();
                break;
            default:
                break;
        }
        sendState();
        logButtons();
        invalidateChanges();
        return true;
    }

    // ---- diagnostics: multi-touch (an OPPO tablet could not hold two buttons at once) -----------------------------
    // Each finger down / up with what it landed on and how many fingers Android reports, touches Android cancelled
    // (the whole gesture, or one finger: FLAG_CANCELED), and every change of the buttons held. The first 400 lines.
    private int mTouchLogs = 0, mLoggedBits = 0;

    private static void touchLog(String text) {
        try {
            nativeLog(text);
        } catch (UnsatisfiedLinkError err) {
            android.util.Log.i("DSRNative", "touch: " + text);
        }
    }

    private String targetOf(int id) {
        if (id < 0 || id >= MAX_POINTERS) return "?";
        switch (mKind[id]) {
            case K_ACTION:
            case K_BUTTON: return mOn[id] != null ? "button " + mOn[id].label : "button (slid off)";
            case K_STICK: return "move stick";
            case K_RSTICK: return sSwipe ? "camera (swipe)" : "camera stick";
            default: return "nothing";
        }
    }

    private void logTouch(MotionEvent e, int i, String what) {
        if (mTouchLogs >= 400) return;
        mTouchLogs++;
        if (i < 0) {
            touchLog("Android cancelled the touches (" + e.getPointerCount()
                    + " fingers were down): everything released");
            return;
        }
        int id = e.getPointerId(i);
        boolean cancelled = android.os.Build.VERSION.SDK_INT >= 33 && (e.getFlags() & 0x20) != 0;  // FLAG_CANCELED
        touchLog(String.format(java.util.Locale.ROOT,
                "finger %d %s at %.0f%%, %.0f%% of the screen: %s; Android reports %d finger(s) down%s", id, what,
                100f * e.getX(i) / Math.max(1, getWidth()), 100f * e.getY(i) / Math.max(1, getHeight()), targetOf(id),
                e.getPointerCount() - ("up".equals(what) ? 1 : 0), cancelled ? " (Android cancelled this finger)" : ""));
    }

    private void logButtons() {
        int bits = 0;
        StringBuilder sb = new StringBuilder();
        for (Button b : mButtons)
            if (b.pressCount > 0) {
                if ((bits & b.bit) == 0) sb.append(sb.length() > 0 ? " + " : "").append(b.label);
                bits |= b.bit;
            }
        if (bits == mLoggedBits || mTouchLogs >= 400) return;
        mLoggedBits = bits;
        mTouchLogs++;
        touchLog("buttons held: " + (sb.length() > 0 ? sb : "none"));
    }

    // ---- swipe in from the left edge: opens the settings menu ------------------------------------------------------
    // A finger that comes down within EDGE_DP of the left edge and moves right by a sixth of the screen's width
    // (mostly sideways) opens the menu, whatever it was pressing (let go first). Without the touch controls, the
    // same gesture is caught by native code (android_main.cpp, OnInput).
    static final float EDGE_DP = 24f;
    private final boolean[] mEdge = new boolean[MAX_POINTERS];
    private final float[] mEdgeX = new float[MAX_POINTERS], mEdgeY = new float[MAX_POINTERS];

    private boolean edgeSwipe(MotionEvent e) {
        final int action = e.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            int i = e.getActionIndex(), id = e.getPointerId(i);
            if (id >= 0 && id < MAX_POINTERS) {
                float x=e.getX(i),y=e.getY(i);
                // The DSRM settings edge gesture never steals a touch already
                // owned by a game menu, dialogue panel or native item hitbox.
                boolean gameUi=menuAt(x,y)!=0 || mMajorUiContext || isMajorUiContext(guestContext());
                mEdge[id] = !gameUi && x <= EDGE_DP * mDensity;
                mEdgeX[id] = x;
                mEdgeY[id] = y;
            }
        } else if (action == MotionEvent.ACTION_MOVE) {
            for (int i = 0; i < e.getPointerCount(); i++) {
                int id = e.getPointerId(i);
                if (id < 0 || id >= MAX_POINTERS || !mEdge[id]) continue;
                if(menuAt(e.getX(i),e.getY(i))!=0 || isMajorUiContext(guestContext())) {
                    mEdge[id]=false;
                    continue;
                }
                float dx = e.getX(i) - mEdgeX[id], dy = Math.abs(e.getY(i) - mEdgeY[id]);
                if (dy > 0.5f * Math.max(dx, 1f) && dy > 24 * mDensity) {
                    mEdge[id] = false;  // mostly up or down: not the gesture
                } else if (dx >= getWidth() / 6f) {
                    mEdge[id] = false;
                    android.util.Log.i("DSRNative", "swipe from the left edge: opening the settings menu");
                    releaseAll();
                    sendState();
                    invalidate();
                    SettingsMenu.show(mActivity);
                    return true;
                }
            }
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) {
            int id = e.getPointerId(e.getActionIndex());
            if (id >= 0 && id < MAX_POINTERS) mEdge[id] = false;
        } else if (action == MotionEvent.ACTION_CANCEL) {
            java.util.Arrays.fill(mEdge, false);
        }
        return false;
    }

    private void checkDoubleTap(float x, float y) {
        long now = android.os.SystemClock.uptimeMillis();
        float slop = 60 * mDensity;
        if (now - mLastTapTime < 350 && Math.abs(x - mLastTapX) < slop && Math.abs(y - mLastTapY) < slop) {
            mLastTapTime = 0;
            setShown(true);
        } else {
            mLastTapTime = now;
            mLastTapX = x;
            mLastTapY = y;
        }
    }

    private Button hit(float x, float y) {
        // Larger, density-aware touch margins: easier to hit on phones without
        // making neighbouring controls unreachable on tablets.
        float shortSide=Math.min(getWidth(),getHeight());
        float slop=Math.min(16f*mDensity,Math.max(9f*mDensity,0.025f*shortSide));
        Button best = null;
        float bestDist = Float.MAX_VALUE;
        for (Button b : mButtons)
            if (b.hit(x, y, slop)) {
                float dx = x - b.cx, dy = y - b.cy, dist = dx * dx + dy * dy;
                if (dist < bestDist) {
                    bestDist = dist;
                    best = b;
                }
            }
        return best;
    }

    private void armAttackHold(int id, Button b) {
        if (!sMobileExperience || id < 0 || id >= MAX_POINTERS || b == null || !"attack".equals(b.group)) return;
        final long started = android.os.SystemClock.uptimeMillis();
        mAttackDownAt[id] = started;
        mAttackHeavy[id] = false;
        mHandler.postDelayed(() -> {
            if (mAttackDownAt[id] == started && mKind[id] == K_BUTTON
                    && mOn[id] == b && mShown && !mEditing) {
                mAttackHeavy[id] = true;
                sendState();
                invalidate();
            }
        }, ATTACK_HOLD_MS);
    }

    private void down(int id, float x, float y) {
        if (id < 0 || id >= MAX_POINTERS) return;
        mLastX[id] = x;
        mLastY[id] = y;
        // Native UI hit testing has priority over virtual player controls.
        // Dialogs own only their bottom text box; free space remains gameplay.
        if(routeFreeTouch(id,x,y))return;
        Button b = hit(x, y);
        if (b != null) {
            mKind[id] = sMobileExperience && isToggle(sLayout, b.group) ? K_ACTION : K_BUTTON;
            mOn[id] = b;
            b.pressCount++;
            armAttackHold(id, b);
        } else if (mStickPointer < 0 && onStick(x, y)) {
            mKind[id] = K_STICK;
            mStickPointer = id;
            mStickX = x;
            mStickY = y;
        } else if (mRStickPointer < 0 && x > getWidth() * 0.5f) {
            mKind[id] = K_RSTICK;
            mRStickPointer = id;
            mRBaseX = mRX = x;
            mRBaseY = mRY = y;
            if (sSwipe) {
                mSwipeAccX = mSwipeAccY = 0;
                mSwipeDebtX = mSwipeDebtY = 0;
                mSwipeDirX = mSwipeDirY = 0;
                android.view.Choreographer.getInstance().removeFrameCallback(mSwipeFrame);
                android.view.Choreographer.getInstance().postFrameCallback(mSwipeFrame);
                return;
            }
            mRLastMove = android.os.SystemClock.uptimeMillis();
            mRLastFrameNs = 0;
            android.view.Choreographer.getInstance().removeFrameCallback(mRecenter);
            android.view.Choreographer.getInstance().postFrameCallback(mRecenter);
        } else {
            mKind[id] = K_NONE;
        }
    }

    private boolean routeFreeTouch(int id,float x,float y) {
        if(!sMobileExperience)return false;
        boolean major=mMajorUiContext || isMajorUiContext(guestContext());
        int token=menuAt(x,y);
        if(token!=0) {
            mKind[id]=K_NONE;
            mOn[id]=null;
            if(mMenuFinger<0)beginMenuSwipe(id,x,y,android.os.SystemClock.uptimeMillis(),token);
            return true;
        }
        // If native state is transitioning but the last sampled state was a
        // large menu, fail closed: never let an invisible player control fire.
        if(major) {
            mKind[id]=K_NONE;
            mOn[id]=null;
            return true;
        }
        if(x<=EDGE_DP*mDensity || onStick(x,y))return false;
        return false;
    }

    private boolean onStick(float x, float y) {
        float dx = x - mStickBaseX, dy = y - mStickBaseY, r = mStickRadius * 1.5f;
        return dx * dx + dy * dy <= r * r;
    }

    private void move(int id, float x, float y) {
        if (id < 0 || id >= MAX_POINTERS) return;
        switch (mKind[id]) {
            case K_BUTTON: {  // slide between buttons (e.g. across the face buttons)
                Button b = hit(x, y);
                if (b != null && sMobileExperience && isToggle(sLayout, b.group)) b = null;
                if (b != mOn[id]) {
                    if (mOn[id] != null) mOn[id].pressCount--;
                    mOn[id] = b;
                    if (b != null) b.pressCount++;
                    mAttackDownAt[id] = 0;
                    mAttackHeavy[id] = false;
                    armAttackHold(id, b);
                }
                break;
            }
            case K_STICK:
                mStickX = x;
                mStickY = y;
                break;
            case K_RSTICK: {
                if (sSwipe) {
                    mSwipeAccX += x - mRX;
                    mSwipeAccY += y - mRY;
                    mRX = x;
                    mRY = y;
                    break;
                }
                if (x != mRX || y != mRY) mRLastMove = android.os.SystemClock.uptimeMillis();
                mRX = x;
                mRY = y;
                float dx = x - mRBaseX, dy = y - mRBaseY, len = (float) Math.sqrt(dx * dx + dy * dy);
                if (len > mRRadius) {  // the base follows the finger
                    mRBaseX = x - dx / len * mRRadius;
                    mRBaseY = y - dy / len * mRRadius;
                }
                break;
            }
            default:
                break;
        }
        mLastX[id] = x;
        mLastY[id] = y;
    }

    private void up(int id) {
        if (id < 0 || id >= MAX_POINTERS) return;
        if ((mKind[id] == K_BUTTON || mKind[id] == K_ACTION) && mOn[id] != null) mOn[id].pressCount--;
        mAttackDownAt[id] = 0;
        mAttackHeavy[id] = false;
        if (mKind[id] == K_STICK) mStickPointer = -1;
        if (mKind[id] == K_RSTICK) mRStickPointer = -1;
        mKind[id] = K_NONE;
        mOn[id] = null;
    }

    private void sendState() {
        redirectCameraToMenu();
        int bits = mLatched;
        for (Button b : mButtons) {
            if (b.pressCount <= 0 || (sMobileExperience && isToggle(sLayout, b.group))) continue;
            if (sMobileExperience && "attack".equals(b.group)) {
                boolean heavy = false;
                for (int id = 0; id < mKind.length; id++)
                    if (mOn[id] == b && mAttackHeavy[id]) { heavy = true; break; }
                if (heavy) bits |= ZR;
                // Light attack is emitted as a short pulse on release. This
                // avoids accidentally starting a light attack before a hold
                // can be classified as heavy.
            } else bits |= b.bit;
        }
        if (sMobileExperience && mAttackTapPulse && (bits & ZR) == 0) bits |= R;
        float lx = 0, ly = 0;
        if (mStickPointer >= 0) {
            float dx = mStickX - mStickBaseX, dy = mStickY - mStickBaseY;
            float len = (float) Math.sqrt(dx * dx + dy * dy);
            if (len > mStickRadius) {  // past the edge: full tilt in that direction
                dx = dx / len * mStickRadius;
                dy = dy / len * mStickRadius;
            }
            lx = dx / mStickRadius;
            ly = -dy / mStickRadius;
            if (Math.abs(lx) < 0.08f && Math.abs(ly) < 0.08f) lx = ly = 0;
        }
        float rx = 0, ry = 0;
        if (sSwipe) {
            rx = mSwipeRX;
            ry = mSwipeRY;
        } else if (mRStickPointer >= 0) {
            // Full tilt at 1 / speed of the ring's radius (speed 1: at the edge).
            float reach = mRRadius / mCameraSpeed;
            rx = Math.max(-1f, Math.min(1f, (mRX - mRBaseX) / reach));
            ry = Math.max(-1f, Math.min(1f, -(mRY - mRBaseY) / reach));
            float rl = (float) Math.sqrt(rx * rx + ry * ry);
            if (rl > 1f) {  // at most full tilt (past 1 lifts the game's camera cap: swipe camera only)
                rx /= rl;
                ry /= rl;
            }
            if (Math.abs(rx) < 0.06f && Math.abs(ry) < 0.06f) rx = ry = 0;
        }
        // Synthetic directions remain separate from the original controls.
        // HID rechecks ownership against the latest guest context at consumption.
        int menuBits=0, token=0;
        if(sMobileExperience) {
            if(mMenuToken!=0 && !menuGestureValid()){
                cancelMenuCommands();
                if(mMenuFinger>=0)mMenuFingerCancelled=true;
                mMenuToken=0;
            }
            menuBits=(bits & MENU_DPAD)==0?mMenuDynamics.held():0;
            menuBits |= mTapPulseButton;  // keep UI confirmation out of gameplay button state
            boolean tapPending=mTapPulseButton!=0 || mTapPulseCount>0 || mTapPulseStartPending;
            if(tapPending && (mTapPulseToken&3)>=2 && (mTapPulseToken&3)<=3)
                token=mTapPulseToken;
            else if(mMenuFinger>=0&&!mMenuFingerCancelled || mMenuDynamics.active())
                token=mMenuToken;
        }
        nativeState(bits, lx, ly, rx, ry, menuBits, token, !sMobileExperience);
    }

    // ---- drawing --------------------------------------------------------------------------------------------

    private final Paint mBitmapPaint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final TouchEmberShader mEmber = new TouchEmberShader();

    // Presentation only: none of these values are read by sendState(), hit testing
    // or the camera input callbacks. Offsets are normalized to survive layout scaling.
    private float mVisualX, mVisualY, mVisualStick, mVisualRDX, mVisualRDY, mVisualR;
    private float mVisualRBX, mVisualRBY;
    private boolean mVisualPending, mVisualRActive;
    private long mVisualLastNs;
    private static final long VISUAL_MIN_PRESS_MS = 55;
    private static final float VISUAL_ATTACK_S = .070f, VISUAL_RELEASE_S = .155f;
    private static float visualStep(float value, float target, float amount) {
        return value < target ? Math.min(target, value + amount) : Math.max(target, value - amount);
    }
    private static float visualEase(float value) {
        return value * value * (3f - 2f * value);
    }
    private static float visualLerp(float value, float target, float k) {
        float next = value + (target - value) * k;
        return Math.abs(next - target) < .003f ? target : next;
    }
    private final android.view.Choreographer.FrameCallback mVisualFrame = this::advanceVisuals;

    private void requestVisualFrame() {
        if (!mShown || mEditing || !isAttachedToWindow()) return;
        long now = android.os.SystemClock.uptimeMillis();
        for (Button b : mButtons) {
            boolean target = pressed(b);
            if (target && !b.visualTarget) b.visualHoldUntilMs = now + VISUAL_MIN_PRESS_MS;
            b.visualTarget = target;
        }
        if (mVisualPending) return;
        mVisualPending = true;
        mVisualLastNs = System.nanoTime();
        android.view.Choreographer.getInstance().postFrameCallback(mVisualFrame);
    }

    private void resetVisuals() {
        if (mVisualPending) android.view.Choreographer.getInstance().removeFrameCallback(mVisualFrame);
        mVisualPending = false;
        mVisualLastNs = 0;
        mVisualX = mVisualY = mVisualStick = mVisualRDX = mVisualRDY = mVisualR = 0;
        mVisualRActive = false;
        for (Button b : mButtons) {
            b.visualPress = 0;
            b.visualTarget = false;
            b.visualHoldUntilMs = 0;
        }
    }

    @Override
    protected void onDetachedFromWindow() {
        mHandler.removeCallbacks(mContextPoll);
        unregisterInputDeviceListener();
        mHandler.removeCallbacks(mTapPulseRelease);
        mHandler.removeCallbacks(mTapPulseStart);
        releaseAll();
        resetVisuals();
        super.onDetachedFromWindow();
    }

    private void advanceVisuals(long frameNs) {
        mVisualPending = false;
        if (!mShown || mEditing || !isAttachedToWindow()) {
            resetVisuals();
            return;
        }
        float dt = Math.max(0f, Math.min(.05f, (frameNs - mVisualLastNs) * 1e-9f));
        mVisualLastNs = frameNs;
        long now = android.os.SystemClock.uptimeMillis();
        boolean again = false;
        mDirty.setEmpty();

        boolean active = mStickPointer >= 0;
        float x = 0, y = 0;
        if (active && mStickRadius > 0) {
            x = (mStickX - mStickBaseX) / mStickRadius;
            y = (mStickY - mStickBaseY) / mStickRadius;
            float len = (float) Math.sqrt(x*x + y*y);
            if (len > 1f) { x /= len; y /= len; }
        }
        float k = 1f - (float) Math.exp(-dt / (active ? .035f : .048f));
        float nx = visualLerp(mVisualX, x, k), ny = visualLerp(mVisualY, y, k);
        float n = visualStep(mVisualStick, active ? 1f : 0f,
                dt / (active ? VISUAL_ATTACK_S : VISUAL_RELEASE_S));
        if (nx != mVisualX || ny != mVisualY || n != mVisualStick)
            addDirty(mStickBaseX, mStickBaseY, 1.5f*mStickRadius, 1.5f*mStickRadius);
        mVisualX = nx; mVisualY = ny; mVisualStick = n;
        again |= nx != x || ny != y || n != (active ? 1f : 0f);

        // Camera ring keeps its last anchor until the fade-out finishes.
        boolean camera = mRStickPointer >= 0 && !sSwipe;
        float rx = 0, ry = 0;
        float oldBX = mVisualRBX, oldBY = mVisualRBY;
        float oldR = mVisualR, oldDX = mVisualRDX, oldDY = mVisualRDY;
        if (camera && mRRadius > 0) {
            mVisualRBX = mRBaseX; mVisualRBY = mRBaseY;
            rx = (mRX - mRBaseX) / mRRadius;
            ry = (mRY - mRBaseY) / mRRadius;
            float len = (float) Math.sqrt(rx*rx + ry*ry);
            if (len > 1f) { rx /= len; ry /= len; }
            if (!mVisualRActive) { mVisualRDX = 0; mVisualRDY = 0; }
        }
        mVisualRActive = camera;
        mVisualRDX = visualLerp(mVisualRDX, rx, k);
        mVisualRDY = visualLerp(mVisualRDY, ry, k);
        mVisualR = sSwipe ? 0f : visualStep(mVisualR, camera ? 1f : 0f,
                dt / (camera ? VISUAL_ATTACK_S : VISUAL_RELEASE_S));
        if (oldR != mVisualR || oldDX != mVisualRDX || oldDY != mVisualRDY
                || oldBX != mVisualRBX || oldBY != mVisualRBY) {
            if (oldR > 0) addDirty(oldBX, oldBY, 1.5f*mRRadius, 1.5f*mRRadius);
            if (mVisualR > 0) addDirty(mVisualRBX, mVisualRBY, 1.5f*mRRadius, 1.5f*mRRadius);
        }
        again |= mVisualRDX != rx || mVisualRDY != ry || mVisualR != (camera ? 1f : 0f);

        for (Button b : mButtons) {
            boolean on = b.visualTarget || now < b.visualHoldUntilMs;
            float target = on ? 1f : 0f;
            float next = visualStep(b.visualPress, target, dt / (on ? VISUAL_ATTACK_S : VISUAL_RELEASE_S));
            if (next != b.visualPress)
                addDirty(b.cx, b.cy, b.w/2, (b.round ? b.w : b.h)/2);
            b.visualPress = next;
            again |= next != target || (!b.visualTarget && on);
        }
        if (!mDirty.isEmpty()) invalidate(mDirty.left, mDirty.top, mDirty.right, mDirty.bottom);
        if (again) {
            mVisualPending = true;
            android.view.Choreographer.getInstance().postFrameCallback(mVisualFrame);
        } else {
            mVisualLastNs = 0;
        }
    }

    /**
     * Draws a cached skin image with optional shader-generated pressed feedback.
     * False if the skin has no such image (the plain shape is drawn instead).
     */
    private boolean drawSkin(Canvas c, Map<String, Bitmap> skin, String name, float lit, float cx, float cy, float w,
            float h, int alpha) {
        Bitmap bm = skin.get(name);
        if (bm == null) return false;
        float s = Math.min(w / bm.getWidth(), h / bm.getHeight());
        int dw = Math.max(1, Math.round(bm.getWidth() * s)), dh = Math.max(1, Math.round(bm.getHeight() * s));
        mBitmapPaint.setAlpha(alpha);
        Bitmap image=scaled(skin,bm,dw,dh);
        int left = Math.round(cx - dw / 2f), top = Math.round(cy - dh / 2f);
        c.drawBitmap(image, left, top, mBitmapPaint);
        if (lit > 0f && !name.equals("stick_base") && !name.equals("stick_nub")) {
            Bitmap glow = mEmber.pressed(image);
            if (glow != null) {
                mBitmapPaint.setAlpha(Math.round(alpha * lit));
                c.drawBitmap(glow, left, top, mBitmapPaint);
            }
        }
        return true;
    }

    // Drawn on the CPU (GameActivity is not hardware accelerated: on an Adreno 630, Android's OpenGL drawing of this
    // window next to our Vulkan driver came out striped and its GPU context failed, killing the game). So each
    // skin image is scaled once to its size on screen and then only copied, a touch redraws only what it changed
    // (invalidateChanges), and the opacity is applied to the redrawn area alone (View.setAlpha would blend the
    // whole screen-sized window on every redraw).
    private float mOpacity = 1f;
    private final Map<Bitmap, Bitmap[]> mScaled = new HashMap<>();
    private Map<String, Bitmap> mScaledFor;

    /** The skin image at w x h pixels, made once (bitmap scaling every frame is slow on the CPU). */
    private Bitmap scaled(Map<String, Bitmap> skin, Bitmap bm, int w, int h) {
        if (skin != mScaledFor) {  // another skin: its scaled images are made again
            mScaled.clear();
            mEmber.clear();
            mScaledFor = skin;
        }
        if (bm.getWidth() == w && bm.getHeight() == h) return bm;
        Bitmap[] pair=mScaled.get(bm);
        if(pair==null){pair=new Bitmap[2];mScaled.put(bm,pair);}
        for(Bitmap sc:pair)if(sc!=null&&sc.getWidth()==w&&sc.getHeight()==h)return sc;
        Bitmap sc=Bitmap.createScaledBitmap(bm,w,h,true);
        pair[1]=pair[0];pair[0]=sc;
        return sc;
    }

    // State before a touch event, to redraw only the parts it changed.
    private int mSnapStick, mSnapR;
    private float mSnapSX, mSnapSY, mSnapRX, mSnapRY, mSnapRBX, mSnapRBY;
    private long mSnapPressed;
    private final android.graphics.Rect mDirty = new android.graphics.Rect();

    private long pressedMask() {
        long m = 0;
        for (int i = 0; i < mButtons.size(); i++)
            if (pressed(mButtons.get(i))) m |= 1L << i;
        return m;
    }

    private void snapshot() {
        mSnapStick = mStickPointer;
        mSnapSX = mStickX;
        mSnapSY = mStickY;
        mSnapR = mRStickPointer;
        mSnapRX = mRX;
        mSnapRY = mRY;
        mSnapRBX = mRBaseX;
        mSnapRBY = mRBaseY;
        mSnapPressed = pressedMask();
    }

    private void addDirty(float cx, float cy, float halfW, float halfH) {
        int pad = 3;
        mDirty.union((int) Math.floor(cx - halfW) - pad, (int) Math.floor(cy - halfH) - pad,
                (int) Math.ceil(cx + halfW) + pad, (int) Math.ceil(cy + halfH) + pad);
    }

    /** Redraws what changed since snapshot(): the stick, the camera stick and buttons pressed or let go. */
    private void invalidateChanges() {
        if (!mShown) return;
        requestVisualFrame();
        mDirty.setEmpty();
        if (mStickPointer != mSnapStick || (mStickPointer >= 0 && (mStickX != mSnapSX || mStickY != mSnapSY)))
            addDirty(mStickBaseX, mStickBaseY, 1.5f * mStickRadius, 1.5f * mStickRadius);  // base and knob travel
        if (!sSwipe && (mRStickPointer != mSnapR || mRX != mSnapRX || mRY != mSnapRY || mRBaseX != mSnapRBX
                || mRBaseY != mSnapRBY)) {
            if (mSnapR >= 0) addDirty(mSnapRBX, mSnapRBY, 1.5f * mRRadius, 1.5f * mRRadius);  // where it was
            if (mRStickPointer >= 0) addDirty(mRBaseX, mRBaseY, 1.5f * mRRadius, 1.5f * mRRadius);  // where it is
        }
        long changed = pressedMask() ^ mSnapPressed;
        for (int i = 0; i < mButtons.size(); i++) {
            if ((changed & (1L << i)) == 0) continue;
            Button b = mButtons.get(i);
            addDirty(b.cx, b.cy, b.w / 2, (b.round ? b.w : b.h) / 2);
        }
        if (!mDirty.isEmpty()) invalidate(mDirty.left, mDirty.top, mDirty.right, mDirty.bottom);
    }

    @Override
    protected void onDraw(Canvas c) {
        if (mEditing) mVisibilityAlpha = 1f;
        else if (mVisibilityAlpha != mFadeTargetAlpha) {
            float t = Math.min(1f, (android.os.SystemClock.uptimeMillis() - mFadeStartTime)
                    / (float) VISIBILITY_FADE_MS);
            // Smoothstep keeps the transition gentle without introducing an animator allocation.
            float eased = t * t * (3f - 2f * t);
            mVisibilityAlpha = mFadeStartAlpha + (mFadeTargetAlpha - mFadeStartAlpha) * eased;
            if (t < 1f) postInvalidateDelayed(16);
            else mVisibilityAlpha = mFadeTargetAlpha;
        }
        if (mVisibilityAlpha <= 0.001f) return;
        // Composite user opacity and controller-driven fade over the complete overlay.
        int alpha = Math.max(0, Math.min(255, Math.round(255f * mOpacity * mVisibilityAlpha)));
        final int sc = alpha < 255 ? c.saveLayerAlpha(new RectF(c.getClipBounds()), alpha) : -1;
        drawControls(c);
        if (sc >= 0) c.restoreToCount(sc);
    }

    private void drawControls(Canvas c) {
        if (mEditing) c.drawColor(0x50000000);
        final Map<String, Bitmap> skin = sSkin;
        if (!mEditing) {
            float left = SESSION_MENU_INSET_DP * mDensity, top = SESSION_MENU_INSET_DP * mDensity, size = 48f * mDensity;
            Bitmap menuIcon = sSessionMenuIcon;
            if (menuIcon != null) {
                mFill.setColor(Color.WHITE);
                c.drawBitmap(menuIcon, null, new RectF(left, top, left + size, top + size), mFill);
            } else {
                mFill.setColor(0xaa201d19);
                c.drawCircle(left + size / 2, top + size / 2, size / 2, mFill);
                mText.setColor(Color.WHITE);
                float oldSize = mText.getTextSize();
                mText.setTextSize(21f * mDensity);
                c.drawText("☰", left + size / 2, top + size * .65f, mText);
                mText.setTextSize(oldSize);
            }
        }
        // Keep gameplay controls hidden while a major native interface is open.
        if (!mEditing && sMobileExperience && mMajorUiContext) return;

        // Stick (the knob stays inside the ring).
        final float bx = mStickBaseX, by = mStickBaseY;
        final boolean stickSel = mEditing && ("stick".equals(mDragGroup) || "stick".equals(mSelGroup));
        if (stickSel || !drawSkin(c, skin, "stick_base", 0f, bx, by, 2 * mStickRadius,
                2 * mStickRadius, 255)) {
            mFill.setColor(stickSel ? 0xA0C9A55C : 0x40000000);
            c.drawCircle(bx, by, mStickRadius, mFill);
            c.drawCircle(bx, by, mStickRadius, mStroke);
        }
        float kx = bx + mVisualX * mStickRadius, ky = by + mVisualY * mStickRadius;
        float stickLit = visualEase(mVisualStick);
        int stickAlpha = Math.round(255 * stickLit);
        if (stickAlpha > 0) mEmber.joystick(c,bx,by,mStickRadius,kx-bx,ky-by,stickAlpha);
        if (!drawSkin(c, skin, "stick_nub", 0f, kx, ky, mStickRadius, mStickRadius, 255)) {
            mFill.setColor((Math.round(96 + 64 * stickLit) << 24) | 0xFFFFFF);
            c.drawCircle(kx, ky, mStickRadius * 0.45f, mFill);
        }
        if (stickAlpha > 0) mEmber.knob(c,kx,ky,mStickRadius*.5f,stickAlpha);

        // The camera ring follows its existing input anchor, but the handle and
        // opacity are interpolated independently. Swipe mode stays invisible.
        if (mVisualR > 0f && !sSwipe) {
            float fade = visualEase(mVisualR);
            final int a = Math.min(255, Math.round(255 * 0.10f * fade / Math.max(0.1f, mOpacity)));
            final int sa = Math.min(255, Math.round(255 * 0.40f * fade / Math.max(0.1f, mOpacity)));
            float rbx = mVisualRBX, rby = mVisualRBY;
            if (!drawSkin(c, skin, "ring", 0f, rbx, rby, 2 * mRRadius, 2 * mRRadius, sa)) {
                mFill.setColor(a << 24);
                c.drawCircle(rbx, rby, mRRadius, mFill);
                int oldColor = mStroke.getColor();
                mStroke.setAlpha(a);
                c.drawCircle(rbx, rby, mRRadius, mStroke);
                mStroke.setColor(oldColor);
            }
            float dx = mVisualRDX * mRRadius, dy = mVisualRDY * mRRadius;
            mEmber.joystick(c,rbx,rby,mRRadius,dx,dy,sa);
            if (!drawSkin(c, skin, "stick_nub", 0f, rbx + dx, rby + dy, mRRadius, mRRadius, sa)) {
                mFill.setColor((a << 24) | 0xFFFFFF);
                c.drawCircle(rbx + dx, rby + dy, mRRadius * 0.45f, mFill);
            }
            mEmber.knob(c,rbx+dx,rby+dy,mRRadius*.5f,sa);
        }
        // Buttons.
        for (Button b : mButtons) {
            if (sMobileExperience && isLegacyOnlyBit(b.bit)) continue;
            float lit = visualEase(b.visualPress);
            boolean sel = mEditing && (b.group.equals(mDragGroup) || b.group.equals(mSelGroup));
            if (drawSkin(c, skin, skinName(b.bit), lit, b.cx, b.cy, b.w, b.round ? b.w : b.h, 255)) {
                if (sel) {
                    int outlineColor = mStroke.getColor();
                    mStroke.setColor(0xFFC9A55C);
                    if (b.round) c.drawCircle(b.cx, b.cy, b.w / 2, mStroke);
                    else {
                        mRect.set(b.cx - b.w / 2, b.cy - b.h / 2, b.cx + b.w / 2, b.cy + b.h / 2);
                        c.drawRoundRect(mRect, 0.2f * mU, 0.2f * mU, mStroke);
                    }
                    mStroke.setColor(outlineColor);
                }
                continue;
            }
            mFill.setColor(sel ? 0xC0C9A55C : 0x50000000);
            if (b.round) {
                c.drawCircle(b.cx, b.cy, b.w / 2, mFill);
                if (lit > 0 && !sel) mEmber.plain(c,b.cx,b.cy,b.w,b.w,true,0,lit);
                c.drawCircle(b.cx, b.cy, b.w / 2, mStroke);
            } else {
                mRect.set(b.cx - b.w / 2, b.cy - b.h / 2, b.cx + b.w / 2, b.cy + b.h / 2);
                float r = Math.min(b.w, b.h) * 0.3f;
                c.drawRoundRect(mRect, r, r, mFill);
                if (lit > 0 && !sel) mEmber.plain(c,b.cx,b.cy,b.w,b.h,false,r,lit);
                c.drawRoundRect(mRect, r, r, mStroke);
            }
            mText.setColor(0xFFFFFFFF);
            String label = buttonLabel(b);
            float size = mText.getTextSize();
            if (label.length() > 2) mText.setTextSize(size * 0.7f);
            c.drawText(label, b.cx, b.cy - (mText.descent() + mText.ascent()) / 2, mText);
            mText.setTextSize(size);
        }
        if (mEditing) drawEditor(c);
    }
}

