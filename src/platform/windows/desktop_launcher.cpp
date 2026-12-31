#include "platform/windows/desktop_launcher.h"
#include "platform/windows/desktop_lobby.h"
#include "platform/windows/window_dpi.h"
#include "runtime/runtime.h"
#include "hle/nvn/enhanced_rendering/live_settings.h"
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <objbase.h>
#include <fstream>
#include <algorithm>
#include <cstdlib>
#include <system_error>
#include <initializer_list>
namespace dsr::desktop {
namespace {
using namespace std::filesystem;
struct Choice {const wchar_t* title;const char* value;};
struct Option {
    const wchar_t* category; const wchar_t* title; const char* key; const char* def;
    std::initializer_list<Choice> values; bool live=true;
};
const std::initializer_list<Choice> onoff={{L"Off","0"},{L"On","1"}};
const std::initializer_list<Choice> qualities={{L"Off","0"},{L"Low","1"},{L"Medium","2"},{L"High","3"}};
const std::initializer_list<Choice> tiers={{L"Off","0"},{L"Low","1"},{L"Medium","2"},{L"High","3"},{L"Ultra","4"}};
const std::initializer_list<Choice> percentages={{L"0%","0"},{L"25%","25"},{L"45%","45"},{L"50%","50"},{L"65%","65"},{L"75%","75"},{L"100%","100"}};
const Option options[]={
    {L"Post-processing",L"Enhanced post-processing","enhanced_post_fx","1",onoff},
    {L"Post-processing",L"Enhanced ambient occlusion","enhanced_ao","1",onoff},
    {L"Post-processing",L"AO intensity","enhanced_ao_intensity","100",{{L"50%","50"},{L"75%","75"},{L"100%","100"},{L"125%","125"},{L"150%","150"},{L"200%","200"}}},
    {L"Post-processing",L"Enhanced depth of field","enhanced_dof","1",onoff},
    {L"Post-processing",L"Depth of field focus","enhanced_dof_focus","1",{{L"Near","0"},{L"Medium","1"},{L"Far","2"}}},
    {L"Post-processing",L"Enhanced bloom","enhanced_bloom","1",onoff},
    {L"Post-processing",L"Enhanced motion blur","enhanced_motion_blur","1",qualities},
    {L"Post-processing",L"Enhanced color grading","enhanced_grade","1",onoff},
    {L"Post-processing",L"Enhanced glow","enhanced_glow","1",onoff},
    {L"Post-processing",L"Enhanced detail","enhanced_detail","1",onoff},
    {L"Post-processing",L"Enhanced vignette","enhanced_vignette","0",onoff},
    {L"Post-processing",L"Enhanced exposure","enhanced_exposure","0",onoff},
    {L"Post-processing",L"Color palette","color_grade","0",{{L"Original","0"},{L"Vivid","1"},{L"Muted","2"},{L"Cinematic","3"}}},
    {L"Materials and shadows",L"Vesper Water","enhanced_water","0",onoff},
    {L"Materials and shadows",L"Water quality","enhanced_water_quality","1",{{L"Low","0"},{L"Medium","1"},{L"High","2"},{L"Ultra","3"}}},
    {L"Materials and shadows",L"Enhanced phantom quality","enhanced_phantom_quality","2",{{L"Native","0"},{L"Low","1"},{L"Medium","2"},{L"High","3"},{L"Ultra","4"}}},
    {L"Materials and shadows",L"Shadow map quality (next launch)","shadow_quality","3",{{L"Off","0"},{L"512","1"},{L"1024","2"},{L"2048","3"}},false},
    {L"Reconstruction",L"Enhanced anti-aliasing","fxaa","0",{{L"Off","0"},{L"Edge search / Low","1"},{L"Edge search / Medium","2"},{L"Edge search / High","3"},{L"Directional / Low","4"},{L"Directional / Medium","5"},{L"Directional / High","6"},{L"Hybrid / Low","7"},{L"Hybrid / Medium","8"},{L"Hybrid / High","9"}}},
    {L"Reconstruction",L"FSR upscaling","fsr","0",onoff},
    {L"Reconstruction",L"FSR / RCAS sharpness","fsr_sharpness","0.70",{{L"Off","0"},{L"25%","0.25"},{L"50%","0.50"},{L"70%","0.70"},{L"100%","1.0"}}},
    {L"Reconstruction",L"Independent RCAS sharpening","rcas_only","0",onoff},
    {L"Reconstruction",L"Sharp HUD","sharp_hud","0",onoff},
    {L"Reconstruction",L"Enhanced spatial reconstruction","esr_quality","0",tiers},
    {L"Reconstruction",L"ESR precision","esr_precision","0",{{L"Auto","0"},{L"Driver-relaxed","1"},{L"Full FP32","2"}}},
    {L"Reconstruction",L"ESR adaptive quality","esr_adaptive","0",onoff},
    {L"Reconstruction",L"ESR depth strength","esr_depth","65",percentages},
    {L"Reconstruction",L"ESR diagonal coverage","esr_aa","75",percentages},
    {L"Reconstruction",L"ESR sharpness","esr_sharpness","45",percentages},
    {L"Reconstruction",L"ESR temporal accumulation (experimental)","esr_temporal","0",percentages},
    {L"Reconstruction",L"ESR temporal input (experimental)","esr_capture","0",onoff},
    {L"Presentation",L"Enhanced frame generation (experimental)","native_frame_repeat","0",onoff},
    {L"Presentation",L"Frame generation quality","efg_quality","0",{{L"Adaptive","0"},{L"Eco","1"},{L"Performance","2"},{L"Quality","3"},{L"Legacy","4"}}},
    {L"Presentation",L"Requested frame multiplier","efg_multiplier","2",{{L"2x","2"},{L"3x","3"},{L"4x","4"}}},
    {L"Presentation",L"Presentation mode","present_mode","fifo",{{L"VSync / FIFO","fifo"},{L"Mailbox (if supported)","mailbox"}}},
    {L"Presentation",L"Low latency","low_latency","0",onoff},
    {L"Performance",L"Enhanced culling","skip_hidden","0",{{L"Off","0"},{L"Adaptive","1"},{L"Performance","2"}}},
    {L"Performance",L"Internal resolution (next launch)","render_percent","100",{{L"25% of 720p","25"},{L"50% of 720p","50"},{L"75% of 720p","75"},{L"100% / 720p","100"}},false},
    {L"Performance",L"HUD / effects target (next launch)","processing_height","720",{{L"720p","720"},{L"900p","900"},{L"1080p","1080"}},false},
    {L"Performance",L"Background pipeline compilation (next launch)","async_pipelines","1",onoff,false}
};
std::string Utf8(const path& p){auto u=p.generic_u8string();return {reinterpret_cast<const char*>(u.data()),u.size()};}
bool ValidFolder(const path& p){std::error_code e;return !p.empty()&&is_regular_file(p/"exefs"/"main",e);}
bool ValidOption(const std::string& k,const std::string& v){
    for(const auto& opt:options)if(k==opt.key)for(const auto& c:opt.values)if(v==c.value)return true;
    return false;
}
void Add(HMENU m,UINT id,const wchar_t* title,bool checked=false){
    AppendMenuW(m,MF_STRING|(checked?MF_CHECKED:0),id,title);
}
UINT Popup(HWND owner,HMENU m){
    RECT r{};GetWindowRect(owner,&r);
    SetForegroundWindow(owner);
    const UINT result=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NONOTIFY,
        r.left+std::max<LONG>(12,(r.right-r.left)/3),r.top+std::max<LONG>(32,(r.bottom-r.top)/4),
        0,owner,nullptr);
    DestroyMenu(m);return result;
}
void Saved(HWND owner,const DesktopSettings& s){
    if(!s.Save())MessageBoxW(owner,L"Could not save desktop preferences.",L"DSRM Desktop",MB_OK|MB_ICONWARNING);
}
struct LaunchState {DesktopSettings* settings;bool play=false;};
LRESULT CALLBACK LauncherProc(HWND w,UINT m,WPARAM wp,LPARAM lp){
    if(m==WM_NCCREATE){
        auto* c=reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(c->lpCreateParams));
    }
    auto* st=reinterpret_cast<LaunchState*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(m==DM_GETDEFID)return MAKELRESULT(101,DC_HASDEFID);
    if(m==WM_COMMAND&&st){
        switch(LOWORD(wp)){
        case 101:
            if(!ValidFolder(st->settings->directory)&&!st->settings->PickFolder(w))return 0;
            st->play=true;Saved(w,*st->settings);DestroyWindow(w);return 0;
        case 102:
            if(st->settings->PickFolder(w)){
                SetDlgItemTextW(w,100,st->settings->directory.c_str());Saved(w,*st->settings);
            }return 0;
        case 103:st->settings->Graphics(w,false);return 0;
        case 104:st->settings->Controls(w);return 0;
        case IDCANCEL:return 0;
        case 105:DestroyWindow(w);return 0;
        case 106:ShowLobbyDirectory(w);return 0;
        }
    }
    if(m==WM_CLOSE){DestroyWindow(w);return 0;}
    return DefWindowProcW(w,m,wp,lp);
}
}
void DesktopSettings::Load(const std::filesystem::path& root){
    file=root/"desktop.ini";std::ifstream in(file,std::ios::binary);
    std::string line;
    while(std::getline(in,line)){
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        const auto n=line.find('=');if(n==std::string::npos)continue;
        const auto k=line.substr(0,n),v=line.substr(n+1);
        if(k=="directory"){try{directory=u8path(v);}catch(...){}}
        else if(k=="sensitivity")sensitivity=std::clamp(std::atoi(v.c_str()),25,400);
        else if(k=="fps")fps=v=="30"?30:60;
        else if(k=="window_height"){const int h=std::atoi(v.c_str());if(h==540||h==720||h==900||h==1080)window_height=h;}
        else if(k=="invert")invert=v=="1";
        else if(k=="swap")swap=v=="1";
        else if(k=="fullscreen")fullscreen=v=="1";
        else if(k=="show_fps")show_fps=v=="1";
        else if(ValidOption(k,v))graphics[k]=v;
    }
}
bool DesktopSettings::Save() const{
    auto temp=file;temp+=L".tmp";
    std::ofstream out(temp,std::ios::binary|std::ios::trunc);
    out<<"directory="<<Utf8(directory)<<"\nsensitivity="<<sensitivity<<"\nfps="<<fps
        <<"\nwindow_height="<<window_height<<"\ninvert="<<invert<<"\nswap="<<swap<<"\nfullscreen="<<fullscreen<<"\nshow_fps="<<show_fps<<"\n";
    for(const auto& [k,v]:graphics)if(ValidOption(k,v))out<<k<<'='<<v<<'\n';
    out.close();if(!out)return false;
    return MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
}
void DesktopSettings::Apply(RuntimeConfig& cfg) const{
    cfg.target_fps=fps;cfg.fsr_half=false; // desktop full precision; same shaders as mobile
    for(const auto& [k,v]:graphics)if(ValidOption(k,v)){
        if(k=="render_percent")cfg.render_scale=std::atoi(v.c_str())/100.f;
        else if(k=="processing_height")cfg.screen_height=std::atoi(v.c_str());
        else if(k=="shadow_quality")cfg.shadow_quality=std::atoi(v.c_str());
        else if(k=="async_pipelines")cfg.async_pipelines=v=="1";
        else enhanced_rendering::ApplySetting(cfg,k,v);
    }
}
bool DesktopSettings::PickFolder(HWND owner){
    // Modern COM shell picker returns an allocated full Unicode path rather
    // than forcing the selected folder through a fixed MAX_PATH buffer.
    IFileOpenDialog* dialog=nullptr;
    if(SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,
                                 IID_IFileOpenDialog,reinterpret_cast<void**>(&dialog)))&&dialog){
        struct Release {IFileOpenDialog* p;~Release(){p->Release();}} release{dialog};
        FILEOPENDIALOGOPTIONS options{};
        if(FAILED(dialog->GetOptions(&options))||
           FAILED(dialog->SetOptions(static_cast<FILEOPENDIALOGOPTIONS>(options|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST))))return false;
        dialog->SetTitle(L"Select local game directory containing exefs/main");
        if(!directory.empty()){
            IShellItem* initial=nullptr;
            if(SUCCEEDED(SHCreateItemFromParsingName(directory.c_str(),nullptr,IID_IShellItem,
                                                     reinterpret_cast<void**>(&initial)))&&initial){
                dialog->SetFolder(initial);initial->Release();
            }
        }
        if(FAILED(dialog->Show(owner)))return false;
        IShellItem* item=nullptr;
        if(FAILED(dialog->GetResult(&item))||!item)return false;
        PWSTR selected=nullptr;
        const HRESULT hr=item->GetDisplayName(SIGDN_FILESYSPATH,&selected);
        item->Release();
        std::filesystem::path folder;
        if(SUCCEEDED(hr)&&selected)folder=selected;
        CoTaskMemFree(selected);
        if(!ValidFolder(folder)){
            MessageBoxW(owner,L"Select a folder containing exefs/main. No game data is included.",L"DSRM Desktop",MB_ICONWARNING);return false;
        }
        directory=std::move(folder);return true;
    }
    // Legacy Shell fallback only if the modern COM dialog is unavailable.
    BROWSEINFOW bi{};bi.hwndOwner=owner;bi.lpszTitle=L"Select your local game directory containing exefs/main";
    bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE|BIF_EDITBOX;
    PIDLIST_ABSOLUTE id=SHBrowseForFolderW(&bi);
    if(!id)return false;
    wchar_t p[MAX_PATH]{};bool ok=SHGetPathFromIDListW(id,p)!=FALSE;CoTaskMemFree(id);
    if(!ok||!ValidFolder(p)){MessageBoxW(owner,L"Select a folder containing exefs/main. No game data is included.",L"DSRM Desktop",MB_ICONWARNING);return false;}
    directory=p;return true;
}
bool DesktopSettings::Launch(){
    dpi::ScopedDialog dialog_dpi;
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=LauncherProc;
    wc.lpszClassName=L"DSRMLauncher";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);RegisterClassW(&wc);
    LaunchState state{this};
    HWND w=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"DSRM Desktop",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,
        CW_USEDEFAULT,CW_USEDEFAULT,530,292,nullptr,nullptr,wc.hInstance,&state);
    if(!w)return false;
    bool controls_ok=true;
    auto child=[&](const wchar_t* cls,const wchar_t* name,DWORD style,int x,int y,int width,int height,int id){
        HWND c=CreateWindowW(cls,name,WS_CHILD|WS_VISIBLE|style,x,y,width,height,w,reinterpret_cast<HMENU>(INT_PTR(id)),wc.hInstance,nullptr);
        if(c)SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
        else controls_ok=false;
    };
    child(L"STATIC",L"Local game folder",0,18,14,480,22,0);
    child(L"EDIT",directory.c_str(),ES_READONLY|WS_BORDER|ES_AUTOHSCROLL,18,38,480,26,100);
    child(L"BUTTON",L"Choose folder",WS_TABSTOP,18,78,150,34,102);
    child(L"BUTTON",L"Graphics",WS_TABSTOP,184,78,150,34,103);
    child(L"BUTTON",L"Controls",WS_TABSTOP,348,78,150,34,104);
    child(L"BUTTON",L"Play",WS_TABSTOP|BS_DEFPUSHBUTTON,18,130,316,44,101);
    child(L"BUTTON",L"Exit",WS_TABSTOP,348,130,150,44,105);
    child(L"BUTTON",L"Online worlds / F7",WS_TABSTOP,18,186,480,32,106);
    if(!controls_ok){DestroyWindow(w);return false;}
    ShowWindow(w,SW_SHOW);UpdateWindow(w);SetFocus(GetDlgItem(w,101));
    MSG msg{};while(IsWindow(w)){
        int r=GetMessageW(&msg,nullptr,0,0);if(r<=0){if(IsWindow(w))DestroyWindow(w);return false;}
        if(msg.message==WM_KEYDOWN&&msg.wParam==VK_F7&&!(msg.lParam&(1ll<<30))){ShowLobbyDirectory(w);continue;}
        if(!IsDialogMessageW(w,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    }
    return state.play;
}
void DesktopSettings::Graphics(HWND owner,bool live){
    HMENU m=CreatePopupMenu();
    if(!m)return;
    struct Target {const Option* option;const Choice* choice;};
    std::map<UINT,Target> targets;UINT id=100;
    HMENU category=nullptr;std::wstring category_name;
    for(const auto& opt:options){
        if(category_name!=opt.category){
            category=CreatePopupMenu();if(!category){DestroyMenu(m);return;}
            category_name=opt.category;
            AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(category),opt.category);
        }
        HMENU sub=CreatePopupMenu();if(!sub){DestroyMenu(m);return;}
        auto it=graphics.find(opt.key);std::string value=it==graphics.end()?opt.def:it->second;
        for(const auto& c:opt.values){Add(sub,id,c.title,value==c.value);targets[id++]={&opt,&c};}
        AppendMenuW(category,MF_POPUP,reinterpret_cast<UINT_PTR>(sub),opt.title);
    }
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    HMENU size_menu=CreatePopupMenu();
    constexpr int heights[]={540,720,900,1080};
    if(size_menu){
        for(UINT i=0;i<4;++i){
            const auto label=std::to_wstring(heights[i]*16/9)+L" x "+std::to_wstring(heights[i]);
            Add(size_menu,60+i,label.c_str(),window_height==heights[i]);
        }
        AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(size_menu),L"Windowed output size");
    }
    Add(m,50,L"30 FPS (next launch)",fps==30);Add(m,51,L"60 FPS (next launch)",fps==60);
    UINT selected=Popup(owner,m);
    if(selected==50||selected==51){fps=selected==50?30:60;Saved(owner,*this);return;}
    if(selected>=60&&selected<64){window_height=heights[selected-60];Saved(owner,*this);return;}
    auto it=targets.find(selected);if(it==targets.end())return;
    const auto [opt,c]=it->second;
    if(live&&opt->live&&!enhanced_rendering::QueueSetting(opt->key,c->value)){
        MessageBoxW(owner,L"This graphics setting could not be queued.",L"DSRM Desktop",MB_OK|MB_ICONWARNING);return;
    }
    graphics[opt->key]=c->value;Saved(owner,*this);
}
void DesktopSettings::Controls(HWND owner){
    HMENU m=CreatePopupMenu();if(!m)return;
    Add(m,100,L"Key bindings / help");
    HMENU sub=CreatePopupMenu();int speeds[]={25,50,75,100,125,150,200,300,400};
    for(int i=0;i<9;++i){std::wstring label=std::to_wstring(speeds[i])+L"%";Add(sub,200+i,label.c_str(),sensitivity==speeds[i]);}
    AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(sub),L"Mouse sensitivity");
    Add(m,101,L"Invert mouse Y",invert);Add(m,102,L"Swap confirm / dodge buttons",swap);
    UINT chosen=Popup(owner,m);
    if(chosen==100){
        MessageBoxW(owner,L"WASD: move | Alt: walk\nMouse: camera | Q / middle click: lock on\nSpace: dodge / sprint (hold)\nLMB: attack | Shift+LMB: heavy attack\nRMB: guard | Shift/Ctrl+RMB: parry or left skill\nE: interact | R: use item | F: change grip\nArrows: equipment | G: gestures | C: left stick click\nEsc: game menu | Enter/E: confirm | Backspace/Space: back\n\nF1 launcher | F2 graphics | F3 FPS title | F4 controls\nF5 saves | F6 logs | F7 online worlds (directory only)\nF10 release/capture mouse | F11 fullscreen",
            L"Desktop controls",MB_OK|MB_ICONINFORMATION);return;
    }
    if(chosen>=200&&chosen<=208)sensitivity=speeds[chosen-200];
    else if(chosen==101)invert=!invert;else if(chosen==102)swap=!swap;else return;
    Saved(owner,*this);
}
QuickAction QuickMenu(HWND owner){
    HMENU m=CreatePopupMenu();if(!m)return Resume;
    Add(m,Resume+10,L"Resume");Add(m,Graphics+10,L"Graphics        F2");
    Add(m,Controls+10,L"Controls         F4");Add(m,Fps+10,L"Toggle FPS     F3");
    Add(m,Fullscreen+10,L"Fullscreen      F11");AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    Add(m,Saves+10,L"Local saves      F5");Add(m,Logs+10,L"Logs               F6");Add(m,Lobby+10,L"Online worlds    F7");Add(m,Exit+10,L"Exit");
    UINT id=Popup(owner,m);return id>=10&&id<=18?QuickAction(id-10):Resume;
}
void OpenFolder(HWND owner,const std::filesystem::path& path){
    if(reinterpret_cast<INT_PTR>(ShellExecuteW(owner,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
        MessageBoxW(owner,L"Could not open the folder.",L"DSRM Desktop",MB_OK|MB_ICONWARNING);
}
void ResizeWindowClient(HWND w,int height){
    if(!w||IsZoomed(w)||IsIconic(w))return;
    MONITORINFO mi{sizeof(mi)};
    if(!GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&mi))return;
    RECT border{0,0,0,0};
    const auto style=DWORD(GetWindowLongPtrW(w,GWL_STYLE));
    const auto ex=DWORD(GetWindowLongPtrW(w,GWL_EXSTYLE));
    if(!dpi::AdjustFrame(w,&border,style,ex))return;
    const int extra_w=border.right-border.left,extra_h=border.bottom-border.top;
    const int max_w=int(mi.rcWork.right-mi.rcWork.left)-extra_w;
    const int max_h=int(mi.rcWork.bottom-mi.rcWork.top)-extra_h;
    height=std::min({height,max_h,max_w*9/16});
    if(height<=0)return;
    const int width=height*16/9+extra_w,outer_h=height+extra_h;
    RECT old{};
    if(!GetWindowRect(w,&old))return;
    const int x=std::clamp(int(old.left+(old.right-old.left-width)/2),int(mi.rcWork.left),int(mi.rcWork.right)-width);
    const int y=std::clamp(int(old.top+(old.bottom-old.top-outer_h)/2),int(mi.rcWork.top),int(mi.rcWork.bottom)-outer_h);
    SetWindowPos(w,nullptr,x,y,width,outer_h,SWP_NOZORDER|SWP_NOACTIVATE);
}
void Borderless::Set(HWND w,bool enabled){
    if(enabled==active_)return;
    if(enabled){
        style_=GetWindowLongPtrW(w,GWL_STYLE);placement_.length=sizeof(placement_);
        MONITORINFO mi{sizeof(mi)};
        if(!GetWindowPlacement(w,&placement_)||!GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&mi))return;
        SetWindowLongPtrW(w,GWL_STYLE,(style_&~WS_OVERLAPPEDWINDOW)|WS_POPUP);
        SetWindowPos(w,HWND_TOP,mi.rcMonitor.left,mi.rcMonitor.top,mi.rcMonitor.right-mi.rcMonitor.left,mi.rcMonitor.bottom-mi.rcMonitor.top,SWP_FRAMECHANGED|SWP_NOOWNERZORDER);
    }else{
        SetWindowLongPtrW(w,GWL_STYLE,style_);SetWindowPlacement(w,&placement_);
        SetWindowPos(w,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER);
    }
    active_=enabled;
}
}
