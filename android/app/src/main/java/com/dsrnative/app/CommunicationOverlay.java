package com.dsrnative.app;

import android.app.Dialog;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.ColorMatrix;
import android.graphics.ColorMatrixColorFilter;
import android.graphics.PixelFormat;
import android.widget.ImageView;
import android.graphics.drawable.ColorDrawable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextUtils;
import android.view.DisplayCutout;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;

import java.util.ArrayList;
import java.util.List;

/** Compact controls in the top-left of the game and a modal chat composer. */
final class CommunicationOverlay {
    private final GameActivity activity;
    private final MultiplayerCommunication chat;
    private LinearLayout dock;
    private ImageView launcher;
    private MicrophoneButton microphone;
    private boolean dockVoice;
    private final Runnable speechTick = new Runnable() {
        @Override public void run() {
            if (microphone == null || !chat.microphoneActive()) return;
            microphone.setSpeaking(chat.microphoneSpeaking());
            microphone.postDelayed(this, 65);
        }
    };
    private final WindowManager.LayoutParams position = new WindowManager.LayoutParams(
            -2, -2, WindowManager.LayoutParams.TYPE_APPLICATION_SUB_PANEL,
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_SPLIT_TOUCH
                    | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN,
            PixelFormat.TRANSLUCENT);
    private Composer composer;
    private boolean resumed, dockBlocked;
    private TextView preview;
    private String previewRoom, previewChannel;
    private final Runnable expirePreview = this::hidePreview;

    CommunicationOverlay(GameActivity activity, MultiplayerCommunication chat) {
        this.activity = activity;
        this.chat = chat;
        position.gravity = Gravity.TOP | Gravity.LEFT;
        position.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        chat.setListener(this::render, this::showPreview);
    }

    void foreground(boolean resumed) {
        this.resumed = resumed;
        if (!resumed && chat.voiceOn()) chat.setVoice(false);
        render();
    }

    void render() {
        if (!chat.available() && composer != null) composer.dialog.dismiss();
        if (composer != null) composer.render();
        if (!resumed || !activity.hasWindowFocus() || TouchControls.sEditing || !chat.available()) {
            hideDock();
            hidePreview();
            dockBlocked = false;
            return;
        }
        if (preview != null && (!previewRoom.equals(chat.roomId()) || !previewChannel.equals(chat.channel())))
            hidePreview();
        if (dockVoice != chat.voiceOn()) {
            hideDock();
            dockBlocked = false;
            dockVoice = chat.voiceOn();
        }
        if (dock == null && !dockBlocked) showDock();
        if (dock == null) return;
        launcher.setAlpha(chat.ready() ? 1f : .7f);
        if (microphone != null) {
            boolean active = chat.microphoneActive();
            microphone.setMicrophoneActive(active);
            microphone.setContentDescription(Strings.t(chat.microphoneMuted() ? "comm_mic_unmute" : "comm_mic_mute"));
            microphone.setEnabled(!chat.microphoneMuted() || chat.ready());
            microphone.removeCallbacks(speechTick);
            if (active) speechTick.run();
            else microphone.setSpeaking(false);
        }
    }

    private void showDock() {
        View decor = activity.getWindow().getDecorView();
        position.token = decor.getWindowToken();
        if (position.token == null) return;
        WindowInsets insets = decor.getRootWindowInsets();
        DisplayCutout cutout = insets == null ? null : insets.getDisplayCutout();
        position.x = dp(12) + (cutout == null ? 0 : cutout.getSafeInsetLeft());
        position.y = dp(10) + (cutout == null ? 0 : cutout.getSafeInsetTop());
        dock = new LinearLayout(activity);
        dock.setGravity(Gravity.CENTER_VERTICAL);
        dock.setPadding(dp(3), dp(3), dp(3), dp(3));
        dock.setBackground(EnhancedDialog.shape(activity, 0xC9181716, 14, 0xFF816039));
        launcher = new ImageView(activity);
        launcher.setImageResource(R.drawable.comm_emblem);
        launcher.setScaleType(ImageView.ScaleType.FIT_CENTER);
        launcher.setContentDescription(Strings.t("comm_chat"));
        launcher.setFocusable(false);
        launcher.setOnClickListener(v -> openChat());
        launcher.setOnLongClickListener(v -> {
            activity.toggleRoomVoice();
            return true;
        });
        dock.addView(launcher, new LinearLayout.LayoutParams(dp(42), dp(42)));
        if (dockVoice) {
            microphone = new MicrophoneButton();
            LinearLayout.LayoutParams micLayout = new LinearLayout.LayoutParams(dp(38), dp(38));
            micLayout.leftMargin = dp(5);
            dock.addView(microphone, micLayout);
        }
        int measure = View.MeasureSpec.makeMeasureSpec(0, View.MeasureSpec.UNSPECIFIED);
        dock.measure(measure, measure);
        position.x = TouchControls.chatDockX(position.x, position.y, dock.getMeasuredWidth(), dock.getMeasuredHeight(), dp(10));
        if (position.x < 0) {
            dock = null;
            launcher = null;
            microphone = null;
            dockBlocked = true;
            return;
        }
        try {
            activity.getWindowManager().addView(dock, position);
        } catch (WindowManager.BadTokenException closing) {
            dock = null;
            launcher = null;
            microphone = null;
        }
    }

    /** Uses the supplied emblem and the same cached Ember ring as the touch HUD. */
    private final class MicrophoneButton extends ImageView {
        private final TouchEmberShader ember = new TouchEmberShader();
        private final ColorMatrixColorFilter onTint = tint(.58f, 1f, .67f);
        private final ColorMatrixColorFilter offTint = tint(1f, .38f, .40f);
        private boolean speaking;
        private Boolean active;

        MicrophoneButton() {
            super(CommunicationOverlay.this.activity);
            setScaleType(ScaleType.FIT_CENTER);
            setImageResource(R.drawable.comm_mic);
            setPadding(dp(5), dp(5), dp(5), dp(5));
            setFocusable(false);
            setOnClickListener(v -> chat.toggleMicrophoneMute());
        }

        private ColorMatrixColorFilter tint(float r, float g, float b) {
            ColorMatrix matrix = new ColorMatrix();
            matrix.setSaturation(0f);
            ColorMatrix color = new ColorMatrix();
            color.setScale(r, g, b, 1f);
            matrix.postConcat(color);
            return new ColorMatrixColorFilter(matrix);
        }

        void setMicrophoneActive(boolean enabled) {
            if (active != null && active == enabled) return;
            active = enabled;
            setColorFilter(enabled ? onTint : offTint);
            if (!enabled) setSpeaking(false);
        }

        void setSpeaking(boolean value) {
            if (speaking == value) return;
            speaking = value;
            invalidate();
        }

        @Override protected void onDraw(Canvas canvas) {
            if (speaking) {
                float radius = Math.min(getWidth(), getHeight()) * .5f;
                ember.speechRing(canvas, getWidth() * .5f, getHeight() * .5f, radius, 255);
            }
            super.onDraw(canvas);
        }
    }

    private void showPreview(MultiplayerCommunication.Message message) {
        if (!resumed || !activity.hasWindowFocus() || composer != null || TouchControls.sEditing || !chat.available())
            return;
        if (preview == null && !attachPreview()) return;
        previewRoom = chat.roomId();
        previewChannel = chat.channel();
        preview.setText(message.author + "  ·  " + message.text);
        preview.removeCallbacks(expirePreview);
        preview.postDelayed(expirePreview, 6500);
    }

    private boolean attachPreview() {
        View decor = activity.getWindow().getDecorView();
        if (decor.getWindowToken() == null || decor.getHeight() <= 0) return false;
        int width = Math.min(dp(232), decor.getWidth() / 4);
        if (width <= 0) return false;
        TextView line = EnhancedDialog.text(activity, "", 13, SettingsMenu.TEXT);
        line.setMaxLines(2);
        line.setEllipsize(TextUtils.TruncateAt.END);
        line.setPadding(dp(8), dp(4), dp(8), dp(4));
        line.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        line.setBackground(EnhancedDialog.shape(activity, 0x88151413, 6, 0));
        line.setShadowLayer(dp(2), 0, dp(1), Color.BLACK);
        int height = line.getPaddingTop() + line.getPaddingBottom() + line.getLineHeight() * 2 + dp(4);
        int top = decor.getHeight() / 4;
        if (dock != null) top = Math.max(top, position.y + dock.getMeasuredHeight() + dp(6));
        int left = position.x > 0 ? position.x : dp(12);
        int y = TouchControls.chatDockY(left, top, width, height, dp(5));
        if (y < 0 || y + height > decor.getHeight() / 2) return false;

        WindowManager.LayoutParams params = new WindowManager.LayoutParams(width, -2,
                WindowManager.LayoutParams.TYPE_APPLICATION_SUB_PANEL,
                WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE | WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                        | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN, PixelFormat.TRANSLUCENT);
        params.token = decor.getWindowToken();
        params.gravity = Gravity.TOP | Gravity.LEFT;
        params.layoutInDisplayCutoutMode = position.layoutInDisplayCutoutMode;
        params.x = left;
        params.y = y;
        try {
            activity.getWindowManager().addView(line, params);
            preview = line;
            return true;
        } catch (WindowManager.BadTokenException closing) {
            return false;
        }
    }

    private void hidePreview() {
        if (preview == null) return;
        preview.removeCallbacks(expirePreview);
        activity.getWindowManager().removeViewImmediate(preview);
        preview = null;
        previewRoom = null;
        previewChannel = null;
    }

    private void hideDock() {
        if (dock == null) return;
        if (microphone != null) microphone.removeCallbacks(speechTick);
        microphone = null;
        activity.getWindowManager().removeViewImmediate(dock);
        dock = null;
        launcher = null;
    }

    void reposition() {
        hidePreview();
        hideDock();
        dockBlocked = false;
        render();
    }

    void close() {
        chat.setListener(null, null);
        hidePreview();
        if (composer != null) composer.dialog.dismiss();
        hideDock();
    }

    void openChat() {
        if (!chat.available() || composer != null || activity.isFinishing()) return;
        hidePreview();
        TouchControls.releaseForMenu();
        composer = new Composer();
        composer.show();
    }

    void openPreferences() {
        LinearLayout items = new LinearLayout(activity);
        items.setOrientation(LinearLayout.VERTICAL);
        addPreference(items, "comm_coop_option", MultiplayerCommunication.COOP_ON_INVASION);
        addPreference(items, "comm_invader_option", MultiplayerCommunication.INVADERS_ONLY);
        addVoiceVolume(items);
        EnhancedDialog dialog = new EnhancedDialog.Builder(activity).setTitle(Strings.t("comm_settings"))
                .setView(items).setPositiveButton(Strings.t("close"), null).create();
        GameActivity.showImmersive(dialog);
    }

    private void addVoiceVolume(LinearLayout parent) {
        TextView label = EnhancedDialog.text(activity, "", 14, SettingsMenu.TEXT);
        TextView detail = EnhancedDialog.text(activity, "", 12, SettingsMenu.DIM);
        SeekBar slider = new SeekBar(activity);
        slider.setMax(200);
        slider.setProgress(chat.voiceVolume());
        slider.setContentDescription(Strings.t("comm_voice_volume"));
        slider.setProgressTintList(android.content.res.ColorStateList.valueOf(SettingsMenu.GOLD));
        slider.setThumbTintList(android.content.res.ColorStateList.valueOf(SettingsMenu.GOLD));
        Runnable renderVolume = () -> {
            int value = chat.voiceVolume();
            label.setText(Strings.t("comm_voice_volume") + "  ·  " + value + "%");
            detail.setText(Strings.t("comm_game_volume_voice", MultiplayerCommunication.duckedGameVolume(value)));
        };
        renderVolume.run();
        parent.addView(label);
        parent.addView(slider, new LinearLayout.LayoutParams(-1, -2));
        parent.addView(detail);
        slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar bar, int value, boolean fromUser) {
                if (!fromUser) return;
                chat.setVoiceVolume(value);
                renderVolume.run();
            }
            @Override public void onStartTrackingTouch(SeekBar bar) {}
            @Override public void onStopTrackingTouch(SeekBar bar) {}
        });
    }

    private void addPreference(LinearLayout parent, String key, int option) {
        TextView button = EnhancedDialog.action(activity, preference(key, option), false);
        LinearLayout.LayoutParams layout = new LinearLayout.LayoutParams(-1, -2);
        layout.bottomMargin = dp(6);
        parent.addView(button, layout);
        button.setOnClickListener(v -> {
            chat.toggleOption(option);
            button.setText(preference(key, option));
        });
    }

    private String preference(String key, int option) {
        return Strings.t(key) + "  ·  " + Strings.t(chat.option(option) ? "comm_on" : "comm_off");
    }

    private void renderVoice(TextView button, boolean compact) {
        boolean on = chat.voiceOn();
        button.setText(Strings.t(on ? (compact ? "comm_voice_active" : "comm_voice_leave")
                : (compact ? "comm_voice" : "comm_voice_join")));
        button.setContentDescription(Strings.t(on ? "comm_voice_leave" : "comm_voice_join"));
        button.setTextColor(on ? 0xFFB3CC87 : SettingsMenu.TEXT);
        button.setCompoundDrawableTintList(button.getTextColors());
        setEnabled(button, on || chat.ready());
    }

    private static void setEnabled(View view, boolean enabled) {
        if (view.isEnabled() != enabled) {
            view.setEnabled(enabled);
            view.setAlpha(enabled ? 1f : .55f);
        }
    }

    private int dp(float value) { return EnhancedDialog.dp(activity, value); }

    private final class Composer {
        final Dialog dialog = new Dialog(activity);
        final TextView title, status, voice, send, textTab, voiceTab, voiceInfo;
        final LinearLayout textBody, voicePanel;
        boolean showingVoice;
        final ScrollView transcript, voiceScroll;
        final LinearLayout rows;
        final EditText draft;
        String displayedChannel;
        List<MultiplayerCommunication.Message> displayedMessages = new ArrayList<>();

        Composer() {
            dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
            LinearLayout panel = new LinearLayout(activity);
            panel.setOrientation(LinearLayout.VERTICAL);
            panel.setPadding(dp(14), dp(12), dp(14), dp(12));
            panel.setBackground(EnhancedDialog.shape(activity, 0xF5151417, 16, 0xFF9D7846));
            panel.setFocusableInTouchMode(true);
            LinearLayout header = new LinearLayout(activity);
            header.setGravity(Gravity.CENTER_VERTICAL);
            panel.addView(header);
            title = EnhancedDialog.text(activity, "", 17, SettingsMenu.GOLD);
            header.addView(title, new LinearLayout.LayoutParams(0, -2, 1));
            voice = EnhancedDialog.action(activity, "", false);
            MenuIcons.apply(voice, "mic");
            voice.setOnClickListener(v -> activity.toggleRoomVoice());
            header.addView(voice);
            TextView close = EnhancedDialog.action(activity, Strings.t("close"), false);
            MenuIcons.apply(close,"close");
            close.setOnClickListener(v -> dialog.dismiss());
            LinearLayout.LayoutParams closeLayout = new LinearLayout.LayoutParams(-2, -2);
            closeLayout.leftMargin = dp(6);
            header.addView(close, closeLayout);

            status = EnhancedDialog.text(activity, "", 12, SettingsMenu.DIM);
            status.setPadding(0, dp(6), 0, dp(10));
            panel.addView(status);

            LinearLayout tabs = new LinearLayout(activity);
            tabs.setPadding(dp(3), dp(3), dp(3), dp(3));
            tabs.setBackground(EnhancedDialog.shape(activity, 0xFF252326, 10, 0xFF51483F));
            panel.addView(tabs, new LinearLayout.LayoutParams(-1, -2));
            textTab = EnhancedDialog.action(activity, Strings.t("comm_chat"), false);
            voiceTab = EnhancedDialog.action(activity, Strings.t("comm_voice"), false);
            textTab.setOnClickListener(v -> showMode(false));
            voiceTab.setOnClickListener(v -> showMode(true));
            tabs.addView(textTab, new LinearLayout.LayoutParams(0, dp(38), 1));
            tabs.addView(voiceTab, new LinearLayout.LayoutParams(0, dp(38), 1));

            textBody = new LinearLayout(activity);
            textBody.setOrientation(LinearLayout.VERTICAL);
            panel.addView(textBody, new LinearLayout.LayoutParams(-1, 0, 1));
            transcript = new ScrollView(activity);
            transcript.setFillViewport(true);
            rows = new LinearLayout(activity);
            rows.setOrientation(LinearLayout.VERTICAL);
            transcript.addView(rows);
            LinearLayout.LayoutParams scrollLayout = new LinearLayout.LayoutParams(-1, 0, 1);
            scrollLayout.topMargin = dp(6);
            textBody.addView(transcript, scrollLayout);

            LinearLayout compose = new LinearLayout(activity);
            compose.setGravity(Gravity.CENTER_VERTICAL);
            compose.setPadding(0, dp(8), 0, 0);
            textBody.addView(compose);
            draft = new EditText(activity);
            draft.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES);
            draft.setSingleLine(true);
            draft.setImeOptions(EditorInfo.IME_ACTION_SEND | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
            draft.setFilters(new InputFilter[]{new InputFilter.LengthFilter(MultiplayerCommunication.MAX_TEXT)});
            draft.setHint(Strings.t("comm_placeholder"));
            draft.setTextSize(14);
            EnhancedDialog.styleField(draft);
            compose.addView(draft, new LinearLayout.LayoutParams(0, -2, 1));
            send = EnhancedDialog.action(activity, Strings.t("comm_send"), true);
            MenuIcons.apply(send,"send");
            send.setOnClickListener(v -> send());
            LinearLayout.LayoutParams sendLayout = new LinearLayout.LayoutParams(-2, -2);
            sendLayout.leftMargin = dp(6);
            compose.addView(send, sendLayout);
            draft.setOnEditorActionListener((v, action, event) -> {
                if (action != EditorInfo.IME_ACTION_SEND) return false;
                if (send.isEnabled()) send();
                return true;
            });

            voicePanel = new LinearLayout(activity);
            voicePanel.setOrientation(LinearLayout.VERTICAL);
            voicePanel.setPadding(dp(8), dp(18), dp(8), dp(8));
            voiceScroll = new ScrollView(activity);
            voiceScroll.setFillViewport(false);
            voiceScroll.addView(voicePanel);
            panel.addView(voiceScroll, new LinearLayout.LayoutParams(-1, 0, 1));
            voiceInfo = EnhancedDialog.text(activity, "", 14, SettingsMenu.TEXT);
            voiceInfo.setPadding(dp(6), dp(6), dp(6), dp(14));
            voicePanel.addView(voiceInfo);
            TextView voiceAction = EnhancedDialog.action(activity, Strings.t("comm_voice"), true);
            MenuIcons.apply(voiceAction, "mic");
            voiceAction.setOnClickListener(v -> activity.toggleRoomVoice());
            voicePanel.addView(voiceAction, new LinearLayout.LayoutParams(-1, dp(44)));
            addVoiceVolume(voicePanel);
            TextView settings = EnhancedDialog.action(activity, Strings.t("comm_settings"), false);
            MenuIcons.apply(settings, "settings");
            settings.setOnClickListener(v -> openPreferences());
            LinearLayout.LayoutParams settingsLayout = new LinearLayout.LayoutParams(-1, dp(42));
            settingsLayout.topMargin = dp(10);
            voicePanel.addView(settings, settingsLayout);
            showMode(false);

            dialog.setContentView(panel);
            dialog.setCanceledOnTouchOutside(true);
            dialog.setOnDismissListener(d -> {
                if (composer == this) composer = null;
            });
            dialog.setOnKeyListener((d, key, event) -> {
                if (key == KeyEvent.KEYCODE_BUTTON_A || key == KeyEvent.KEYCODE_ESCAPE
                        || key == KeyEvent.KEYCODE_BACK) {
                    if (event.getAction() == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0) dialog.dismiss();
                    return true;
                }
                if (key != KeyEvent.KEYCODE_BUTTON_B) return false;
                if (event.getAction() == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0) {
                    View focused = dialog.getCurrentFocus();
                    if (focused == draft) activity.getSystemService(InputMethodManager.class)
                            .showSoftInput(draft, InputMethodManager.SHOW_IMPLICIT);
                    else if (focused != null) focused.performClick();
                }
                return true;
            });
            panel.requestFocus();
            Window window = dialog.getWindow();
            window.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
            window.clearFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
            window.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE
                    | WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_HIDDEN);
            window.setGravity(Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        }

        void showMode(boolean voiceMode) {
            showingVoice = voiceMode;
            textBody.setVisibility(voiceMode ? View.GONE : View.VISIBLE);
            voiceScroll.setVisibility(voiceMode ? View.VISIBLE : View.GONE);
            textTab.setTextColor(voiceMode ? SettingsMenu.DIM : SettingsMenu.GOLD);
            voiceTab.setTextColor(voiceMode ? SettingsMenu.GOLD : SettingsMenu.DIM);
            textTab.setAlpha(voiceMode ? .70f : 1f);
            voiceTab.setAlpha(voiceMode ? 1f : .70f);
        }

        void show() {
            render();
            GameActivity.showImmersive(dialog);
            android.util.DisplayMetrics screen = activity.getResources().getDisplayMetrics();
            dialog.getWindow().setLayout(Math.min(screen.widthPixels - dp(24), dp(480)),
                    Math.min((int) (screen.heightPixels * .82f), dp(318)));
        }

        void render() {
            if (!chat.available()) return;
            String channel = chat.channel();
            boolean channelChanged = !channel.equals(displayedChannel);
            if (channelChanged) {
                draft.setText("");
                displayedChannel = channel;
                title.setText(Strings.t("comm_channel_" + channel));
            }
            int count = chat.connected();
            boolean ready = chat.ready();
            String notice = chat.notice();
            status.setText(notice != null ? Strings.t(notice)
                    : !ready ? Strings.t("comm_reconnecting")
                    : count > 0 ? Strings.t("comm_connected", count)
                    : Strings.t(chat.contacts() == 0 ? "comm_alone"
                            : chat.connecting() ? "comm_connecting" : "comm_link_failed"));
            setEnabled(send, ready && count > 0);
            renderVoice(voice, false);
            voiceInfo.setText(Strings.t(chat.voiceOn() ? "comm_voice_active" : "comm_voice_join")
                    + "  ·  " + Strings.t("comm_connected", count));

            List<MultiplayerCommunication.Message> messages = new ArrayList<>();
            for (MultiplayerCommunication.Message message : chat.messages()) messages.add(message);
            if (!channelChanged && displayedMessages.equals(messages)) return;
            boolean atBottom = channelChanged || !transcript.canScrollVertically(1);
            int retainedFrom = channelChanged || messages.isEmpty() ? -1 : displayedMessages.indexOf(messages.get(0));
            int retainedCount = 0;
            if (retainedFrom < 0) rows.removeAllViews();
            else {
                rows.removeViews(0, retainedFrom);
                retainedCount = displayedMessages.size() - retainedFrom;
            }
            displayedMessages = messages;
            for (int i = retainedCount; i < messages.size(); i++) {
                MultiplayerCommunication.Message message = messages.get(i);
                boolean mine = message.author.equals(Strings.t("comm_you"));
                LinearLayout outer = new LinearLayout(activity);
                outer.setGravity(mine ? Gravity.RIGHT : Gravity.LEFT);
                LinearLayout.LayoutParams outerParams = new LinearLayout.LayoutParams(-1, -2);
                outerParams.bottomMargin = dp(7);
                rows.addView(outer, outerParams);
                LinearLayout bubble = new LinearLayout(activity);
                bubble.setOrientation(LinearLayout.VERTICAL);
                bubble.setPadding(dp(12), dp(7), dp(12), dp(9));
                bubble.setBackground(EnhancedDialog.shape(activity,
                        mine ? 0xEF403422 : 0xEE28272A, 10,
                        mine ? 0xFF99794B : 0xFF555057));
                outer.addView(bubble, new LinearLayout.LayoutParams(-2, -2));
                TextView author = EnhancedDialog.text(activity, message.author, 11,
                        mine ? SettingsMenu.GOLD : 0xFFB6A797);
                bubble.addView(author);
                TextView body = EnhancedDialog.text(activity, message.text, 14, SettingsMenu.TEXT);
                body.setMaxWidth(dp(355));
                body.setPadding(0, dp(3), 0, 0);
                body.setTextIsSelectable(false);
                bubble.addView(body);
            }
            if (atBottom) transcript.post(() -> transcript.scrollTo(0, rows.getHeight()));
        }

        void send() {
            String input = draft.getText().toString();
            if (input.trim().isEmpty()) return;
            chat.sendText(input, delivered -> {
                if (composer != this) return;
                if (delivered && input.contentEquals(draft.getText())) draft.setText("");
                if (!delivered) status.setText(Strings.t("comm_send_failed"));
            });
        }
    }
}
