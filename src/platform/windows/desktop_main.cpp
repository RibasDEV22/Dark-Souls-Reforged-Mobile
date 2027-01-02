// Win64 front end for the shared NSO loader, HLE and NVN Vulkan runtime.
#include "platform/windows/desktop_vulkan.h"
#include "platform/windows/desktop_input.h"
#include "platform/windows/desktop_launcher.h"
#include "platform/windows/desktop_lobby.h"
#include "platform/windows/window_dpi.h"
#include <objbase.h>
#include "platform/windows/posix_files.h"
#include "arch/arch.h"
#include "common/log.h"
#include "common/crash.h"
#include "common/platform.h"
#include "common/profiler.h"
#include "hle/video.h"
#include "runtime/runtime.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <memory>
#include <algorithm>
#include <windows.h>

namespace {
using namespace dsr;
constexpr UINT kTextRequest=WM_APP+12;
constexpr UINT kRuntimeFinished=WM_APP+13;
constexpr UINT kNotice=WM_APP+14;
std::mutex g_notice_lock;
std::wstring g_notice;
bool g_notice_pending=false;
void Notice(const char* message);
HWND g_window=nullptr,g_text_window=nullptr;
std::filesystem::path g_data;
std::mutex g_text_lock;
struct TextRequest {std::wstring title,initial;int limit;};
std::unique_ptr<TextRequest> g_text_request;
bool g_text_creating=false;

std::string Utf8(const std::filesystem::path& path){
    auto utf=path.generic_u8string();return {reinterpret_cast<const char*>(utf.data()),utf.size()};
}
std::wstring Utf16(const char* text){return desktop::files::Wide(text);}
void Notice(const char* message){
    std::lock_guard lock(g_notice_lock);
    g_notice=Utf16(message?message:"");
    if(g_notice.size()>512)g_notice.resize(512);
    g_notice_pending=true;
    if(g_window)PostMessageW(g_window,kNotice,0,0);
}
int CreateUserFile(const char* name,const char*){
    if(!name||!*name)return -1;
    const auto local=std::filesystem::u8path(name);
    if(local.has_parent_path()||local.has_root_path()||local=="."||local=="..")return -1;
    return desktop::files::Open(Utf8(g_data/"logs"/local).c_str(),O_CREAT|O_TRUNC|O_WRONLY,0600);
}
bool RequestText(const char* title,const std::u16string& initial,int max_length){
    std::lock_guard lock(g_text_lock);
    if(!g_window||g_text_request||g_text_window||g_text_creating)return false;
    auto req=std::make_unique<TextRequest>();
    req->title=Utf16(title?title:"Enter text");
    req->initial.assign(initial.begin(),initial.end());
    req->limit=std::clamp(max_length,1,4096);
    if(req->initial.size()>size_t(req->limit)){
        req->initial.resize(size_t(req->limit));
        // Do not split a UTF-16 surrogate pair when limiting initial text.
        if(!req->initial.empty()&&req->initial.back()>=0xd800&&req->initial.back()<=0xdbff)req->initial.pop_back();
    }
    g_text_request=std::move(req);
    // The outer UI loop also polls pending work; queue saturation must not
    // discard a request once it has been accepted.
    PostMessageW(g_window,kTextRequest,0,0);
    return true;
}
bool TextRequestPending(){
    std::lock_guard lock(g_text_lock);
    return bool(g_text_request);
}
void CompleteText(HWND hwnd,bool ok){
    std::u16string result;
    if(ok){
        wchar_t text[4097]{};
        const int n=GetDlgItemTextW(hwnd,100,text,4097);
        for(int i=0;i<n;++i)result.push_back(char16_t(text[i]));
        // Avoid delivering an isolated high surrogate at the edit limit.
        if(!result.empty()&&result.back()>=0xd800&&result.back()<=0xdbff)result.pop_back();
    }
    // Clear the native window reservation before publishing the result:
    // the guest may immediately ask for another line of text.
    DestroyWindow(hwnd);
    platform::DeliverText(ok,result);
}
LRESULT CALLBACK TextProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l){
    if(msg==DM_GETDEFID)return MAKELRESULT(IDOK,DC_HASDEFID);
    if(msg==WM_COMMAND&&(LOWORD(w)==IDOK||LOWORD(w)==IDCANCEL)){
        CompleteText(hwnd,LOWORD(w)==IDOK);return 0;
    }
    if(msg==WM_CLOSE){CompleteText(hwnd,false);return 0;}
    if(msg==WM_DESTROY){
        {std::lock_guard lock(g_text_lock);g_text_window=nullptr;}
        EnableWindow(g_window,TRUE);SetForegroundWindow(g_window);return 0;
    }
    return DefWindowProcW(hwnd,msg,w,l);
}
void ShowTextRequest(){
    std::unique_ptr<TextRequest> req;
    {
        std::lock_guard guard(g_text_lock);
        if(g_text_creating||g_text_window||!g_text_request)return;
        req=std::move(g_text_request);g_text_creating=true;
    }
    desktop::dpi::ScopedDialog dialog_dpi;
    WNDCLASSW wc{};wc.lpfnWndProc=TextProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"DSRMTextInput";
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
    RegisterClassW(&wc);
    HWND dialog=CreateWindowExW(WS_EX_DLGMODALFRAME|WS_EX_CONTROLPARENT,wc.lpszClassName,req->title.c_str(),
        WS_CAPTION|WS_SYSMENU|WS_POPUP,CW_USEDEFAULT,CW_USEDEFAULT,460,150,g_window,nullptr,wc.hInstance,nullptr);
    {std::lock_guard guard(g_text_lock);g_text_creating=false;g_text_window=dialog;}
    if(!dialog){platform::DeliverText(false,{});return;}
    HWND edit=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",req->initial.c_str(),WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,
        12,12,420,28,dialog,reinterpret_cast<HMENU>(100),wc.hInstance,nullptr);
    HWND ok=CreateWindowW(L"BUTTON",L"OK",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_DEFPUSHBUTTON,238,55,90,28,dialog,reinterpret_cast<HMENU>(IDOK),wc.hInstance,nullptr);
    HWND cancel=CreateWindowW(L"BUTTON",L"Cancel",WS_CHILD|WS_VISIBLE|WS_TABSTOP,342,55,90,28,dialog,reinterpret_cast<HMENU>(IDCANCEL),wc.hInstance,nullptr);
    if(!edit||!ok||!cancel){CompleteText(dialog,false);return;}
    for(auto control:{edit,ok,cancel})SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    SendMessageW(edit,EM_SETLIMITTEXT,req->limit,0);
    EnableWindow(g_window,FALSE);ShowWindow(dialog,SW_SHOW);SetFocus(edit);SendMessageW(edit,EM_SETSEL,0,-1);
}
bool PrepareStorage(std::string& error){
    namespace fs=std::filesystem;std::error_code ec;
    wchar_t local[32768]{};
    DWORD len=GetEnvironmentVariableW(L"LOCALAPPDATA",local,DWORD(std::size(local)));
    if(!len||len>=std::size(local)){error="Could not locate the local user data directory.";return false;}
    g_data=fs::path(local)/"DSRM"/"desktop";
    for(const auto* name:{"saves","temporary-saves","cache","logs"}){
        fs::create_directories(g_data/name,ec);
        if(ec){error="Unable to create desktop data directory: "+ec.message();return false;}
    }
    return true;
}
bool SetupConfig(const std::filesystem::path& dir, RuntimeConfig& cfg,std::string& error){
    namespace fs=std::filesystem;std::error_code ec;
    const auto game=fs::absolute(dir,ec).lexically_normal();
    if(ec||!fs::is_regular_file(game/"exefs"/"main",ec)){error="Missing local exefs/main; select your own extracted game folder.";return false;}
    cfg.game_dir=Utf8(game);cfg.save_dir=Utf8(g_data/"saves");cfg.temporary_save_dir=Utf8(g_data/"temporary-saves");
    cfg.cache_dir=Utf8(g_data/"cache");cfg.cheats_dir.clear();
    cfg.gpu_driver="system";cfg.docked=false;cfg.render_width=1280;cfg.render_height=720;
    cfg.screen_height=720;cfg.screen_aspect=16.0f/9.0f;cfg.target_fps=30;
    cfg.abort_on_unimplemented=true;
    return true;
}
int RunDesktop(dsr::desktop::VulkanHost& host,desktop::DesktopSettings& settings){
    auto hwnd=host.Window();g_window=hwnd;
    host.ReleaseProbe(); // the actual renderer owns instance/surface/device
    video::SetNativeWindow(hwnd);
    platform::SetCreateUserFile(CreateUserFile);platform::SetRequestText(RequestText);platform::SetShowNotice(Notice);
    platform::SetOutputSize(1280,720);
    desktop::DesktopInput input;
    if(!input.Attach(hwnd))LOGW("desktop","Raw Input unavailable; using confined cursor fallback with keyboard and XInput.");
    input.SetOptions(settings.sensitivity/100.f,settings.invert,settings.swap);
    desktop::Borderless borderless;
    desktop::ResizeWindowClient(hwnd,settings.window_height);
    ShowWindow(hwnd,SW_SHOW);UpdateWindow(hwnd);
    borderless.Set(hwnd,settings.fullscreen);
    RECT client{};if(GetClientRect(hwnd,&client))platform::SetOutputSize(client.right,client.bottom);
    std::atomic<bool> finished{false};std::atomic<int> result{1};
    std::thread game([&]{
        const auto code=RunGame();
        result.store(code);finished.store(true,std::memory_order_release);
        PostMessageW(hwnd,kRuntimeFinished,0,0);
    });
    bool closing=false,pending_window_size=false;
    std::wstring notice;
    ULONGLONG notice_until=0;
    auto updateTitle=[&](double fps){
        std::wstring title=L"DSRM Desktop";
        if(settings.show_fps){wchar_t value[40]{};std::swprintf(value,40,L" | %.1f FPS",fps);title+=value;}
        if(GetTickCount64()<notice_until&&!notice.empty())title+=L" | "+notice;
        SetWindowTextW(hwnd,title.c_str());
    };
    double measured_fps=0;
    uint64_t last_frames=platform::FramesPresented(),last_tick=GetTickCount64();
    auto save=[&]{if(!settings.Save())LOGW("desktop","Could not persist desktop settings");};
    auto action=[&](desktop::QuickAction choice){
        using namespace desktop;
        switch(choice){
        case Graphics:{
            const auto before=settings.window_height;settings.Graphics(hwnd,true);
            if(before!=settings.window_height){
                if(settings.fullscreen)pending_window_size=true;
                else {
                    if(IsZoomed(hwnd))ShowWindow(hwnd,SW_RESTORE);
                    ResizeWindowClient(hwnd,settings.window_height);
                }
            }
            break;
        }
        case Controls:settings.Controls(hwnd);input.SetOptions(settings.sensitivity/100.f,settings.invert,settings.swap);break;
        case Fullscreen:
            settings.fullscreen=!settings.fullscreen;borderless.Set(hwnd,settings.fullscreen);
            if(!settings.fullscreen&&pending_window_size){
                if(IsZoomed(hwnd))ShowWindow(hwnd,SW_RESTORE);
                ResizeWindowClient(hwnd,settings.window_height);pending_window_size=false;
            }
            save();break;
        case Saves:OpenFolder(hwnd,g_data/"saves");break;
        case Logs:OpenFolder(hwnd,g_data/"logs");break;
        case Lobby:ShowLobbyDirectory(hwnd);break;
        case Fps:settings.show_fps=!settings.show_fps;save();updateTitle(measured_fps);break;
        case Exit:PostQuitMessage(0);break;
        default:break;
        }
    };
    while(!finished.load(std::memory_order_acquire)){
        MSG msg{};
        for(unsigned batch=0;batch<256&&PeekMessageW(&msg,nullptr,0,0,PM_REMOVE);++batch){
            if(msg.message==WM_QUIT){
                input.SetSuspended(true);
                if(MessageBoxW(hwnd,L"Close the running game? Save progress in-game first; an immediate close may lose unsaved changes.",
                              L"DSRM Desktop",MB_ICONWARNING|MB_YESNO)==IDYES)closing=true;
                input.SetSuspended(g_text_window!=nullptr);
                if(closing)break;
                continue;
            }
            // Posted messages are only wakeups. Nested Win32 modal loops may
            // consume them; pending requests and notices live independently.
            if(msg.message==kTextRequest||msg.message==kRuntimeFinished||msg.message==kNotice)continue;
            if(msg.hwnd==hwnd&&(msg.message==WM_KILLFOCUS||(msg.message==WM_ACTIVATEAPP&&!msg.wParam)))input.SetSuspended(true);
            if(msg.hwnd==hwnd&&(msg.message==WM_SETFOCUS||(msg.message==WM_ACTIVATEAPP&&msg.wParam))&&!g_text_window)input.SetSuspended(false);
            if(msg.hwnd==hwnd&&(msg.message==WM_KEYDOWN||msg.message==WM_SYSKEYDOWN||msg.message==WM_KEYUP||msg.message==WM_SYSKEYUP)){
                bool down=msg.message==WM_KEYDOWN||msg.message==WM_SYSKEYDOWN;
                UINT key=UINT(msg.wParam);
                // Function keys belong solely to the desktop front end.
                bool shortcut=key==VK_F1||key==VK_F2||key==VK_F3||key==VK_F4||key==VK_F5||key==VK_F6||key==VK_F7||key==VK_F10||key==VK_F11;
                // Alt+F4 must pass to DefWindowProc, not open Controls.
                if(key==VK_F4&&msg.message==WM_SYSKEYDOWN&&(msg.lParam&(1ll<<29)))shortcut=false;
                if(shortcut){
                    if(down&&!(msg.lParam&(1ll<<30))&&!g_text_window){
                        using namespace desktop;
                        if(key==VK_F10)input.SetCaptureEnabled(!input.CaptureEnabled());
                        else {
                            input.SetSuspended(true);
                            switch(key){
                            case VK_F1:action(QuickMenu(hwnd));break;
                            case VK_F2:action(Graphics);break;
                            case VK_F3:action(Fps);break;
                            case VK_F4:action(Controls);break;
                            case VK_F5:action(Saves);break;
                            case VK_F6:action(Logs);break;
                            case VK_F7:action(Lobby);break;
                            case VK_F11:action(Fullscreen);break;
                            }
                            input.SetSuspended(g_text_window!=nullptr);
                        }
                    }
                    continue;
                }
                // Alt+F4 retains the standard window-close behavior.
                input.OnKey(msg.wParam,down);
            }
            if(msg.hwnd==hwnd&&msg.message==WM_INPUT)input.OnRawInput(reinterpret_cast<HRAWINPUT>(msg.lParam));
            if(msg.hwnd==hwnd){
                switch(msg.message){
                case WM_LBUTTONDOWN:input.OnKey(VK_LBUTTON,true);break;
                case WM_RBUTTONDOWN:input.OnKey(VK_RBUTTON,true);break;
                case WM_MBUTTONDOWN:input.OnKey(VK_MBUTTON,true);break;
                default:break;
                }
            }
            if(g_text_window&&IsDialogMessageW(g_text_window,&msg))continue;
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        if(closing){
            input.Detach();
            // Shared guest service lacks a cooperative shutdown primitive.
            // Do not destroy a Vulkan window while guest render threads own it.
            LOGW("desktop","User requested immediate close; process termination.");
            ExitProcess(0);
        }
        if(finished.load(std::memory_order_acquire))break;
        // Service requests only after returning from launcher/menu/lobby
        // modal loops; never create a second modal child over an active one.
        if(!g_text_window&&TextRequestPending()){
            input.SetSuspended(true);ShowTextRequest();
        }
        bool show_notice=false;
        {
            std::lock_guard lock(g_notice_lock);
            if(g_notice_pending){notice=g_notice;g_notice_pending=false;show_notice=true;}
        }
        if(show_notice){notice_until=GetTickCount64()+5000;updateTitle(measured_fps);}
        input.SetSuspended(g_text_window!=nullptr);
        input.Publish();
        const auto now=GetTickCount64();
        if(now-last_tick>=1000){
            const auto frames=platform::FramesPresented();
            measured_fps=double(frames-last_frames)*1000.0/double(now-last_tick);
            if(settings.show_fps||notice_until){
                if(now>=notice_until){notice_until=0;notice.clear();}
                updateTitle(measured_fps);
            }
            last_frames=frames;last_tick=now;
        }
        MsgWaitForMultipleObjectsEx(0,nullptr,8,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    }
    game.join();input.Detach();
    // Game threads are process-lifetime objects. No second boot in this process.
    LOGI("desktop","Guest main returned: %d",result.load());
    ExitProcess(static_cast<UINT>(result.load()));
    return result.load();
}
void Usage(){
    std::puts("DSRM Desktop (development boot)\n"
        "  DSRM-Desktop.exe             (desktop launcher)\n"
        "  DSRM-Desktop.exe --run <game_dir>\n"
        "  DSRM-Desktop.exe --inspect <game_dir>\n"
        "  DSRM-Desktop.exe --gpu\n"
        "Use your own local extracted game directory. No game files are bundled.\n"
        "Development runtime: no guarantee of reaching gameplay; stops at unsupported imports.");
}
}
int wmain(int argc,wchar_t** argv){
    dsr::desktop::dpi::Enable(); // before native HWNDs and COM dialogs
    if(argc==2&&std::wcscmp(argv[1],L"--help")==0){Usage();return 0;}
    const bool launcher=argc==1;
    const bool gpu=argc==2&&std::wcscmp(argv[1],L"--gpu")==0;
    const bool inspect=argc==3&&std::wcscmp(argv[1],L"--inspect")==0;
    const bool run=argc==3&&std::wcscmp(argv[1],L"--run")==0;
    if(!launcher&&!gpu&&!inspect&&!run){Usage();return 2;}
    struct Com {HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);~Com(){if(SUCCEEDED(hr))CoUninitialize();}} com;
    std::string error;dsr::RuntimeConfig cfg;dsr::desktop::DesktopSettings settings;
    auto failure=[&](const std::string& msg){
        LOGE("desktop","%s",msg.c_str());
        if(launcher||run)MessageBoxW(nullptr,Utf16(msg.c_str()).c_str(),L"DSRM Desktop",MB_OK|MB_ICONERROR);
        return 1;
    };
    struct StorageLock {HANDLE h=INVALID_HANDLE_VALUE;~StorageLock(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}} storage;
    if(!gpu){
        if(!PrepareStorage(error))return failure(error);
        // The shared save implementation is process-local. Two desktop
        // instances must never write the same save directory concurrently.
        storage.h=CreateFileW((g_data/L"runtime.lock").c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(storage.h==INVALID_HANDLE_VALUE)return failure("Desktop data is already in use or could not be locked.");
        settings.Load(g_data);
        if(launcher&&!settings.Launch())return 0;
        const auto path=launcher?settings.directory:std::filesystem::path(argv[2]);
        if(!SetupConfig(path,cfg,error))return failure(error);
        settings.Apply(cfg);
        if(run){settings.directory=std::filesystem::u8path(cfg.game_dir);settings.Save();}
        dsr::OpenLogFile(Utf8(g_data/"logs"/"boot.log").c_str());
        cfg.dry_run=inspect;
        dsr::InstallCrashHandler();
        if(!dsr::LoadGame(cfg,&error))return failure("Load failed: "+error);
        if(!inspect&&!dsr::arch::CanExecuteGuest())return failure("Guest execution backend is unavailable.");
        dsr::LogImportReport(true);
        if(inspect)return 0;
    }
    dsr::desktop::VulkanHost host;
    if(!host.Open(error))return failure(error);
    const auto& props=host.Properties();
    LOGI("desktop","GPU: %s; Vulkan %u.%u.%u",props.deviceName,VK_API_VERSION_MAJOR(props.apiVersion),
         VK_API_VERSION_MINOR(props.apiVersion),VK_API_VERSION_PATCH(props.apiVersion));
    if(gpu)return 0;
    return RunDesktop(host,settings);
}
