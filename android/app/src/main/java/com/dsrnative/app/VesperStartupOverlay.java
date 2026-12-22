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

/** Actual native cache progress; no artificial timer or simulated shader count. UI thread only. */
final class VesperStartupOverlay {
    private static final int BG = 0xff101016, PANEL = 0xff171720;
    private static final int TEXT = 0xffeeeaf6, MUTED = 0xffaaa3bb, ACCENT = 0xffb19af1;
    private final GameActivity activity;
    private FrameLayout root;
    private ProgressBar bar;
    private TextView heading, counter, detail, scan, warmup, pipelines;
    VesperStartupOverlay(GameActivity activity) { this.activity = activity; }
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
        TextView title = text("VESPER", 34, TEXT, true);
        title.setLetterSpacing(.16f); row(card, title, 4);
        row(card, text("Shader Engine  •  Vulkan", 13, MUTED, false), 0);
        LinearLayout header = new LinearLayout(activity); header.setGravity(Gravity.CENTER_VERTICAL);
        heading = text("Reading shader cache", 15, TEXT, true);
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
        scan = text("◌  Validate saved shader variants", 13, MUTED, false); row(card, scan, 12);
        warmup = text("◌  Prepare Vulkan shader modules", 13, MUTED, false); row(card, warmup, 8);
        pipelines = text("◌  Compile known graphics pipelines", 13, MUTED, false); row(card, pipelines, 8);
        activity.addContentView(root, new ViewGroup.LayoutParams(-1, -1));
        root.bringToFront();
    }
    void update(long packed) {
        int phase = (int)(packed >>> 48);
        if (phase == 0) { hide(); return; }
        show();
        if (root == null) return;
        int total = (int)((packed >>> 24) & 0xffffffL);
        int done = Math.min(total, (int)(packed & 0xffffffL));
        boolean reading = phase == 1 || phase == 5 || total == 0;
        bar.setIndeterminate(reading);
        boolean repair = phase == 4;
        boolean compiling = phase == 3;
        boolean finalizing = phase == 5;
        if (reading) {
            heading.setText(finalizing ? "Finalizing Vesper cache" : "Validating shader cache");
            counter.setText("");
            detail.setText(finalizing ? "Saving prepared shader and pipeline data" : "Checking known shader variants");
        } else {
            int percent = (int)(100L * done / total);
            heading.setText(compiling ? "Compiling graphics pipelines" : repair
                    ? "Verifying & optimizing shaders" : "Preparing Vulkan modules");
            counter.setText(String.format(Locale.ROOT, "%d%%", percent));
            bar.setProgress((int)(1000L * done / total));
            detail.setText(String.format(Locale.ROOT, compiling ? "%,d / %,d pipeline recipes processed"
                    : repair ? "%,d / %,d known variants verified" : "%,d / %,d cached modules processed", done, total));
        }
        scan.setText(phase == 1 ? "◉  Validate saved shader variants" : "✓  Cache validation completed");
        scan.setTextColor(phase == 1 ? ACCENT : 0xff8dcba9);
        warmup.setText(compiling || finalizing ? "✓  Shader verification completed" :
                phase == 1 ? "◌  Verify and optimize shader modules" : "◉  Verify and optimize shader modules");
        warmup.setTextColor(compiling || finalizing ? 0xff8dcba9 : phase == 1 ? MUTED : ACCENT);
        pipelines.setText(finalizing ? "✓  Pipeline preparation completed" : compiling
                ? "◉  Compile known graphics pipelines" : "◌  Compile known graphics pipelines");
        pipelines.setTextColor(finalizing ? 0xff8dcba9 : compiling ? ACCENT : MUTED);
    }
    void hide() {
        if (root == null) return;
        if (root.getParent() instanceof ViewGroup) ((ViewGroup)root.getParent()).removeView(root);
        root = null; bar = null; heading = counter = detail = scan = warmup = pipelines = null;
    }
}
