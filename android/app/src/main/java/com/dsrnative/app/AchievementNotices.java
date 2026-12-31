package com.dsrnative.app;

import android.os.Handler;
import android.os.Looper;

/** Displays only achievement IDs emitted by the verified native game request hook. */
final class AchievementNotices {
    private final GameActivity activity;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final AchievementBanner banner;
    private boolean active;

    AchievementNotices(GameActivity activity) {
        this.activity = activity;
        this.banner = new AchievementBanner(activity);
    }

    private final Runnable poll = new Runnable() {
        @Override public void run() {
            if (!active) return;
            if (activity.hasWindowFocus()) {
                try {
                    int[] ids = SettingsMenu.nativeAchievementTriggers();
                    if (ids != null) for (int id : ids) banner.enqueueRuntime(id);
                } catch (UnsatisfiedLinkError ignored) {
                    // SettingsMenu JNI is registered after the game starts.
                }
            }
            if (active) ui.postDelayed(this, 250);
        }
    };

    void start() {
        if (active) return;
        active = true;
        ui.post(poll);
    }

    void stop() {
        active = false;
        ui.removeCallbacks(poll);
        banner.clearPlayback();
    }

    void close() {
        stop();
        banner.clear();
    }
}
