#include "platform/windows/desktop_input.h"
#include <xinput.h>
#include <algorithm>
#include <cmath>
#include "runtime/input_context.h"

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
    window_=window;
    dsr::input::SetTouch(0,0,0,0,0);
    dsr::input::SetTouchSwipe(false);
    registered_=RegisterRawInputDevices(&device,1,sizeof(device))!=FALSE;
    return registered_;
}
void DesktopInput::Clear() {
    dx_=dy_=0;last_mouse_=0;until_.fill(0);direct_=false;
    dsr::input::SetDesktopMouseActive(false);
    dsr::input::SetPad({});
}
void DesktopInput::ReleaseCapture() {
    if(captured_){ClipCursor(nullptr);RemovePropW(window_,L"DSRMCaptured");SetCursor(LoadCursorW(nullptr,IDC_ARROW));}
    captured_=false;Clear();
}
void DesktopInput::Detach() {
    ReleaseCapture();
    if(registered_){RAWINPUTDEVICE device{0x01,0x02,RIDEV_REMOVE,nullptr};RegisterRawInputDevices(&device,1,sizeof(device));}
    window_=nullptr;registered_=false;
}
void DesktopInput::SetSuspended(bool suspended) {
    if(suspended_==suspended)return;
    suspended_=suspended;wait_release_=true;ReleaseCapture();
}
void DesktopInput::SetCaptureEnabled(bool enabled) {
    if(capture_enabled_==enabled)return;
    capture_enabled_=enabled;wait_release_=true;
    ReleaseCapture();
}
void DesktopInput::SetOptions(float sensitivity,bool invert,bool swap) {
    sensitivity_=std::clamp(sensitivity,.25f,4.f);invert_=invert;swap_=swap;Clear();
}
void DesktopInput::RefreshCapture(bool menu) {
    bool desired=window_&&foreground_&&!suspended_&&capture_enabled_&&!menu&&mouse_mode_;
    if(!desired){if(captured_)ReleaseCapture();return;}
    RECT r{};if(!GetClientRect(window_,&r)||r.right<=0||r.bottom<=0){ReleaseCapture();return;}
    POINT tl{r.left,r.top},br{r.right,r.bottom};
    if(!ClientToScreen(window_,&tl)||!ClientToScreen(window_,&br)){ReleaseCapture();return;}
    RECT screen{tl.x,tl.y,br.x,br.y};
    if(ClipCursor(&screen)){
        if(!captured_){
            if(!registered_)SetCursorPos(screen.left+(screen.right-screen.left)/2,screen.top+(screen.bottom-screen.top)/2);
            SetPropW(window_,L"DSRMCaptured",reinterpret_cast<HANDLE>(1));SetCursor(nullptr);
        }
        captured_=true;
    }else ReleaseCapture();
}
bool DesktopInput::Held(int key) const {
    return Key(key)||(key>=0&&key<int(until_.size())&&until_[key]>GetTickCount64());
}
void DesktopInput::OnKey(WPARAM key,bool down) {
    if(!down||key>=until_.size()||suspended_||wait_release_||!window_||GetForegroundWindow()!=window_)return;
    until_[key]=GetTickCount64()+42;mouse_mode_=true;
}
void DesktopInput::OnRawInput(HRAWINPUT handle) {
    if(!window_||suspended_||wait_release_||GetForegroundWindow()!=window_||IsIconic(window_))return;
    RAWINPUT raw{};UINT bytes=sizeof(raw);
    if(GetRawInputData(handle,RID_INPUT,&raw,&bytes,sizeof(RAWINPUTHEADER))==UINT(-1)||raw.header.dwType!=RIM_TYPEMOUSE)return;
    const auto& m=raw.data.mouse;
    if(m.usButtonFlags&RI_MOUSE_LEFT_BUTTON_DOWN)OnKey(VK_LBUTTON,true);
    if(m.usButtonFlags&RI_MOUSE_RIGHT_BUTTON_DOWN)OnKey(VK_RBUTTON,true);
    if(m.usButtonFlags&RI_MOUSE_MIDDLE_BUTTON_DOWN)OnKey(VK_MBUTTON,true);
    if(m.usFlags&MOUSE_MOVE_ABSOLUTE)return;
    HandleMouseMotion(m.lLastX,m.lLastY);
}
void DesktopInput::HandleMouseMotion(LONG mx,LONG my){
    if(!mx&&!my)return;
    if(!capture_enabled_||input_context::Menu(input_context::Current()))return;
    mouse_mode_=true;last_mouse_=GetTickCount64();
    float x=float(mx)*sensitivity_, y=float(my)*sensitivity_*(invert_?1.f:-1.f);
    if(captured_&&dsr::input::DesktopMouseHookReady()){
        dsr::input::SetDesktopMouseActive(true);direct_=true;
        dsr::input::AddDesktopMouseCounts(x*.045f,y*.045f);
    }else{
        dx_=std::clamp(dx_+x,-4096.f,4096.f);dy_=std::clamp(dy_+y,-4096.f,4096.f);
    }
}
// Raw Input can be unavailable (e.g. some remote desktop sessions).
// In that case sample the confined cursor relative to the client center.
// Recenter only while this game owns capture, never on the free desktop.
void DesktopInput::PollCursorFallback(){
    if(registered_||!captured_||!window_||GetForegroundWindow()!=window_)return;
    RECT r{};POINT pos{};
    if(!GetClientRect(window_,&r)||!GetCursorPos(&pos))return;
    POINT center{r.left+(r.right-r.left)/2,r.top+(r.bottom-r.top)/2};
    if(!ClientToScreen(window_,&center))return;
    const LONG dx=pos.x-center.x,dy=pos.y-center.y;
    if((dx||dy)&&SetCursorPos(center.x,center.y))HandleMouseMotion(dx,dy);
}
dsr::input::PadState DesktopInput::Poll() {
    using namespace dsr::input;
    PadState out{};
    bool focused=window_&&GetForegroundWindow()==window_&&!IsIconic(window_);
    if(!focused||suspended_){if(foreground_||captured_)ReleaseCapture();foreground_=false;wait_release_=true;return out;}
    foreground_=true;
    bool menu=input_context::Menu(input_context::Current());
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
    if(wait_release_){
        bool pressed=out.buttons||out.lx||out.ly||out.rx||out.ry;
        for(int k=1;k<256&&!pressed;++k)if(Key(k))pressed=true;
        if(pressed){Clear();return {};}
        wait_release_=false;
    }
    if(out.rx||out.ry){mouse_mode_=false;}
    // Keyboard input and motion select mouse mode; physical controller is still available.
    if(Held('W')||Held('A')||Held('S')||Held('D')||Held(VK_LBUTTON)||Held(VK_RBUTTON))mouse_mode_=true;
    RefreshCapture(menu);
    PollCursorFallback();
    bool use_direct=captured_&&!menu&&mouse_mode_&&DesktopMouseHookReady();
    if(use_direct!=direct_){SetDesktopMouseActive(use_direct);direct_=use_direct;}
    if(captured_&&!menu&&capture_enabled_&&mouse_mode_&&!use_direct){
        if(GetTickCount64()-last_mouse_<=30){
            out.rx=int(std::clamp(dx_*1100.f,-32767.f,32767.f));
            out.ry=int(std::clamp(dy_*1100.f,-32767.f,32767.f));
            dx_*=.42f;dy_*=.42f;
        }else dx_=dy_=0;
    }else{dx_=dy_=0;}
    const Button confirm=swap_?kA:kB, cancel=swap_?kB:kA;
    auto button=[&](int key, Button b){if(Held(key))out.buttons|=b;};
    int x=int(Held('D'))-int(Held('A')),y=int(Held('W'))-int(Held('S'));
    if(x||y){
        if(menu){
            if(x<0)out.buttons|=kLeft;if(x>0)out.buttons|=kRight;
            if(y<0)out.buttons|=kDown;if(y>0)out.buttons|=kUp;
        }else{
            int mag=Held(VK_MENU)?(x&&y?10500:14800):(x&&y?23170:32767);
            out.lx=x*mag;out.ly=y*mag;
        }
    }
    if(menu)button(VK_ESCAPE,kA);
    // Native menus on an unrecognized build may not publish a context.
    // These dedicated keyboard bindings still provide a confirm/back path.
    button(VK_RETURN,confirm);button(VK_BACK,cancel);
    button(VK_LEFT,kLeft);button(VK_RIGHT,kRight);button(VK_UP,kUp);button(VK_DOWN,kDown);
    button('G',kMinus);
    if(menu){
        button('E',confirm);button(VK_SPACE,cancel);
        button('R',kY);button('F',kX);
    }else{
        button('E',confirm);button(VK_SPACE,cancel);button('R',kY);button('F',kX);
        button('Q',kStickR);button('C',kStickL);
        // F10 frees the cursor for desktop UI; clicks must not attack.
        if(captured_){
            button(VK_MBUTTON,kStickR);
            bool shift=Held(VK_SHIFT);
            if(Held(VK_LBUTTON))out.buttons|=shift?kZR:kR;
            if(Held(VK_RBUTTON))out.buttons|=(shift||Held(VK_CONTROL))?kZL:kL;
        }
    }
    return out;
}
} // namespace dsr::desktop
