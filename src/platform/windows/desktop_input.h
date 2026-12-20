#pragma once
#include <windows.h>
#include "hle/input.h"

namespace dsr::desktop {
class DesktopInput {
public:
    bool Attach(HWND window);
    void Detach();
    void OnRawInput(HRAWINPUT handle);
    dsr::input::PadState Poll();
    void Publish() { dsr::input::SetPad(Poll()); }
private:
    HWND window_ = nullptr;
    LONG dx_ = 0, dy_ = 0;
};
} // namespace dsr::desktop
