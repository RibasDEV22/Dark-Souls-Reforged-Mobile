// Win64 front end for the shared NSO loader, HLE and NVN Vulkan runtime.
#include "platform/windows/desktop_vulkan.h"
#include "platform/windows/desktop_input.h"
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
HWND g_window=nullptr,g_text_window=nullptr;
std::filesystem::path g_data;
std::mutex g_text_lock;
struct TextRequest {std::wstring title,initial;int limit;};
std::unique_ptr<TextRequest> g_text_request;

std::string Utf8(const std::filesystem::path& path){
    auto utf=path.generic_u8string();return {reinterpret_cast<const char*>(utf.data()),utf.size()};
}
std::wstring Utf16(const char* text){return desktop::files::Wide(text);}
int CreateUserFile(const char* name,const char*){
    if(!name||!*name)return -1;
    const auto local=std::filesystem::u8path(name);
    if(local.has_parent_path()||local.has_root_path()||local=="."||local=="..")return -1;
    return desktop::files::Open(Utf8(g_data/"logs"/local).c_str(),O_CREAT|O_TRUNC|O_WRONLY,0600);
}
bool RequestText(const char* title,const std::u16string& initial,int max_length){
    std::lock_guard lock(g_text_lock);
    if(!g_window||g_text_request||g_text_window)return false;
    auto req=std::make_unique<TextRequest>();
    req->title=Utf16(title?title:"Enter text");
    req->initial.assign(initial.begin(),initial.end());
    req->limit=std::clamp(max_length,1,4096);
    g_text_request=std::move(req);
    if(PostMessageW(g_window,kTextRequest,0,0))return true;
    g_text_request.reset();return false;
}
LRESULT CALLBACK TextProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_COMMAND&&(LOWORD(w)==IDOK||LOWORD(w)==IDCANCEL)){
        bool ok=LOWORD(w)==IDOK;std::u16string result;
        if(ok){wchar_t text[4097]{};GetDlgItemTextW(hwnd,100,text,4097);for(auto c:text){if(!c)break;result.push_back(char16_t(c));}}
        platform::DeliverText(ok,result);DestroyWindow(hwnd);return 0;
    }
    if(msg==WM_CLOSE){platform::DeliverText(false,{});DestroyWindow(hwnd);return 0;}
    if(msg==WM_DESTROY){std::lock_guard lock(g_text_lock);g_text_window=nullptr;EnableWindow(g_window,TRUE);SetForegroundWindow(g_window);return 0;}
    return DefWindowProcW(hwnd,msg,w,l);
}
void ShowTextRequest(){
    std::unique_ptr<TextRequest> req;
    {std::lock_guard lock(g_text_lock);req=std::move(g_text_request);}
    if(!req)return;
    WNDCLASSW wc{};wc.lpfnWndProc=TextProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"DSRMTextInput";
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
    RegisterClassW(&wc);
    HWND dialog=CreateWindowExW(WS_EX_DLGMODALFRAME,wc.lpszClassName,req->title.c_str(),
        WS_CAPTION|WS_SYSMENU|WS_POPUP,CW_USEDEFAULT,CW_USEDEFAULT,460,150,g_window,nullptr,wc.hInstance,nullptr);
    if(!dialog){platform::DeliverText(false,{});return;}
    {std::lock_guard lock(g_text_lock);g_text_window=dialog;}
    HWND edit=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",req->initial.c_str(),WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,
        12,12,420,28,dialog,reinterpret_cast<HMENU>(100),wc.hInstance,nullptr);
    SendMessageW(edit,EM_SETLIMITTEXT,req->limit,0);
    CreateWindowW(L"BUTTON",L"OK",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_DEFPUSHBUTTON,238,55,90,28,dialog,reinterpret_cast<HMENU>(IDOK),wc.hInstance,nullptr);
    CreateWindowW(L"BUTTON",L"Cancel",WS_CHILD|WS_VISIBLE|WS_TABSTOP,342,55,90,28,dialog,reinterpret_cast<HMENU>(IDCANCEL),wc.hInstance,nullptr);
    EnableWindow(g_window,FALSE);ShowWindow(dialog,SW_SHOW);SetFocus(edit);
}
bool SetupConfig(const std::filesystem::path& dir, RuntimeConfig& cfg,std::string& error){
    namespace fs=std::filesystem;
    std::error_code ec;
    const auto game=fs::absolute(dir,ec).lexically_normal();
    if(ec||!fs::is_regular_file(game/"exefs"/"main",ec)){error="Missing local exefs/main; select your own extracted game folder.";return false;}
    wchar_t local[32768]{};
    DWORD len=GetEnvironmentVariableW(L"LOCALAPPDATA",local,DWORD(std::size(local)));
    if(!len||len>=std::size(local)){error="Could not locate the local user data directory.";return false;}
    g_data=fs::path(local)/"DSRM"/"desktop";
    for(const auto* name:{"saves","temporary-saves","cache","logs"}){
        fs::create_directories(g_data/name,ec);
        if(ec){error="Unable to create desktop data directory: "+ec.message();return false;}
    }
    cfg.game_dir=Utf8(game);cfg.save_dir=Utf8(g_data/"saves");cfg.temporary_save_dir=Utf8(g_data/"temporary-saves");
    cfg.cache_dir=Utf8(g_data/"cache");cfg.cheats_dir.clear();
    cfg.gpu_driver="system";cfg.docked=false;cfg.render_width=1280;cfg.render_height=720;
    cfg.screen_height=720;cfg.screen_aspect=16.0f/9.0f;cfg.target_fps=30;
    cfg.abort_on_unimplemented=true;
    return true;
}
int RunDesktop(dsr::desktop::VulkanHost& host){
    auto hwnd=host.Window();g_window=hwnd;
    host.ReleaseProbe(); // the actual renderer owns instance/surface/device
    video::SetNativeWindow(hwnd);
    platform::SetCreateUserFile(CreateUserFile);platform::SetRequestText(RequestText);
    platform::SetOutputSize(1280,720);
    desktop::DesktopInput input;
    if(!input.Attach(hwnd))LOGW("desktop","Raw Input unavailable; keyboard and XInput remain available if foreground.");
    ShowWindow(hwnd,SW_SHOW);UpdateWindow(hwnd);
    std::atomic<bool> finished{false};std::atomic<int> result{1};
    std::thread game([&]{
        const auto code=RunGame();
        result.store(code);finished.store(true,std::memory_order_release);
        PostMessageW(hwnd,kRuntimeFinished,0,0);
    });
    bool closing=false;
    while(!finished.load(std::memory_order_acquire)){
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            if(msg.message==WM_QUIT){
                if(MessageBoxW(hwnd,L"Close the running game? Save progress in-game first; an immediate close may lose unsaved changes.",
                              L"DSRM Desktop",MB_ICONWARNING|MB_YESNO)==IDYES)closing=true;
                continue;
            }
            if(msg.message==kTextRequest){ShowTextRequest();continue;}
            if(msg.message==kRuntimeFinished)continue;
            if(msg.hwnd==hwnd&&msg.message==WM_INPUT)input.OnRawInput(reinterpret_cast<HRAWINPUT>(msg.lParam));
            if(msg.hwnd==hwnd&&msg.message==WM_SIZE&&msg.wParam!=SIZE_MINIMIZED)
                platform::SetOutputSize(LOWORD(msg.lParam),HIWORD(msg.lParam));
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
        input.Publish();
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
        "  DSRM-Desktop.exe --run <game_dir>\n"
        "  DSRM-Desktop.exe --inspect <game_dir>\n"
        "  DSRM-Desktop.exe --gpu\n"
        "Use your own local extracted game directory. No game files are bundled.\n"
        "Development runtime: no guarantee of reaching gameplay; stops at unsupported imports.");
}
}
int wmain(int argc,wchar_t** argv){
    if(argc==1||(argc==2&&std::wcscmp(argv[1],L"--help")==0)){Usage();return 0;}
    const bool gpu=argc==2&&std::wcscmp(argv[1],L"--gpu")==0;
    const bool inspect=argc==3&&std::wcscmp(argv[1],L"--inspect")==0;
    const bool run=argc==3&&std::wcscmp(argv[1],L"--run")==0;
    if(!gpu&&!inspect&&!run){Usage();return 2;}
    std::string error;
    dsr::RuntimeConfig cfg;
    if(!gpu){
        if(!SetupConfig(argv[2],cfg,error)){LOGE("desktop","%s",error.c_str());return 1;}
        dsr::OpenLogFile(Utf8(g_data/"logs"/"boot.log").c_str());
        cfg.dry_run=inspect;
        dsr::InstallCrashHandler();
        if(!dsr::LoadGame(cfg,&error)){LOGE("desktop","load failed: %s",error.c_str());return 1;}
        dsr::LogImportReport(true);
        if(inspect)return 0;
    }
    dsr::desktop::VulkanHost host;
    if(!host.Open(error)){LOGE("desktop","%s",error.c_str());return 1;}
    const auto& props=host.Properties();
    LOGI("desktop","GPU: %s; Vulkan %u.%u.%u",props.deviceName,VK_API_VERSION_MAJOR(props.apiVersion),
         VK_API_VERSION_MINOR(props.apiVersion),VK_API_VERSION_PATCH(props.apiVersion));
    if(gpu)return 0;
    return RunDesktop(host);
}
