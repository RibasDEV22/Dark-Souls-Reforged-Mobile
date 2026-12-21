#pragma once

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

// Shared Android storage layout. Rename only: never erase or overwrite a nonempty
// installation. Conflicting entries are moved whole into Recovery for manual review.
namespace dsr::android_storage {
inline constexpr const char* kRoot = "/storage/emulated/0/Games/Reforged";
inline constexpr const char* kLegacyNative = "/storage/emulated/0/Download/DSRNative";
inline constexpr const char* kLegacyReforged = "/storage/emulated/0/Download/Reforged";
struct FolderName { const char* old_name; const char* new_name; };
inline constexpr FolderName kFolders[] = {
    {"game", "GameData"}, {"save", "Saves"}, {"cache", "RuntimeCache"},
    {"drivers", "GraphicsDrivers"}, {"logs", "Diagnostics"}, {"skins", "ControlSkins"},
    {"item_resources", "ItemResources"}, {"cheats", "Patches"}, {"keys", "KeyFiles"}
};

inline std::string CanonicalName(const std::string& name) {
    for (const auto& folder : kFolders)
        if (name == folder.old_name) return folder.new_name;
    return name;
}
inline bool Exists(const std::string& p) {
    struct stat st{};
    return lstat(p.c_str(), &st) == 0;
}
inline bool IsDirectory(const std::string& p) {
    struct stat st{};
    return lstat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
inline bool EnsureDirectory(const std::string& p) {
    if (p.empty()) return false;
    if (IsDirectory(p)) return true;
    if (Exists(p)) return false;
    const auto slash = p.find_last_of('/');
    if (slash != std::string::npos && slash > 0 && !EnsureDirectory(p.substr(0, slash))) return false;
    return mkdir(p.c_str(), 0775) == 0 || IsDirectory(p);
}
inline bool Entries(const std::string& path, std::vector<std::string>& names) {
    DIR* dir = opendir(path.c_str());
    if (!dir) return false;
    bool ok = true;
    for (;;) {
        errno = 0;
        dirent* entry = readdir(dir);
        if (!entry) { ok = errno == 0; break; }
        const std::string name = entry->d_name;
        if (name != "." && name != "..") names.push_back(name);
    }
    closedir(dir);
    std::sort(names.begin(), names.end());
    return ok;
}
inline bool MoveEntry(const std::string& source, const std::string& target,
                      const std::string& recovery, const std::string& label) {
    if (source == target) return true;
    if (!Exists(source)) return errno == ENOENT;
    // Empty placeholders can be removed safely; never merge nonempty game/save trees.
    if (IsDirectory(source) && rmdir(source.c_str()) == 0) return true;
    if (IsDirectory(target)) rmdir(target.c_str());
    if (!Exists(target)) {
        if (errno != ENOENT) return false;
        return rename(source.c_str(), target.c_str()) == 0;
    }
    if (!EnsureDirectory(recovery)) return false;
    for (unsigned i = 0; i < 10000; ++i) {
        const std::string backup = recovery + "/" + label + (i ? "-" + std::to_string(i) : "");
        if (!Exists(backup)) {
            if (errno != ENOENT) return false;
            return rename(source.c_str(), backup.c_str()) == 0;
        }
    }
    return false;
}
inline bool Normalize(const std::string& root) {
    if (!IsDirectory(root)) return false;
    for (const auto& folder : kFolders)
        if (!MoveEntry(root + "/" + folder.old_name, root + "/" + folder.new_name,
                       root + "/Recovery", std::string("previous-") + folder.old_name)) return false;
    return true;
}

inline bool MigrateRoot(const std::string& source, const std::string& target, const std::string& label) {
    if (!Exists(source)) return errno == ENOENT;
    if (!IsDirectory(source) || !EnsureDirectory(target)) return false;
    std::vector<std::string> names;
    if (!Entries(source, names)) return false;
    for (const auto& name : names) {
        if (!MoveEntry(source + "/" + name, target + "/" + CanonicalName(name),
                       target + "/Recovery", label + "-" + name)) return false;
    }
    return rmdir(source.c_str()) == 0;
}

// Translate an old absolute path to its canonical counterpart after migration.
// Paths outside these storage roots (including manually chosen folders) stay unchanged.
inline std::string RemapPath(const std::string& path, const std::string& target,
                             const std::vector<std::string>& old_roots) {
    for (const auto& root : old_roots) {
        if (root.empty()) continue;
        if (path == root) return target;
        if (path.rfind(root + "/", 0) != 0) continue;
        const std::string rest = path.substr(root.size() + 1);
        const auto slash = rest.find('/');
        return target + "/" + CanonicalName(rest.substr(0, slash)) +
               (slash == std::string::npos ? "" : rest.substr(slash));
    }
    return path;
}
} // namespace dsr::android_storage
