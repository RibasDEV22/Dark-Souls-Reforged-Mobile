#include "platform/windows/desktop_launcher.h"
#include "platform/windows/desktop_lobby.h"
#include "runtime/runtime.h"
#include "hle/nvn/enhanced_rendering/live_settings.h"
#include <shlobj.h>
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
struct Option {const wchar_t* title;const char* key;const char* def;std::initializer_list<Choice> values;};
const std::initializer_list<Choice> onoff={{L"Off","0"},{L"On","1"}};
const std::initializer_list<Choice> qualities={{L"Off","0"},{L"Low","1"},{L"Medium","2"},{L"High","3"}};
const Option options[]={
    {L"Enhanced post-processing","enhanced_post_fx","1",onoff},
    {L"Enhanced ambient occlusion","enhanced_ao","1",onoff},
    {L"Enhanced depth of field","enhanced_dof","1",onoff},
    {L"Enhanced bloom","enhanced_bloom","1",onoff},
    {L"Enhanced motion blur","enhanced_motion_blur","1",qualities},
    {L"Vesper Water","enhanced_water","0",onoff},
    {L"Water quality","enhanced_water_quality","1",{{L"Low","0"},{L"Medium","1"},{L"High","2"},{L"Ultra","3"}}},
    {L"Enhanced anti-aliasing","fxaa","0",qualities},
    {L"FSR upscaling","fsr","0",onoff},
    {L"Enhanced spatial reconstruction","esr_quality","0",{{L"Off","0"},{L"Low","1"},{L"Medium","2"},{L"High","3"},{L"Ultra","4"}}},
    {L"Enhanced frame generation","native_frame_repeat","0",onoff},
    {L"Enhanced culling","skip_hidden","0",{{L"Off","0"},{L"Adaptive","1"},{L"Performance","2"}}},
    {L"Presentation","present_mode","fifo",{{L"VSync / FIFO","fifo"},{L"Mailbox (if supported)","mailbox"}}},
    {L"Low latency","low_latency","0",onoff}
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
        <<"\ninvert="<<invert<<"\nswap="<<swap<<"\nfullscreen="<<fullscreen<<"\nshow_fps="<<show_fps<<"\n";
    for(const auto& [k,v]:graphics)if(ValidOption(k,v))out<<k<<'='<<v<<'\n';
    out.close();if(!out)return false;
    return MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
}
void DesktopSettings::Apply(RuntimeConfig& cfg) const{
    cfg.target_fps=fps;cfg.fsr_half=false; // desktop full precision; same shaders as mobile
    for(const auto& [k,v]:graphics)if(ValidOption(k,v))enhanced_rendering::ApplySetting(cfg,k,v);
}
bool DesktopSettings::PickFolder(HWND owner){
    BROWSEINFOW bi{};bi.hwndOwner=owner;bi.lpszTitle=L"Select your local game directory containing exefs/main";
    bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE|BIF_EDITBOX;
    PIDLIST_ABSOLUTE id=SHBrowseForFolderW(&bi);
    if(!id)return false;
    wchar_t p[MAX_PATH]{};bool ok=SHGetPathFromIDListW(id,p)!=FALSE;CoTaskMemFree(id);
    if(!ok||!ValidFolder(p)){MessageBoxW(owner,L"Select a folder containing exefs/main. No game data is included.",L"DSRM Desktop",MB_ICONWARNING);return false;}
    directory=p;return true;
}
bool DesktopSettings::Launch(){
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=LauncherProc;
    wc.lpszClassName=L"DSRMLauncher";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);RegisterClassW(&wc);
    LaunchState state{this};
    HWND w=CreateWindowExW(0,wc.lpszClassName,L"DSRM Desktop",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,
        CW_USEDEFAULT,CW_USEDEFAULT,530,292,nullptr,nullptr,wc.hInstance,&state);
    if(!w)return false;
    auto child=[&](const wchar_t* cls,const wchar_t* name,DWORD style,int x,int y,int width,int height,int id){
        HWND c=CreateWindowW(cls,name,WS_CHILD|WS_VISIBLE|style,x,y,width,height,w,reinterpret_cast<HMENU>(INT_PTR(id)),wc.hInstance,nullptr);
        SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    };
    child(L"STATIC",L"Local game folder",0,18,14,480,22,0);
    child(L"EDIT",directory.c_str(),ES_READONLY|WS_BORDER|ES_AUTOHSCROLL,18,38,480,26,100);
    child(L"BUTTON",L"Choose folder",WS_TABSTOP,18,78,150,34,102);
    child(L"BUTTON",L"Graphics",WS_TABSTOP,184,78,150,34,103);
    child(L"BUTTON",L"Controls",WS_TABSTOP,348,78,150,34,104);
    child(L"BUTTON",L"Play",WS_TABSTOP|BS_DEFPUSHBUTTON,18,130,316,44,101);
    child(L"BUTTON",L"Exit",WS_TABSTOP,348,130,150,44,105);
    child(L"BUTTON",L"Online worlds / F7",WS_TABSTOP,18,186,480,32,106);
    ShowWindow(w,SW_SHOW);UpdateWindow(w);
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
    for(const auto& opt:options){
        HMENU sub=CreatePopupMenu();
        auto it=graphics.find(opt.key);std::string value=it==graphics.end()?opt.def:it->second;
        for(const auto& c:opt.values){Add(sub,id,c.title,value==c.value);targets[id++]={&opt,&c};}
        AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(sub),opt.title);
    }
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    Add(m,50,L"30 FPS (next launch)",fps==30);Add(m,51,L"60 FPS (next launch)",fps==60);
    UINT selected=Popup(owner,m);
    if(selected==50||selected==51){fps=selected==50?30:60;Saved(owner,*this);return;}
    auto it=targets.find(selected);if(it==targets.end())return;
    const auto [opt,c]=it->second;
    if(live&&!enhanced_rendering::QueueSetting(opt->key,c->value))return;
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
        MessageBoxW(owner,L"WASD: move | Alt: walk\nMouse: camera | Q / middle click: lock on\nSpace: dodge / sprint (hold)\nLMB: attack | Shift+LMB: heavy attack\nRMB: guard | Shift/Ctrl+RMB: parry or left skill\nE: interact | R: use item | F: change grip\nArrows: equipment | G: gestures | C: left stick click\nEsc: game menu | Enter/E: confirm | Backspace/Space: back\n\nF1 launcher | F2 graphics | F3 FPS title | F4 controls\nF5 saves | F6 logs | F7 online worlds (directory only)\\nF10 release/capture mouse | F11 fullscreen",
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
