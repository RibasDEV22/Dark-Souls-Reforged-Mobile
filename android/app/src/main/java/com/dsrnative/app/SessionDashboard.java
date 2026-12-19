package com.dsrnative.app;

import android.app.Activity;
import android.app.Dialog;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.text.NumberFormat;

/** Session overview. Gameplay and multiplayer remain owned by the existing menu policy. */
final class SessionDashboard {
    private static final int INK = 0xffeee6d6, MUTED = 0xffb8aea1, GOLD = 0xffdfb879;
    private final Activity activity;
    private final Runnable onDismiss;
    private Dialog dialog;
    private TextView character, level, souls, humanity;

    SessionDashboard(Activity activity, Runnable onDismiss) {
        this.activity = activity;
        this.onDismiss = onDismiss;
    }

    private int dp(float value) {
        return Math.round(value * activity.getResources().getDisplayMetrics().density);
    }

    private GradientDrawable panel(int color, int border, float radius) {
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(color);
        bg.setCornerRadius(dp(radius));
        bg.setStroke(dp(1), border);
        return bg;
    }

    private TextView text(String value, float size, int color, boolean bold) {
        TextView view = new TextView(activity);
        view.setText(value);
        view.setTextColor(color);
        view.setTextSize(size);
        view.setFontFeatureSettings("kern");
        if (bold) view.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        return view;
    }

    private LinearLayout column() {
        LinearLayout view = new LinearLayout(activity);
        view.setOrientation(LinearLayout.VERTICAL);
        return view;
    }

    private LinearLayout card(String eyebrow, String title) {
        LinearLayout view = column();
        view.setPadding(dp(14), dp(12), dp(14), dp(14));
        view.setBackground(panel(0xe81a1b1b, 0xff5d5142, 9));
        TextView small = text(eyebrow, 10, GOLD, true);
        small.setLetterSpacing(.12f);
        view.addView(small);
        TextView heading = text(title, 18, INK, true);
        heading.setPadding(0, dp(5), 0, dp(12));
        view.addView(heading);
        return view;
    }

    private void addLine(LinearLayout card, TextView value) {
        value.setPadding(0, dp(5), 0, dp(5));
        card.addView(value);
    }

    private TextView button(String label, Runnable action) {
        TextView view = text(label, 13, INK, true);
        view.setGravity(Gravity.CENTER);
        view.setPadding(dp(14), dp(10), dp(14), dp(10));
        view.setMinHeight(dp(44));
        view.setBackground(panel(0xff302c27, 0xff8b755a, 6));
        view.setOnClickListener(v -> action.run());
        return view;
    }

    private void addAction(LinearLayout row, TextView child) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, -2, 1);
        lp.rightMargin = dp(7);
        row.addView(child, lp);
    }

    void show() {
        dialog = new Dialog(activity);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        LinearLayout root = column();
        root.setPadding(dp(20), dp(14), dp(20), dp(14));
        root.setBackground(panel(0xe5121516, 0xff6a5943, 10));

        LinearLayout header = new LinearLayout(activity);
        header.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout brand = column();
        TextView mark = text("DSRM", 25, INK, true);
        mark.setTypeface(Typeface.SERIF, Typeface.BOLD);
        brand.addView(mark);
        brand.addView(text("REFORGED MOBILE", 9, GOLD, true));
        header.addView(brand, new LinearLayout.LayoutParams(0, -2, 1));
        TextView title = text(Strings.t("session_title"), 21, INK, true);
        title.setTypeface(Typeface.SERIF, Typeface.BOLD);
        title.setGravity(Gravity.CENTER);
        header.addView(title, new LinearLayout.LayoutParams(0, -2, 2));
        TextView close = button("✕", () -> dialog.dismiss());
        header.addView(close);
        root.addView(header);

        TextView subtitle = text(Strings.t("session_overview"), 10, MUTED, true);
        subtitle.setLetterSpacing(.12f);
        subtitle.setPadding(0, dp(8), 0, dp(10));
        root.addView(subtitle);

        ScrollView scroll = new ScrollView(activity);
        scroll.setFillViewport(true);
        scroll.setVerticalScrollBarEnabled(false);
        root.addView(scroll, new LinearLayout.LayoutParams(-1, 0, 1));
        LinearLayout body = new LinearLayout(activity);
        body.setOrientation(activity.getResources().getConfiguration().orientation
                == android.content.res.Configuration.ORIENTATION_PORTRAIT
                ? LinearLayout.VERTICAL : LinearLayout.HORIZONTAL);
        scroll.addView(body);

        LinearLayout area = card(Strings.t("session_world"), Strings.t("session_region"));
        int map = 0;
        try {
            int[] state = SettingsMenu.nativeNetworkLocal();
            if (state != null && state.length > 0) map = state[0];
        } catch (RuntimeException | UnsatisfiedLinkError ignored) { }
        TextView mapLabel = text(map > 0 ? Strings.t("session_map", map) : Strings.t("session_map_missing"), 15, INK, true);
        addLine(area, mapLabel);
        addLine(area, text(Strings.t("session_map_note"), 11, MUTED, false));
        addColumn(body, area);

        LinearLayout online = card(Strings.t("session_connection"), Strings.t("session_network"));
        MultiplayerClient client = activity instanceof GameActivity ? ((GameActivity) activity).multiplayer() : null;
        boolean inRoom = client != null && client.room != null;
        String connection = client == null ? Strings.t("session_unavailable") : client.ready() ? Strings.t("session_connected") : Strings.t("session_disconnected");
        addLine(online, text(connection.toUpperCase(java.util.Locale.ROOT), 15,
                client != null && client.ready() ? 0xff92d59d : MUTED, true));
        addLine(online, text(inRoom ? Strings.t("session_room", client.room.name) : Strings.t("session_no_room"), 13, INK, false));
        addLine(online, text(inRoom ? Strings.t("session_online_note") : Strings.t("session_offline_note"), 11, MUTED, false));
        addColumn(body, online);

        LinearLayout player = card(Strings.t("session_character"), Strings.t("session_player"));
        character = text(Strings.t("session_loading"), 15, INK, true);
        level = text(Strings.t("session_level", "—"), 13, INK, false);
        souls = text(Strings.t("session_souls", "—"), 13, INK, false);
        humanity = text(Strings.t("session_humanity", "—"), 13, INK, false);
        addLine(player, character);
        addLine(player, level);
        addLine(player, souls);
        addLine(player, humanity);
        addLine(player, text(Strings.t("session_save_note"), 10, MUTED, false));
        addColumn(body, player);

        LinearLayout actions = new LinearLayout(activity);
        actions.setPadding(0, dp(10), 0, 0);
        addAction(actions, button(Strings.t("session_resume"), () -> dialog.dismiss()));
        addAction(actions, button(Strings.t("session_settings"), () -> {
            dialog.dismiss();
            SettingsMenu.showSettings(activity);
        }));
        root.addView(actions);
        dialog.setContentView(root);
        dialog.setCanceledOnTouchOutside(false);
        dialog.setOnDismissListener(d -> onDismiss.run());
        Window w = dialog.getWindow();
        if (w != null) {
            w.setBackgroundDrawableResource(android.R.color.transparent);
            w.addFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND);
            w.setDimAmount(.65f);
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
            w.setLayout(Math.round(metrics.widthPixels * .96f), Math.round(metrics.heightPixels * .93f));
        }
        root.setAlpha(0f);
        root.setTranslationY(dp(8));
        root.animate().alpha(1f).translationY(0f).setDuration(200).start();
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

    private void addColumn(LinearLayout row, LinearLayout card) {
        boolean vertical = row.getOrientation() == LinearLayout.VERTICAL;
        LinearLayout.LayoutParams lp = vertical
                ? new LinearLayout.LayoutParams(-1, -2)
                : new LinearLayout.LayoutParams(0, -1, 1);
        if (vertical) lp.bottomMargin = dp(8); else lp.rightMargin = dp(8);
        row.addView(card, lp);
    }
}
