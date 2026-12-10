package com.dsrnative.app;

import java.util.HashSet;
import java.util.Set;

public final class AchievementDefinitionsTest {
    private static void check(boolean ok) { if (!ok) throw new AssertionError(); }

    public static void main(String[] args) {
        Set<String> names = new HashSet<>();
        for (int id = 0; id < AchievementDefinitions.COUNT; id++) {
            String name = AchievementDefinitions.name(id);
            String description = AchievementDefinitions.description(id);
            check(name != null && !name.trim().isEmpty() && names.add(name));
            check(description != null && !description.trim().isEmpty());
        }
        check(AchievementDefinitions.COUNT == 41);
        check(AchievementDefinitions.name(-1) == null);
        check(AchievementDefinitions.name(41) == null);
        check(AchievementDefinitions.description(41) == null);
        check(AchievementDefinitions.description(0).contains("todos os feitos"));
        check(AchievementDefinitions.description(16).contains("+15"));
        check(AchievementDefinitions.description(25).contains("+5"));
        check(AchievementDefinitions.description(26).contains("fogueira"));
        check(AchievementDefinitions.description(40).contains("Priscilla"));
        System.out.println("AchievementDefinitions checks passed");
    }
}
