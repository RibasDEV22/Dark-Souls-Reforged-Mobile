#pragma once
#include <windows.h>
#include <array>
#include "hle/input.h"
namespace dsr::desktop {
class DesktopInput {
public:
    bool Attach(HWND window);
    void Detach();
    void OnRawInput(HRAWINPUT handle);
    void OnKey(WPARAM key, bool down);
    void SetSuspended(bool suspended);
    void SetCaptureEnabled(bool enabled);
    void SetOptions(float sensitivity,bool invert,bool swap);
    bool CaptureEnabled() const {return capture_enabled_;}
    dsr::input::PadState Poll();
    void Publish() { dsr::input::SetPad(Poll()); }
private:
    void ReleaseCapture();
    void RefreshCapture(bool menu);
    void HandleMouseMotion(LONG x,LONG y);
    void PollCursorFallback();
    void Clear();
    bool Held(int key) const;
    HWND window_=nullptr;
    bool registered_=false, captured_=false, suspended_=false, capture_enabled_=true, foreground_=false;
    bool invert_=false, swap_=false, mouse_mode_=true, direct_=false, wait_release_=false;
    float sensitivity_=1.f, dx_=0, dy_=0;
    ULONGLONG last_mouse_=0;
    std::array<ULONGLONG,256> until_{};
};
}
