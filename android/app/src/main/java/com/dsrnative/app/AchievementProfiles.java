package com.dsrnative.app;

import android.content.Context;
import android.content.SharedPreferences;
import org.json.JSONException;
import org.json.JSONObject;

/** Per-ID presentation data for the local achievement Studio.
 * Source discovery stays in AchievementCatalog; these overrides never award or unlock anything.
 */
final class AchievementProfiles {
    private static final String PREFS = "reforged_achievement_profiles_v1";
    private static final int[] COLORS = {
        0xffe9a15f, 0xffe8ce8a, 0xff80bcf4, 0xffad89df,
        0xffb2dce7, 0xffc1c5c9, 0xffa7be87, 0xffd4c5ff
    };
    private final SharedPreferences prefs;

    AchievementProfiles(Context context) {
        prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    private static String key(int id) { return "achievement_" + id; }

    boolean hasCustomization(int id) { return id >= 0 && prefs.contains(key(id)); }

    AchievementBanner.Spec load(int id, String originalName, String originalDescription) {
        AchievementBanner.Spec spec = new AchievementBanner.Spec();
        if (id < 0) return spec;
        // A distinct, stable default visual for each ID, even before it is customized.
        AchievementBanner.Fx[] effects = AchievementBanner.Fx.values();
        AchievementBanner.Glyph[] glyphs = AchievementBanner.Glyph.values();
        int index = Math.floorMod(id, effects.length);
        spec.fx = effects[index];
        spec.fxLabel = spec.fx.name();
        spec.color = COLORS[index];
        spec.icon = glyphs[Math.floorMod(id, glyphs.length)];
        spec.seal = glyphs[Math.floorMod(id / glyphs.length + 8, glyphs.length)];
        spec.tier = AchievementBanner.Tier.values()[Math.floorMod(id / effects.length, AchievementBanner.Tier.values().length)];
        String authoredName = AchievementDefinitions.name(id);
        String authoredDescription = AchievementDefinitions.description(id);
        spec.title = authoredName != null ? authoredName :
            originalName == null || originalName.isEmpty() ? "Achievement #" + id : originalName;
        spec.description = authoredDescription != null ? authoredDescription :
            originalDescription == null ? "" : originalDescription;

        String raw = prefs.getString(key(id), null);
        if (raw == null) return spec.normalized();
        try {
            JSONObject j = new JSONObject(raw);
            if (j.optInt("version", 0) != 1) return spec.normalized();
            spec.heading = j.optString("heading", spec.heading);
            spec.title = j.optString("title", spec.title);
            spec.description = j.optString("description", spec.description);
            spec.fxLabel = j.optString("fxLabel", spec.fxLabel);
            spec.fx = enumValue(AchievementBanner.Fx.class, j.optString("fx"), spec.fx);
            spec.icon = enumValue(AchievementBanner.Glyph.class, j.optString("icon"), spec.icon);
            spec.seal = enumValue(AchievementBanner.Glyph.class, j.optString("seal"), spec.seal);
            spec.tier = enumValue(AchievementBanner.Tier.class, j.optString("tier"), spec.tier);
            spec.anchor = enumValue(AchievementBanner.Anchor.class, j.optString("anchor"), spec.anchor);
            spec.motion = enumValue(AchievementBanner.Motion.class, j.optString("motion"), spec.motion);
            spec.color = j.optInt("color", spec.color);
            spec.particles = j.optInt("particles", spec.particles);
            spec.hold = (float) j.optDouble("hold", spec.hold);
            spec.tail = (float) j.optDouble("tail", spec.tail);
            spec.intensity = (float) j.optDouble("intensity", spec.intensity);
            spec.scale = (float) j.optDouble("scale", spec.scale);
            spec.opacity = (float) j.optDouble("opacity", spec.opacity);
            spec.speed = (float) j.optDouble("speed", spec.speed);
            spec.iconScale = (float) j.optDouble("iconScale", spec.iconScale);
            spec.border = j.optBoolean("border", spec.border);
            spec.ornament = j.optBoolean("ornament", spec.ornament);
            spec.showIcon = j.optBoolean("showIcon", spec.showIcon);
            spec.showSeal = j.optBoolean("showSeal", spec.showSeal);
            spec.showFxLabel = j.optBoolean("showFxLabel", spec.showFxLabel);
        } catch (JSONException | ClassCastException ignored) {
            // A damaged or older local record must not break the Studio.
        }
        return spec.normalized();
    }

    void save(int id, AchievementBanner.Spec input) {
        if (id < 0 || input == null) return;
        AchievementBanner.Spec s = input.normalized();
        JSONObject j = new JSONObject();
        try {
            j.put("version", 1);
            j.put("heading", s.heading);
            j.put("title", s.title);
            j.put("description", s.description);
            j.put("fxLabel", s.fxLabel);
            j.put("fx", s.fx.name());
            j.put("icon", s.icon.name());
            j.put("seal", s.seal.name());
            j.put("tier", s.tier.name());
            j.put("anchor", s.anchor.name());
            j.put("motion", s.motion.name());
            j.put("color", s.color);
            j.put("particles", s.particles);
            j.put("hold", s.hold);
            j.put("tail", s.tail);
            j.put("intensity", s.intensity);
            j.put("scale", s.scale);
            j.put("opacity", s.opacity);
            j.put("speed", s.speed);
            j.put("iconScale", s.iconScale);
            j.put("border", s.border);
            j.put("ornament", s.ornament);
            j.put("showIcon", s.showIcon);
            j.put("showSeal", s.showSeal);
            j.put("showFxLabel", s.showFxLabel);
        } catch (JSONException error) {
            throw new IllegalStateException("Unable to serialize achievement visual", error);
        }
        prefs.edit().putString(key(id), j.toString()).apply();
    }

    void reset(int id) {
        if (id >= 0) prefs.edit().remove(key(id)).apply();
    }

    private static <T extends Enum<T>> T enumValue(Class<T> type, String value, T fallback) {
        try { return Enum.valueOf(type, value); }
        catch (IllegalArgumentException | NullPointerException ignored) { return fallback; }
    }
}
