package com.dsrnative.app;

import android.app.Activity;
import android.app.Dialog;
import android.content.res.Configuration;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.text.NumberFormat;

/** Session overview. Gameplay and multiplayer remain owned by the existing menu policy. */
final class SessionDashboard {
    private static final int TEXT = 0xfff1eaf5, DIM = 0xffb7aebf, ACCENT = 0xffd0a9ff;
    private static final int BORDER = 0xff594b67, GREEN = 0xff9cdbb3;
    private final Activity activity;
    private final Runnable onDismiss;
    private Dialog dialog;
    private boolean openSettingsOnDismiss;
    private TextView character, level, souls, humanity;

    SessionDashboard(Activity activity, Runnable onDismiss) {
        this.activity = activity;
        this.onDismiss = onDismiss;
    }

    private int dp(float value) {
        return Math.round(value * activity.getResources().getDisplayMetrics().density);
    }

    private GradientDrawable surface(int top, int bottom, int border, float radius) {
        GradientDrawable bg = new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,
                new int[]{top, bottom});
        bg.setCornerRadius(dp(radius));
        bg.setStroke(dp(1), border);
        return bg;
    }

    private TextView text(String value, float size, int color, boolean bold) {
        TextView view = new TextView(activity);
        view.setText(value);
        view.setTextColor(color);
        view.setTextSize(size);
        view.setIncludeFontPadding(false);
        if (bold) view.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        return view;
    }

    private LinearLayout column() {
        LinearLayout view = new LinearLayout(activity);
        view.setOrientation(LinearLayout.VERTICAL);
        return view;
    }

    private LinearLayout card(String icon, String title, String subtitle) {
        LinearLayout view = column();
        view.setPadding(dp(14), dp(13), dp(14), dp(14));
        view.setBackground(surface(0xf125202c, 0xf316151b, BORDER, 9));
        TextView heading = text(title, 13, TEXT, true);
        heading.setLetterSpacing(.035f);
        heading.setGravity(Gravity.CENTER_VERTICAL);
        MenuIcons.apply(heading, icon);
        view.addView(heading);
        TextView note = text(subtitle, 10, DIM, false);
        note.setPadding(0, dp(7), 0, dp(11));
        view.addView(note);
        return view;
    }

    private TextView line(String value, String icon) {
        TextView view = text(value, 12, TEXT, false);
        view.setGravity(Gravity.CENTER_VERTICAL);
        view.setPadding(0, dp(6), 0, dp(6));
        if (icon != null) MenuIcons.apply(view, icon);
        return view;
    }

    private TextView button(String label, String icon, boolean primary, Runnable action) {
        TextView view = text(label, 12, primary ? 0xfffcf8ff : TEXT, true);
        view.setGravity(Gravity.CENTER);
        view.setPadding(dp(12), dp(8), dp(12), dp(8));
        view.setMinHeight(dp(43));
        view.setBackground(primary
                ? surface(0xff694d87, 0xff4c3564, 0xffa984ce, 6)
                : surface(0xf038303e, 0xf024202a, 0xff685a71, 6));
        MenuIcons.apply(view, icon);
        view.setClickable(true);
        view.setFocusable(true);
        view.setOnClickListener(v -> action.run());
        return view;
    }

    private void addColumn(LinearLayout row, LinearLayout card, float weight, boolean vertical) {
        LinearLayout.LayoutParams lp = vertical
                ? new LinearLayout.LayoutParams(-1, -2)
                : new LinearLayout.LayoutParams(0, -2, weight);
        if (vertical) lp.bottomMargin = dp(8); else lp.rightMargin = dp(8);
        row.addView(card, lp);
    }

    void show() {
        dialog = new Dialog(activity);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        MultiplayerClient client = activity instanceof GameActivity ? ((GameActivity) activity).multiplayer() : null;
        boolean inRoom = client != null && client.room != null;
        boolean connected = client != null && client.ready();
        String connection = client == null ? Strings.t("session_unavailable")
                : connected ? Strings.t("session_connected") : Strings.t("session_disconnected");

        LinearLayout root = column();
        root.setPadding(dp(12), dp(10), dp(12), dp(10));

        LinearLayout header = new LinearLayout(activity);
        header.setGravity(Gravity.CENTER_VERTICAL);
        ImageView logo = new ImageView(activity);
        logo.setImageResource(R.mipmap.ic_launcher_foreground);
        logo.setScaleType(ImageView.ScaleType.FIT_CENTER);
        logo.setContentDescription("DSRM");
        header.addView(logo, new LinearLayout.LayoutParams(dp(46), dp(46)));
        LinearLayout brand = column();
        TextView mark = text("DSRM", 22, TEXT, true);
        mark.setTypeface(Typeface.SERIF, Typeface.BOLD);
        brand.addView(mark);
        TextView edition = text("REFORGED MOBILE", 8, ACCENT, true);
        edition.setLetterSpacing(.12f);
        brand.addView(edition);
        header.addView(brand, new LinearLayout.LayoutParams(0, -2, 1));
        TextView title = text(Strings.t("session_title"), 20, TEXT, true);
        title.setTypeface(Typeface.SERIF, Typeface.BOLD);
        title.setGravity(Gravity.CENTER);
        header.addView(title, new LinearLayout.LayoutParams(0, -2, 2));
        root.addView(header);

        LinearLayout overview = new LinearLayout(activity);
        overview.setGravity(Gravity.CENTER_VERTICAL);
        overview.setPadding(dp(11), dp(6), dp(11), dp(6));
        overview.setBackground(surface(0xd827222d, 0xd8191820, 0xff504558, 5));
        TextView subtitle = text(Strings.t("session_overview"), 10, DIM, true);
        subtitle.setLetterSpacing(.06f);
        overview.addView(subtitle, new LinearLayout.LayoutParams(0, -2, 1));
        TextView status = text(connection.toUpperCase(java.util.Locale.ROOT), 10, connected ? GREEN : DIM, true);
        MenuIcons.apply(status, "wifi");
        overview.addView(status);
        LinearLayout.LayoutParams overviewParams = new LinearLayout.LayoutParams(-1, -2);
        overviewParams.topMargin = dp(8);
        overviewParams.bottomMargin = dp(9);
        root.addView(overview, overviewParams);

        ScrollView scroll = new ScrollView(activity);
        scroll.setFillViewport(true);
        scroll.setVerticalScrollBarEnabled(false);
        root.addView(scroll, new LinearLayout.LayoutParams(-1, 0, 1));
        LinearLayout body = new LinearLayout(activity);
        boolean vertical = activity.getResources().getConfiguration().orientation == Configuration.ORIENTATION_PORTRAIT;
        body.setOrientation(vertical ? LinearLayout.VERTICAL : LinearLayout.HORIZONTAL);
        scroll.addView(body);

        LinearLayout area = card("region", Strings.t("session_region").toUpperCase(java.util.Locale.ROOT),
                Strings.t("session_world") + "  /  LORDRAN");
        int map = 0;
        try {
            int[] state = SettingsMenu.nativeNetworkLocal();
            if (state != null && state.length > 0) map = state[0];
        } catch (RuntimeException | UnsatisfiedLinkError ignored) { }
        LinearLayout region = column();
        region.setGravity(Gravity.CENTER);
        region.setPadding(dp(12), dp(18), dp(12), dp(18));
        region.setBackground(surface(0xff41364b, 0xff211c2a, 0xff72617d, 7));
        TextView locationIcon = text("", 15, ACCENT, true);
        locationIcon.setGravity(Gravity.CENTER);
        MenuIcons.apply(locationIcon, "location");
        region.addView(locationIcon);
        TextView mapLabel = text(map > 0 ? Strings.t("session_map", map) : Strings.t("session_map_missing"), 15, TEXT, true);
        mapLabel.setGravity(Gravity.CENTER);
        mapLabel.setPadding(0, dp(9), 0, 0);
        region.addView(mapLabel);
        area.addView(region, new LinearLayout.LayoutParams(-1, -2));
        TextView mapNote = line(Strings.t("session_map_note"), null);
        mapNote.setTextColor(DIM);
        mapNote.setTextSize(10);
        mapNote.setPadding(0, dp(10), 0, 0);
        area.addView(mapNote);
        addColumn(body, area, 1.12f, vertical);

        LinearLayout online = card("multiplayer", Strings.t("session_network").toUpperCase(java.util.Locale.ROOT),
                Strings.t("session_connection"));
        TextView connectionCard = text(connection.toUpperCase(java.util.Locale.ROOT), 15, connected ? GREEN : DIM, true);
        connectionCard.setGravity(Gravity.CENTER_VERTICAL);
        connectionCard.setPadding(dp(12), dp(13), dp(12), dp(13));
        connectionCard.setBackground(connected
                ? surface(0xe6325242, 0xe620342c, 0xff659c79, 7)
                : surface(0xe636303b, 0xe6242229, 0xff645b69, 7));
        MenuIcons.apply(connectionCard, "wifi");
        online.addView(connectionCard, new LinearLayout.LayoutParams(-1, -2));
        TextView room = line(inRoom ? Strings.t("session_room", client.room.name) : Strings.t("session_no_room"), "server");
        room.setPadding(0, dp(14), 0, dp(8));
        online.addView(room);
        TextView onlineNote = line(inRoom ? Strings.t("session_online_note") : Strings.t("session_offline_note"), "shield");
        onlineNote.setTextColor(DIM);
        onlineNote.setTextSize(10);
        online.addView(onlineNote);
        addColumn(body, online, 1.08f, vertical);

        LinearLayout player = card("character", Strings.t("session_player").toUpperCase(java.util.Locale.ROOT),
                Strings.t("session_character"));
        LinearLayout identity = column();
        identity.setPadding(dp(10), dp(9), dp(10), dp(9));
        identity.setBackground(surface(0xff38303e, 0xff29232e, 0xff65576c, 6));
        character = text(Strings.t("session_loading"), 14, TEXT, true);
        MenuIcons.apply(character, "character");
        identity.addView(character);
        level = line(Strings.t("session_level", "—"), null);
        level.setTextColor(DIM);
        identity.addView(level);
        player.addView(identity);
        souls = line(Strings.t("session_souls", "—"), "souls");
        souls.setPadding(0, dp(11), 0, dp(6));
        humanity = line(Strings.t("session_humanity", "—"), "humanity");
        player.addView(souls);
        player.addView(humanity);
        TextView saveNote = line(Strings.t("session_save_note"), null);
        saveNote.setTextColor(DIM);
        saveNote.setTextSize(10);
        player.addView(saveNote);
        addColumn(body, player, 1f, vertical);

        LinearLayout actions = new LinearLayout(activity);
        actions.setGravity(Gravity.CENTER_VERTICAL);
        actions.setPadding(0, dp(9), 0, 0);
        TextView resume = button(Strings.t("session_resume"), "resume", true, () -> dialog.dismiss());
        LinearLayout.LayoutParams resumeParams = new LinearLayout.LayoutParams(0, -2, 1);
        resumeParams.rightMargin = dp(8);
        actions.addView(resume, resumeParams);
        TextView settings = button(Strings.t("session_settings"), "settings", false, () -> {
            openSettingsOnDismiss = true;
            dialog.dismiss();
        });
        actions.addView(settings, new LinearLayout.LayoutParams(0, -2, 1));
        root.addView(actions);

        dialog.setContentView(root);
        dialog.setCanceledOnTouchOutside(false);
        dialog.setOnKeyListener((d, key, event) -> {
            boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
            if (key == KeyEvent.KEYCODE_BUTTON_A || key == KeyEvent.KEYCODE_BACK
                    || key == KeyEvent.KEYCODE_ESCAPE) {
                if (down && event.getRepeatCount() == 0) dialog.dismiss();
                return true;
            }
            if (key == KeyEvent.KEYCODE_BUTTON_B) {
                if (down && event.getRepeatCount() == 0) {
                    View focused = dialog.getCurrentFocus();
                    if (focused == null || focused == root) resume.performClick();
                    else focused.performClick();
                }
                return true;
            }
            return false;
        });
        resume.requestFocus();
        dialog.setOnDismissListener(d -> {
            onDismiss.run();
            if (openSettingsOnDismiss && !activity.isFinishing() && !activity.isDestroyed())
                SettingsMenu.showSettings(activity);
        });
        Window w = dialog.getWindow();
        if (w != null) {
            w.setBackgroundDrawableResource(android.R.color.transparent);
            w.addFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND);
            w.setDimAmount(.72f);
            if (Build.VERSION.SDK_INT >= 31) {
                w.addFlags(WindowManager.LayoutParams.FLAG_BLUR_BEHIND);
                WindowManager.LayoutParams params = w.getAttributes();
                params.setBlurBehindRadius(dp(14));
                w.setAttributes(params);
            }
        }
        GameActivity.showImmersive(dialog);
        if (w != null) {
            android.util.DisplayMetrics metrics = activity.getResources().getDisplayMetrics();
            w.setLayout(Math.round(metrics.widthPixels * .97f), Math.round(metrics.heightPixels * .95f));
        }
        root.setAlpha(0f);
        root.setTranslationY(dp(8));
        root.animate().alpha(1f).translationY(0f).setDuration(220).start();
        new Thread(() -> {
            String result = "";
            try {
                byte[] bytes = SettingsMenu.nativeSessionMap();
                if (bytes != null) result = new String(bytes, java.nio.charset.StandardCharsets.UTF_8);
            } catch (RuntimeException | UnsatisfiedLinkError ignored) { }
            if (!"pt".equals(Strings.itemLanguage())) {
                int separator = result.lastIndexOf(" · ");
                if (separator >= 0) result = result.substring(separator + 3);
            }
            final String label = result;
            activity.runOnUiThread(() -> {
                if (dialog.isShowing() && !label.isEmpty()) mapLabel.setText(label);
            });
        }, "DSR-session-map").start();
        SettingsMenu.readActiveMultiplayerProfile(profile -> {
            if (!dialog.isShowing()) return;
            if (profile == null) {
                character.setText(Strings.t("session_player_missing"));
                return;
            }
            NumberFormat numbers = NumberFormat.getIntegerInstance();
            character.setText(profile.characterName);
            level.setText(Strings.t("session_level", numbers.format(profile.level)));
            souls.setText(Strings.t("session_souls", numbers.format(profile.souls)));
            humanity.setText(Strings.t("session_humanity", profile.humanity < 0 ? "—" : numbers.format(profile.humanity)));
        });
    }
}
