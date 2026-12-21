#include "platform/android/storage_layout.h"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace fs = std::filesystem;
namespace storage = dsr::android_storage;
static void write(const fs::path& path, const std::string& value) {
    fs::create_directories(path.parent_path());
    std::ofstream(path) << value;
}
static std::string read(const fs::path& path) {
    std::ifstream file(path);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
int main() {
    char temporary[] = "/tmp/reforged-layout-XXXXXX";
    const char* name = mkdtemp(temporary);
    assert(name);
    const fs::path root(name), first = root/"Download/DSRNative", second = root/"Download/Reforged",
        destination = root/"Games/Reforged";
    // Old folder names and unknown files are moved; the old root disappears.
    write(first/"game/exefs/main", "game");
    write(first/"save/character", "primary save");
    write(first/"settings.txt", "settings");
    write(first/"drivers/custom.zip", "driver");
    write(first/"unknown.bin", "unknown");
    assert(storage::MigrateRoot(first.string(), destination.string(), "legacy-native"));
    assert(!fs::exists(first));
    assert(read(destination/"GameData/exefs/main") == "game");
    assert(read(destination/"Saves/character") == "primary save");
    assert(read(destination/"GraphicsDrivers/custom.zip") == "driver");
    assert(read(destination/"unknown.bin") == "unknown");

    // A second installation must not overwrite the primary save, executable or settings.
    write(second/"save/character", "secondary save");
    write(second/"game/exefs/main", "secondary game");
    write(second/"settings.txt", "secondary settings");
    write(second/"skins/custom/a.png", "skin");
    assert(storage::MigrateRoot(second.string(), destination.string(), "legacy-reforged"));
    assert(!fs::exists(second));
    assert(read(destination/"Saves/character") == "primary save");
    assert(read(destination/"Recovery/legacy-reforged-save/character") == "secondary save");
    assert(read(destination/"Recovery/legacy-reforged-game/exefs/main") == "secondary game");
    assert(read(destination/"Recovery/legacy-reforged-settings.txt") == "secondary settings");
    assert(read(destination/"ControlSkins/custom/a.png") == "skin");

    // In-place conversion and a safe empty-placeholder replacement.
    fs::create_directories(destination/"RuntimeCache");
    write(destination/"cache/pipeline", "cache");
    write(destination/"logs/run.txt", "log");
    assert(storage::Normalize(destination.string()));
    assert(!fs::exists(destination/"cache"));
    assert(read(destination/"RuntimeCache/pipeline") == "cache");
    assert(read(destination/"Diagnostics/run.txt") == "log");
    assert(storage::Normalize(destination.string()));
    assert(storage::MigrateRoot(first.string(), destination.string(), "legacy-native"));

    // A blocked recovery folder leaves the source file intact and allows a retry.
    const fs::path blocked = root/"blocked", old = root/"old";
    write(blocked/"settings.txt", "existing");
    write(blocked/"Recovery", "not a directory");
    write(old/"settings.txt", "original");
    assert(!storage::MigrateRoot(old.string(), blocked.string(), "old"));
    assert(read(old/"settings.txt") == "original");
    assert(read(blocked/"settings.txt") == "existing");
    fs::remove(blocked/"Recovery");
    assert(storage::MigrateRoot(old.string(), blocked.string(), "old"));
    assert(read(blocked/"Recovery/old-settings.txt") == "original");
    assert(!fs::exists(old));

    assert(storage::RemapPath((first/"game/exefs").string(), destination.string(), {first.string()}) ==
           (destination/"GameData/exefs").string());
    assert(storage::RemapPath((root/"custom").string(), destination.string(), {first.string()}) ==
           (root/"custom").string());
    fs::remove_all(root);
    std::cout << "Android storage layout migration scenarios passed\n";
}
