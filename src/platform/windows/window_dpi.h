#pragma once
// Render surfaces use physical pixels. Native dialogs retain their 96-DPI
// layouts and let Windows scale GDI controls for the destination monitor.
#include <windows.h>

namespace dsr::desktop::dpi {
inline HMODULE User32(){return GetModuleHandleW(L"user32.dll");}
inline void Enable(){
    using SetProcess=BOOL(WINAPI*)(HANDLE);
    const auto set=reinterpret_cast<SetProcess>(GetProcAddress(User32(),"SetProcessDpiAwarenessContext"));
    // Per-monitor aware v2, dynamically resolved for older SDKs.
    if(set&&set(reinterpret_cast<HANDLE>(INT_PTR(-4))))return;
    if(set&&GetLastError()==ERROR_ACCESS_DENIED)return; // manifest already established policy
    SetProcessDPIAware();
}
class ScopedDialog {
    using SetThread=HANDLE(WINAPI*)(HANDLE);
    SetThread set_=reinterpret_cast<SetThread>(GetProcAddress(User32(),"SetThreadDpiAwarenessContext"));
    HANDLE previous_=nullptr;
public:
    ScopedDialog(){
        if(!set_)return;
        // GDI scaled (Windows 10 1809+), ordinary DPI-unaware fallback.
        previous_=set_(reinterpret_cast<HANDLE>(INT_PTR(-5)));
        if(!previous_)previous_=set_(reinterpret_cast<HANDLE>(INT_PTR(-1)));
    }
    ~ScopedDialog(){if(previous_)set_(previous_);}
    ScopedDialog(const ScopedDialog&)=delete;
    ScopedDialog& operator=(const ScopedDialog&)=delete;
};
inline UINT ForWindow(HWND w){
    using GetDpi=UINT(WINAPI*)(HWND);
    const auto get=reinterpret_cast<GetDpi>(GetProcAddress(User32(),"GetDpiForWindow"));
    if(get){const UINT n=get(w);if(n)return n;}
    HDC dc=GetDC(w);
    if(!dc)return 96;
    const int n=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(w,dc);return n>0?UINT(n):96;
}
inline BOOL AdjustFrame(HWND w,RECT* rect,DWORD style,DWORD ex){
    using Adjust=BOOL(WINAPI*)(LPRECT,DWORD,BOOL,DWORD,UINT);
    const auto adjust=reinterpret_cast<Adjust>(GetProcAddress(User32(),"AdjustWindowRectExForDpi"));
    if(adjust)return adjust(rect,style,FALSE,ex,ForWindow(w));
    return AdjustWindowRectEx(rect,style,FALSE,ex);
}
}
