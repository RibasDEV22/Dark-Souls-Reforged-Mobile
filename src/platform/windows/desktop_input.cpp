#include "platform/windows/desktop_input.h"
#include <xinput.h>
#include <algorithm>
#include <cmath>

namespace dsr::desktop {
namespace {
bool Key(int v) { return (GetAsyncKeyState(v) & 0x8000) != 0; }
using GetState = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
GetState InputAPI() {
    static GetState fn = []() -> GetState {
        HMODULE dll = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!dll) dll = LoadLibraryExW(L"xinput9_1_0.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return dll ? reinterpret_cast<GetState>(GetProcAddress(dll, "XInputGetState")) : nullptr;
    }();
    return fn;
}
void Stick(int32_t x, int32_t y, int dead, int32_t& outx, int32_t& outy) {
    const double n = std::hypot(double(x), double(y));
    if (n <= dead) { outx = outy = 0; return; }
    double f = std::clamp((n - dead) / (32767.0 - dead), 0.0, 1.0) * 32767.0 / n;
    outx = int32_t(x * f); outy = int32_t(y * f);
}
}
bool DesktopInput::Attach(HWND window) {
    if (!window || !IsWindow(window)) return false;
    RAWINPUTDEVICE device{0x01, 0x02, 0, window};
    if (!RegisterRawInputDevices(&device, 1, sizeof(device))) return false;
    window_ = window;
    return true;
}
void DesktopInput::Detach() {
    RAWINPUTDEVICE device{0x01, 0x02, RIDEV_REMOVE, nullptr};
    RegisterRawInputDevices(&device, 1, sizeof(device));
    window_ = nullptr;
    dx_ = dy_ = 0;
    dsr::input::SetPad({});
}
void DesktopInput::OnRawInput(HRAWINPUT handle) {
    if (!window_ || GetForegroundWindow() != window_) return;
    RAWINPUT input{};
    UINT bytes = sizeof(input);
    if (GetRawInputData(handle, RID_INPUT, &input, &bytes, sizeof(RAWINPUTHEADER)) == UINT(-1) ||
        input.header.dwType != RIM_TYPEMOUSE || (input.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) return;
    dx_ = LONG(std::clamp<int64_t>(int64_t(dx_) + input.data.mouse.lLastX, -4096, 4096));
    dy_ = LONG(std::clamp<int64_t>(int64_t(dy_) + input.data.mouse.lLastY, -4096, 4096));
}
dsr::input::PadState DesktopInput::Poll() {
    using namespace dsr::input;
    PadState out;
    if (!window_ || GetForegroundWindow() != window_ || IsIconic(window_)) { dx_=dy_=0; return out; }
    if (auto get = InputAPI()) {
        for (DWORD i=0; i<XUSER_MAX_COUNT; ++i) {
            XINPUT_STATE state{};
            if (get(i, &state) != ERROR_SUCCESS) continue;
            const auto& g=state.Gamepad;
            auto button=[&](WORD flag, Button b){ if(g.wButtons & flag) out.buttons |= b; };
            // Physical face-button positions, independent of Xbox/Switch labels.
            button(XINPUT_GAMEPAD_A,kB); button(XINPUT_GAMEPAD_B,kA);
            button(XINPUT_GAMEPAD_X,kY); button(XINPUT_GAMEPAD_Y,kX);
            button(XINPUT_GAMEPAD_LEFT_SHOULDER,kL); button(XINPUT_GAMEPAD_RIGHT_SHOULDER,kR);
            button(XINPUT_GAMEPAD_LEFT_THUMB,kStickL); button(XINPUT_GAMEPAD_RIGHT_THUMB,kStickR);
            button(XINPUT_GAMEPAD_START,kPlus); button(XINPUT_GAMEPAD_BACK,kMinus);
            button(XINPUT_GAMEPAD_DPAD_UP,kUp); button(XINPUT_GAMEPAD_DPAD_DOWN,kDown);
            button(XINPUT_GAMEPAD_DPAD_LEFT,kLeft); button(XINPUT_GAMEPAD_DPAD_RIGHT,kRight);
            if(g.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) out.buttons|=kZL;
            if(g.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) out.buttons|=kZR;
            Stick(g.sThumbLX,g.sThumbLY,XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE,out.lx,out.ly);
            Stick(g.sThumbRX,g.sThumbRY,XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE,out.rx,out.ry);
            break;
        }
    }
    auto button=[&](int key, Button b){ if(Key(key)) out.buttons |= b; };
    int x=int(Key('D'))-int(Key('A')), y=int(Key('W'))-int(Key('S'));
    if (x || y) {
        int magnitude=(x && y)?23170:32767;
        out.lx=x*magnitude; out.ly=y*magnitude;
    }
    if (dx_ || dy_) {
        out.rx=int(std::clamp<int64_t>(int64_t(dx_)*1100,-32767,32767));
        out.ry=int(std::clamp<int64_t>(-int64_t(dy_)*1100,-32767,32767));
    }
    dx_=dy_=0;
    button('E',kA); button(VK_SPACE,kB); button('R',kX); button('F',kY);
    button(VK_LBUTTON,kR); button(VK_RBUTTON,kZR);
    button(VK_LSHIFT,kL); button(VK_LCONTROL,kZL);
    button('Q',kStickR); button(VK_ESCAPE,kPlus); button(VK_TAB,kMinus);
    button(VK_LEFT,kLeft); button(VK_RIGHT,kRight); button(VK_UP,kUp); button(VK_DOWN,kDown);
    return out;
}
} // namespace dsr::desktop
