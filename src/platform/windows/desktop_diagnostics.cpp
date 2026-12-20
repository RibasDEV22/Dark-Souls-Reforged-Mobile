#include "common/crash.h"
#include "common/profiler.h"
#include "common/log.h"
#include "platform/graphics_host.h"
#include <windows.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace dsr {
int64_t MonotonicNs(){return std::chrono::duration_cast<std::chrono::nanoseconds>(
    std::chrono::steady_clock::now().time_since_epoch()).count();}
namespace {
std::atomic<uintptr_t> module_base{0};std::atomic<size_t> module_size{0};
std::mutex note_lock;
std::string note_path,note_text;
int64_t note_until=0;
LONG WINAPI OnCrash(EXCEPTION_POINTERS* ptr){
    if(!ptr||!ptr->ExceptionRecord)return EXCEPTION_CONTINUE_SEARCH;
    auto& e=*ptr->ExceptionRecord;
    char msg[256];
    const auto address=uintptr_t(e.ExceptionAddress);const auto base=module_base.load();
    int n=std::snprintf(msg,sizeof msg,"DSRM Windows crash: exception 0x%08lx (PC %p, thread %lu, guest module %p+%zu)\r\n",
        (unsigned long)e.ExceptionCode,e.ExceptionAddress,(unsigned long)GetCurrentThreadId(),
        reinterpret_cast<void*>(base),module_size.load());
    if(n>0){DWORD written;WriteFile(GetStdHandle(STD_ERROR_HANDLE),msg,DWORD(std::min<int>(n,sizeof msg-1)),&written,nullptr);
        if(LogFileFd()>=0)_write(LogFileFd(),msg,unsigned(std::min<int>(n,sizeof msg-1)));}
    if(note_lock.try_lock()){
        if(note_until>MonotonicNs()&&!note_path.empty()){
            if(FILE* f=std::fopen(note_path.c_str(),"wb")){std::fwrite(note_text.data(),1,note_text.size(),f);std::fclose(f);}
        }
        note_lock.unlock();
    }
    (void)address;
    return EXCEPTION_CONTINUE_SEARCH;
}
}
void InstallCrashHandler(){SetUnhandledExceptionFilter(OnCrash);}
void RegisterCrashModule(const char*,uintptr_t b,size_t n){module_base=b;module_size=n;}
void SetCrashNote(const char* path,const char* text,size_t len,int64_t until){
    std::lock_guard lock(note_lock);note_path=path?path:"";note_text.assign(text?text:"",text?std::min<size_t>(len,4096):0);note_until=until;
}
void ClearCrashNote(){std::lock_guard lock(note_lock);note_until=0;note_path.clear();note_text.clear();}
}
namespace dsr::profiler {
namespace {
struct Span{std::string who,what;uintptr_t where;int64_t from,to;};
struct Thread{HANDLE handle;DWORD id;std::string name;uint64_t cpu=0;};
struct State{std::atomic<bool> on{false};std::atomic<void(*)()> hook{nullptr};std::mutex lock;std::deque<Span> spans;std::vector<Thread> threads;};
State& S(){static auto* s=new State;return *s;}
uint64_t Ticks(FILETIME t){return (uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;}
void Reporter(){
    auto& s=S();for(;;){
        std::this_thread::sleep_for(std::chrono::seconds(10));
        {std::lock_guard guard(s.lock);
         for(auto it=s.threads.begin();it!=s.threads.end();){
            if(WaitForSingleObject(it->handle,0)==WAIT_OBJECT_0){CloseHandle(it->handle);it=s.threads.erase(it);continue;}
            FILETIME creation{},exit{},kernel{},user{};
            if(GetThreadTimes(it->handle,&creation,&exit,&kernel,&user)){
                uint64_t cpu=Ticks(kernel)+Ticks(user);
                if(it->cpu&&cpu>=it->cpu)LOGI("profile","%s: %.1f ms CPU / 10s",it->name.c_str(),double(cpu-it->cpu)/10000);
                it->cpu=cpu;
            }++it;
         }}
        if(auto hook=s.hook.load())hook();
    }
}
}
bool Enabled(){return S().on.load();}
void Enable(){if(!S().on.exchange(true)){std::thread(Reporter).detach();LOGI("profile","Win64 thread CPU and wait-span diagnostics enabled");}}
void RegisterCurrentThread(const char* name){
    auto& s=S();if(!s.on)return;DWORD id=GetCurrentThreadId();
    std::lock_guard lock(s.lock);
    for(auto& t:s.threads)if(t.id==id)return;
    HANDLE h=nullptr;if(DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),&h,THREAD_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,0))
        s.threads.push_back({h,id,name?name:"guest",0});
}
void NoteBlockedSpan(const char* who,const char* what,uintptr_t where,int64_t from,int64_t to){
    auto& s=S();if(!s.on)return;
    std::lock_guard lock(s.lock);if(s.spans.size()==4096)s.spans.pop_front();
    s.spans.push_back({who?who:"?",what?what:"?",where,from,to});
}
void NoteSlowFrame(int64_t from,int64_t to,double ms,const char* what){
    auto& s=S();if(!s.on)return;std::lock_guard lock(s.lock);size_t count=0;
    LOGI("profile","%s %.2f ms",what?what:"slow frame",ms);
    for(auto it=s.spans.rbegin();it!=s.spans.rend()&&count<6;++it)if(it->to>=from&&it->from<=to){
        LOGI("profile","  %s: %s (%.2f ms) pc=%p",it->who.c_str(),it->what.c_str(),(it->to-it->from)/1e6,reinterpret_cast<void*>(it->where));++count;
    }
}
void SetReportHook(void (*hook)()){S().hook.store(hook);}
}
