#include "platform/windows/desktop_lobby.h"
#include "platform/windows/window_dpi.h"
#include "platform/windows/posix_files.h"
#include <winhttp.h>
#include <boost/json/src.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <atomic>
#include <chrono>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#ifndef DSR_DESKTOP_BUILD_ID
#define DSR_DESKTOP_BUILD_ID "desktop-local"
#endif

namespace dsr::desktop {
namespace {
constexpr wchar_t kHost[]=L"dsrm-server.onrender.com";
constexpr wchar_t kEndpoint[]=L"/v1/lobby";
constexpr size_t kMaxFrame=65536, kMaxRooms=256;
constexpr UINT_PTR kPollTimer=1;
constexpr int kOutput=201, kRefresh=202;
std::atomic<bool> g_busy{false};
namespace json=boost::json;
struct Http {
    HINTERNET h=nullptr;
    explicit Http(HINTERNET handle=nullptr):h(handle){}
    ~Http(){Reset();}
    Http(const Http&)=delete;Http& operator=(const Http&)=delete;
    void Reset(){if(h){WinHttpCloseHandle(h);h=nullptr;}}
    explicit operator bool()const{return h!=nullptr;}
};
struct Lookup {
    std::atomic<bool> cancelled{false},ready{false};
    std::wstring result;
};
std::wstring Error(const wchar_t* step,DWORD code){
    return std::wstring(L"Could not load the online directory (")+step+L", Windows error "+std::to_wstring(code)+L").\r\nTry refreshing later.";
}
std::string Str(const json::object& o,boost::json::string_view key){
    if(auto* v=o.if_contains(key);v&&v->is_string()){
        const auto& s=v->as_string();return {s.data(),s.size()};
    }
    return {};
}
int Number(const json::object& o,boost::json::string_view key,int lo,int hi){
    auto* v=o.if_contains(key);
    if(!v)return -1;
    if(v->is_int64()){const auto n=v->as_int64();if(n>=lo&&n<=hi)return int(n);}
    if(v->is_uint64()){const auto n=v->as_uint64();if(n>=uint64_t(lo)&&n<=uint64_t(hi))return int(n);}
    return -1;
}
bool Bool(const json::object& o,boost::json::string_view key){auto* v=o.if_contains(key);return v&&v->is_bool()&&v->as_bool();}
std::wstring DisplayName(const std::string& name){
    auto s=files::Wide(name.c_str());
    for(auto& c:s)if(c<32||c==127||(c>=0x202a&&c<=0x202e)||(c>=0x2066&&c<=0x2069))c=L' ';
    if(s.size()>80)s.resize(80);
    return s.empty()?L"(unnamed)":s;
}
std::wstring Snapshot(const json::array& entries,int online){
    std::wostringstream result;
    if(online>=0)result<<L"Server online · "<<online<<L" connected (includes this viewer)\r\n";
    else result<<L"Server online · presence unavailable\r\n";
    result<<L"Public worlds: "<<entries.size()<<L"\r\n\r\n";
    if(entries.empty())result<<L"No public worlds are currently listed.\r\n";
    size_t shown=0;
    for(const auto& entry:entries){
        if(!entry.is_object())continue;
        const auto& o=entry.as_object();
        const int count=Number(o,"count",0,6),limit=Number(o,"limit",1,6);
        const bool world=Bool(o,"worldInvasion");
        result<<DisplayName(Str(o,"name"));
        if(count>=0&&limit>=0&&count<=limit)result<<L"  ["<<count<<L"/"<<limit<<L"]";
        if(world)result<<L"  · invasion-only offer";
        const auto build=Str(o,"build");
        if(build!=DSR_DESKTOP_BUILD_ID)result<<L"  · different build";
        result<<L"\r\n";
        ++shown;
    }
    if(!shown&&!entries.empty())result<<L"No valid entries in the received snapshot.\r\n";
    result<<L"\r\nDirectory only. Joining, hosting and voice/text sessions require the desktop Nexus gameplay transport.";
    return result.str();
}
std::wstring ReadDirectory(const Lookup& control){
    if(control.cancelled.load())return L"Cancelled.";
    Http session(WinHttpOpen(L"DSRM Desktop Directory/1",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                            WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if(!session)return Error(L"session",GetLastError());
    // All TLS certificate and hostname verification remains enabled.
    if(!WinHttpSetTimeouts(session.h,8000,8000,8000,8000))return Error(L"timeouts",GetLastError());
    Http connection(WinHttpConnect(session.h,kHost,INTERNET_DEFAULT_HTTPS_PORT,0));
    if(!connection)return Error(L"connect",GetLastError());
    Http request(WinHttpOpenRequest(connection.h,L"GET",kEndpoint,nullptr,WINHTTP_NO_REFERER,
                                   WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE));
    if(!request)return Error(L"request",GetLastError());
    DWORD redirect=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if(!WinHttpSetOption(request.h,WINHTTP_OPTION_REDIRECT_POLICY,&redirect,sizeof redirect)||
       !WinHttpSetOption(request.h,WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET,nullptr,0))
        return Error(L"WebSocket options",GetLastError());
    if(control.cancelled.load())return L"Cancelled.";
    if(!WinHttpSendRequest(request.h,WINHTTP_NO_ADDITIONAL_HEADERS,0,WINHTTP_NO_REQUEST_DATA,0,0,0)||
       !WinHttpReceiveResponse(request.h,nullptr))return Error(L"handshake",GetLastError());
    DWORD status=0,size=sizeof status;
    if(!WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX))
        return Error(L"HTTP status",GetLastError());
    if(status!=101)return L"Server did not accept the WebSocket (HTTP "+std::to_wstring(status)+L").";
    Http socket(WinHttpWebSocketCompleteUpgrade(request.h,0));
    if(!socket)return Error(L"upgrade",GetLastError());
    request.Reset();
    // The server's documented base hello is sufficient for a directory.
    // Never impersonate a mobile build or advertise unimplemented capabilities.
    const json::object hello{{"type","hello"},{"v",1},{"build",DSR_DESKTOP_BUILD_ID}};
    auto wire=json::serialize(hello);
    DWORD err=WinHttpWebSocketSend(socket.h,WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,wire.data(),DWORD(wire.size()));
    if(err!=NO_ERROR)return Error(L"hello",err);
    bool welcome=false,has_rooms=false;
    json::array rooms;
    int online=-1;
    std::string message;
    std::array<char,4096> buffer{};
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    // Bound total frames, data, fragment continuation and wall-clock work.
    for(unsigned reads=0;reads<256&&std::chrono::steady_clock::now()<deadline&&!control.cancelled.load();++reads){
        DWORD n=0;WINHTTP_WEB_SOCKET_BUFFER_TYPE type{};
        err=WinHttpWebSocketReceive(socket.h,buffer.data(),DWORD(buffer.size()),&n,&type);
        if(err!=NO_ERROR){if(has_rooms)return Snapshot(rooms,online);return Error(L"receive",err);}
        if(type==WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE)break;
        if(type!=WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE&&type!=WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE)
            return L"Unexpected non-text lobby message.";
        if(n>buffer.size()||n>kMaxFrame-message.size())return L"Server directory exceeds the supported message limit.";
        message.append(buffer.data(),n);
        if(type==WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE)continue;
        boost::system::error_code parse_error;
        json::parse_options options;options.max_depth=16;
        auto parsed=json::parse(message,parse_error,{},options);
        message.clear();
        if(parse_error||!parsed.is_object())return L"Invalid lobby response.";
        const auto& obj=parsed.as_object();
        const auto kind=Str(obj,"type");
        if(kind=="error"&&Str(obj,"code")=="version")return L"Server protocol is incompatible with this desktop build.";
        if(kind=="welcome"){
            if(welcome||Number(obj,"v",1,1)!=1)return L"Incompatible lobby handshake.";
            welcome=true;
        }else if(welcome&&kind=="rooms"){
            const auto* list=obj.if_contains("rooms");
            if(!list||!list->is_array()||list->as_array().size()>kMaxRooms)return L"Invalid or oversized room directory.";
            rooms=list->as_array();has_rooms=true;
        }else if(welcome&&kind=="presence"){
            online=Number(obj,"online",0,1000000);
        }
        if(has_rooms&&online>=0)return Snapshot(rooms,online);
    }
    if(control.cancelled.load())return L"Cancelled.";
    return has_rooms?Snapshot(rooms,online):L"No complete directory received from the server. Try refreshing later.";
}
struct Dialog {
    HWND output=nullptr,refresh=nullptr;
    std::shared_ptr<Lookup> request;
    void Start(){
        if(request&&!request->ready.load(std::memory_order_acquire))return;
        if(g_busy.exchange(true)){
            SetWindowTextW(output,L"A previous directory request is still finishing. Try Refresh shortly.");return;
        }
        auto next=std::make_shared<Lookup>();request=next;
        SetWindowTextW(output,L"Connecting to the global directory…");
        EnableWindow(refresh,FALSE);
        try{
            std::thread([next]{
                try{next->result=ReadDirectory(*next);}
                catch(...){next->result=L"Could not read the server directory.";}
                next->ready.store(true,std::memory_order_release);
                g_busy.store(false);
            }).detach();
        }catch(...){
            next->result=L"Could not start directory request.";next->ready.store(true,std::memory_order_release);g_busy.store(false);
        }
    }
    void Poll(){
        if(!request||!request->ready.load(std::memory_order_acquire))return;
        SetWindowTextW(output,request->result.c_str());EnableWindow(refresh,TRUE);request.reset();
    }
    ~Dialog(){if(request)request->cancelled.store(true);}
};
LRESULT CALLBACK Proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_NCCREATE){
        auto* create=reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* state=reinterpret_cast<Dialog*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(msg==DM_GETDEFID)return MAKELRESULT(IDCANCEL,DC_HASDEFID);
    if(state){
        if(msg==WM_TIMER&&wp==kPollTimer){state->Poll();return 0;}
        if(msg==WM_COMMAND&&LOWORD(wp)==kRefresh){state->Start();return 0;}
        if(msg==WM_COMMAND&&LOWORD(wp)==IDCANCEL){DestroyWindow(w);return 0;}
    }
    if(msg==WM_CLOSE){DestroyWindow(w);return 0;}
    if(msg==WM_DESTROY){KillTimer(w,kPollTimer);return 0;}
    return DefWindowProcW(w,msg,wp,lp);
}
}
void ShowLobbyDirectory(HWND owner){
    dpi::ScopedDialog dialog_dpi;
    Dialog state;
    WNDCLASSW wc{};
    wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=Proc;
    wc.lpszClassName=L"DSRMDesktopLobbyDirectory";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);RegisterClassW(&wc);
    HWND window=CreateWindowExW(WS_EX_DLGMODALFRAME|WS_EX_CONTROLPARENT,wc.lpszClassName,L"Online worlds — DSRM Desktop",
        WS_POPUP|WS_CAPTION|WS_SYSMENU,CW_USEDEFAULT,CW_USEDEFAULT,620,440,owner,nullptr,wc.hInstance,&state);
    if(!window)return;
    auto child=[&](const wchar_t* cls,const wchar_t* name,DWORD style,int x,int y,int width,int height,int id){
        HWND c=CreateWindowW(cls,name,WS_CHILD|WS_VISIBLE|style,x,y,width,height,window,
                             reinterpret_cast<HMENU>(INT_PTR(id)),wc.hInstance,nullptr);
        if(c)SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
        return c;
    };
    state.output=child(L"EDIT",L"",WS_BORDER|WS_VSCROLL|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_TABSTOP,12,12,580,326,kOutput);
    state.refresh=child(L"BUTTON",L"Refresh",WS_TABSTOP,388,350,96,32,kRefresh);
    HWND close=child(L"BUTTON",L"Close",WS_TABSTOP|BS_DEFPUSHBUTTON,496,350,96,32,IDCANCEL);
    if(!state.output||!state.refresh||!close||!SetTimer(window,kPollTimer,100,nullptr)){DestroyWindow(window);return;}
    EnableWindow(owner,FALSE);ShowWindow(window,SW_SHOW);SetFocus(close);
    state.Start();
    MSG msg{};
    while(IsWindow(window)){
        const int r=GetMessageW(&msg,nullptr,0,0);
        if(r<=0){
            if(IsWindow(window))DestroyWindow(window);
            if(r==0)PostQuitMessage(int(msg.wParam));
            break;
        }
        if(!IsDialogMessageW(window,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    }
    EnableWindow(owner,TRUE);SetForegroundWindow(owner);
}
}
