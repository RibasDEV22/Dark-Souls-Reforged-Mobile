#pragma once
#include <windows.h>
#include <filesystem>
#include <map>
#include <string>
namespace dsr {struct RuntimeConfig;}
namespace dsr::desktop {
struct DesktopSettings {
    std::filesystem::path directory, file;
    int sensitivity=100, fps=60;
    bool invert=false, swap=false, fullscreen=false, show_fps=false;
    std::map<std::string,std::string> graphics;
    void Load(const std::filesystem::path& root);
    bool Save() const;
    void Apply(RuntimeConfig& cfg) const;
    bool PickFolder(HWND owner);
    bool Launch();
    void Graphics(HWND owner,bool live);
    void Controls(HWND owner);
};
enum QuickAction { Resume=0, Graphics=1, Controls=2, Fullscreen=3, Saves=4, Logs=5, Fps=6, Exit=7, Lobby=8 };
QuickAction QuickMenu(HWND owner);
void OpenFolder(HWND owner,const std::filesystem::path& path);
class Borderless {
public:
    void Set(HWND window,bool enabled);
private:
    bool active_=false;
    LONG_PTR style_=0;
    WINDOWPLACEMENT placement_{sizeof(WINDOWPLACEMENT)};
};
}
