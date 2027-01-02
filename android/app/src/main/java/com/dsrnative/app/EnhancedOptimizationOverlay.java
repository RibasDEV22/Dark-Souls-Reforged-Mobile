package com.dsrnative.app;

import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;
import java.util.Locale;

/** Displays only native Enhanced Optimization Engine work reported by the Vulkan backend. */
final class EnhancedOptimizationOverlay {
    private static final int BG = 0xff101016, PANEL = 0xff171720;
    private static final int TEXT = 0xffeeeaf6, MUTED = 0xffaaa3bb, ACCENT = 0xffb19af1;
    private final GameActivity activity;
    private FrameLayout root;
    private ProgressBar bar;
    private TextView heading, counter, detail, analysis, shaders, pipelines, summary, cancel;
    private boolean cancelSent;

    EnhancedOptimizationOverlay(GameActivity activity) { this.activity = activity; }
    boolean isShowing() { return root != null; }
    private int dp(float n) { return Math.round(n * activity.getResources().getDisplayMetrics().density); }

    private GradientDrawable bg(int color, int radius, int stroke) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(color); d.setCornerRadius(dp(radius));
        if (stroke != 0) d.setStroke(dp(1), stroke);
        return d;
    }
    private TextView text(String value, int size, int color, boolean bold) {
        TextView t = new TextView(activity);
        t.setText(value); t.setTextSize(size); t.setTextColor(color);
        t.setTypeface(Typeface.create("sans-serif", bold ? Typeface.BOLD : Typeface.NORMAL));
        return t;
    }
    private void row(LinearLayout layout, View child, int top) {
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(-1, -2);
        p.topMargin = dp(top); layout.addView(child, p);
    }
    private void show() {
        if (root != null || activity.isFinishing() || activity.isDestroyed()) return;
        root = new FrameLayout(activity);
        root.setBackgroundColor(BG);
        root.setClickable(true);
        root.setFocusable(true);
        ScrollView scroll = new ScrollView(activity);
        scroll.setFillViewport(true);
        scroll.setVerticalScrollBarEnabled(false);
        root.addView(scroll, new FrameLayout.LayoutParams(-1, -1));
        FrameLayout center = new FrameLayout(activity);
        center.setPadding(dp(24), dp(18), dp(24), dp(18));
        scroll.addView(center, new ScrollView.LayoutParams(-1, -2));
        LinearLayout card = new LinearLayout(activity);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setPadding(dp(24), dp(20), dp(24), dp(20));
        card.setBackground(bg(PANEL, 18, 0xff30283f));
        int width = Math.min(dp(560), activity.getResources().getDisplayMetrics().widthPixels - dp(48));
        center.addView(card, new FrameLayout.LayoutParams(Math.max(dp(180), width), -2, Gravity.CENTER));

        TextView brand = text("DARK SOULS REFORGED MOBILE", 10, ACCENT, true);
        brand.setLetterSpacing(.12f); row(card, brand, 0);
        TextView title = text("ENHANCED", 30, TEXT, true);
        title.setLetterSpacing(.12f); row(card, title, 4);
        row(card, text("Optimization Engine  •  Pre-launch", 13, MUTED, false), 0);

        LinearLayout header = new LinearLayout(activity);
        header.setGravity(Gravity.CENTER_VERTICAL);
        heading = text("Analyzing graphics environment", 15, TEXT, true);
        counter = text("", 21, ACCENT, true);
        header.addView(heading, new LinearLayout.LayoutParams(0, -2, 1));
        header.addView(counter, new LinearLayout.LayoutParams(-2, -2));
        row(card, header, 24);

        bar = new ProgressBar(activity, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        bar.setProgressTintList(ColorStateList.valueOf(ACCENT));
        bar.setProgressBackgroundTintList(ColorStateList.valueOf(0xff30283f));
        bar.setIndeterminateTintList(ColorStateList.valueOf(ACCENT));
        LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(-1, dp(8));
        bp.topMargin = dp(10); card.addView(bar, bp);
        detail = text("", 12, MUTED, false); row(card, detail, 8);

        View divider = new View(activity); divider.setBackgroundColor(0xff30283f);
        LinearLayout.LayoutParams line = new LinearLayout.LayoutParams(-1, dp(1));
        line.topMargin = dp(16); card.addView(divider, line);
        analysis = text("◌  Analyze GPU, driver and runtime identity", 13, MUTED, false); row(card, analysis, 12);
        shaders = text("◌  Restore and validate known shader variants", 13, MUTED, false); row(card, shaders, 8);
        pipelines = text("◌  Compile verified pipeline recipes", 13, MUTED, false); row(card, pipelines, 8);

        summary = text("Inspecting graphics environment…", 11, MUTED, false);
        summary.setLineSpacing(dp(2), 1.0f);
        row(card, summary, 16);

        cancel = text("SKIP OPTIONAL PREPARATION", 11, ACCENT, true);
        cancel.setGravity(Gravity.CENTER);
        cancel.setPadding(dp(12), dp(12), dp(12), dp(12));
        cancel.setBackground(bg(0xff211d2c, 10, 0xff51406f));
        cancel.setOnClickListener(v -> {
            if (cancelSent) return;
            cancelSent = true;
            cancel.setText("FINISHING CURRENT TASK…");
            cancel.setTextColor(MUTED);
            cancel.setAlpha(.65f);
            try { SettingsMenu.nativeOptimizationCancel(); }
            catch (UnsatisfiedLinkError ignored) { }
        });
        row(card, cancel, 16);

        activity.addContentView(root, new ViewGroup.LayoutParams(-1, -1));
        root.bringToFront();
    }

    void update(long packed, String nativeSummary) {
        int phase = (int)(packed >>> 48);
        if (phase == 0) { hide(); return; }
        show();
        if (root == null) return;

        int total = (int)((packed >>> 24) & 0xffffffL);
        int done = Math.min(total, (int)(packed & 0xffffffL));
        boolean reading = phase == 1 || phase == 5 || total == 0;
        bar.setIndeterminate(reading);
        if (nativeSummary != null && !nativeSummary.isEmpty()) summary.setText(nativeSummary);

        if (phase == 1) {
            heading.setText("Analyzing graphics environment");
            counter.setText("");
            detail.setText("Detecting the active Vulkan device and validating cache identity");
        } else if (phase == 2) {
            heading.setText("Restoring shader modules");
            int percent = total == 0 ? 0 : (int)(100L * done / total);
            counter.setText(total == 0 ? "" : String.format(Locale.ROOT, "%d%%", percent));
            detail.setText(String.format(Locale.ROOT, "%,d / %,d validated SPIR-V modules restored", done, total));
        } else if (phase == 4) {
            heading.setText("Revalidating observed shader variants");
            int percent = total == 0 ? 0 : (int)(100L * done / total);
            counter.setText(total == 0 ? "" : String.format(Locale.ROOT, "%d%%", percent));
            detail.setText(String.format(Locale.ROOT, "%,d / %,d previously observed variants checked", done, total));
        } else if (phase == 3) {
            heading.setText("Preparing graphics pipelines");
            int percent = total == 0 ? 0 : (int)(100L * done / total);
            counter.setText(total == 0 ? "" : String.format(Locale.ROOT, "%d%%", percent));
            detail.setText(String.format(Locale.ROOT, "%,d / %,d real pipeline recipes processed", done, total));
        } else if (phase == 5) {
            heading.setText("Finalizing optimization caches");
            counter.setText("");
            detail.setText("Flushing completed shader and pipeline data");
        } else {
            heading.setText("Preparing graphics environment");
            counter.setText("");
            detail.setText("The active backend is reporting startup work");
        }

        // Stage weights describe the ordered work, while each stage's movement
        // is driven only by its actual completed/total counters.
        if (!reading && total > 0) {
            int start = phase == 2 ? 80 : phase == 4 ? 330 : phase == 3 ? 600 : 900;
            int span = phase == 2 ? 250 : phase == 4 ? 270 : phase == 3 ? 300 : 90;
            bar.setProgress(start + (int)((long)span * done / total));
        }

        analysis.setText(phase == 1 ? "◉  Analyze GPU, driver and runtime identity" :
                "✓  GPU, driver and runtime identity inspected");
        analysis.setTextColor(phase == 1 ? ACCENT : 0xff8dcba9);
        shaders.setText(phase == 2 || phase == 4 ? "◉  Restore and validate known shader variants" :
                phase >= 3 ? "✓  Known shader variants processed" : "◌  Restore and validate known shader variants");
        shaders.setTextColor(phase == 2 || phase == 4 ? ACCENT : phase >= 3 ? 0xff8dcba9 : MUTED);
        pipelines.setText(phase == 3 ? "◉  Compile verified pipeline recipes" :
                phase >= 5 ? "✓  Pipeline preparation completed" : "◌  Compile verified pipeline recipes");
        pipelines.setTextColor(phase == 3 ? ACCENT : phase >= 5 ? 0xff8dcba9 : MUTED);
    }

    void hide() {
        if (root == null) return;
        if (root.getParent() instanceof ViewGroup) ((ViewGroup)root.getParent()).removeView(root);
        root = null; bar = null;
        heading = counter = detail = analysis = shaders = pipelines = summary = cancel = null;
    }
}
