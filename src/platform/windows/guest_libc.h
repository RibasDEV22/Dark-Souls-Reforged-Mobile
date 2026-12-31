#pragma once
// Guest libc values differ from Windows LLP64: ARM64 long is 64-bit,
// wchar_t is 32-bit and musl tm includes timezone fields.
#include "common/virtual_memory.h"
#include "platform/windows/posix_files.h"
#include "platform/windows/guest_utf8.h"
#include "hle/os/write_watch.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cstdint>
#include <clocale>
#include <mutex>
#include <string>
#include <cwchar>

namespace dsr::desktop::guest_libc {
struct Tm {
    int32_t sec,min,hour,mday,mon,year,wday,yday,isdst;
    int32_t padding;
    int64_t gmtoff;
    const char* zone;
};
static_assert(sizeof(Tm)==56);
struct SharedBuffer {
    void* p=vm::MapReadWrite(vm::PageSize());
    ~SharedBuffer(){if(p)vm::Unmap(p,vm::PageSize());}
};
inline char* CopyString(const char* value) {
    if(!value)return nullptr;
    thread_local SharedBuffer buffer;
    if(!buffer.p)return nullptr;
    auto* out=static_cast<char*>(buffer.p);
    std::snprintf(out,vm::PageSize(),"%s",value);return out;
}
inline char* Error(int value){return CopyString(std::strerror(value));}
inline char* Env(const char* name){return CopyString(std::getenv(name));}
inline char* Locale(int cat,const char* name){return CopyString(std::setlocale(cat,name));}
inline size_t Wlen(const uint32_t* s){size_t count=0;while(s[count])++count;return count;}
inline int Wncmp(const uint32_t* a,const uint32_t* b,size_t n){
    for(size_t i=0;i<n;++i){if(a[i]!=b[i])return a[i]<b[i]?-1:1;if(!a[i])return 0;}return 0;
}
inline int Wcmp(const uint32_t* a,const uint32_t* b){return Wncmp(a,b,SIZE_MAX);}
inline size_t Wspn(const uint32_t* s,const uint32_t* set){
    size_t n=0;while(s[n]){size_t i=0;while(set[i]&&set[i]!=s[n])++i;if(!set[i])break;++n;}return n;
}
inline uint32_t* Wset(uint32_t* s,uint32_t c,size_t n){std::fill_n(s,n,c);return s;}
// Guest fgetws returns UTF-32 units, not the host CRT's 16-bit wchar_t.
// Decode UTF-8 explicitly from the opaque FILE stream. The CRT still owns
// positioning, buffering and text-mode newline translation.
inline uint32_t* Fgetws(uint32_t* dst,int n,FILE* file){
    if(!dst||!file||n<=0){errno=EINVAL;return nullptr;}
    const uint64_t address=reinterpret_cast<uintptr_t>(dst);
    const size_t capacity=size_t(n);
    if(address%alignof(uint32_t)||capacity>SIZE_MAX/sizeof(uint32_t)||
       !vm::GuestWritable(address,capacity*sizeof(uint32_t))){errno=EFAULT;return nullptr;}
    // Lock the FILE for the complete line, not per byte: readers of the
    // same stream must not interleave UTF-8 continuation bytes.
    struct FileLock {
        FILE* f;explicit FileLock(FILE* p):f(p){_lock_file(f);}
        ~FileLock(){_unlock_file(f);}
    } lock(file);
    uint32_t chunk[256]{};
    size_t used=0,written=0;
    auto flush=[&]{
        if(!used)return true;
        const uint64_t at=address+written*sizeof(uint32_t);
        const size_t bytes=used*sizeof(uint32_t);
        hle::os::WatchBeforeWrite(reinterpret_cast<void*>(uintptr_t(at)),bytes);
        if(!vm::WriteGuest(at,chunk,bytes)){errno=EFAULT;return false;}
        written+=used;used=0;return true;
    };
    while(written+used<capacity-1){
        const int first=_fgetc_nolock(file);
        if(first==EOF){
            if(std::ferror(file)||written+used==0)return nullptr;
            break;
        }
        const size_t bytes=guest_utf8::SequenceBytes(uint8_t(first));
        if(!bytes){errno=EILSEQ;return nullptr;}
        char encoded[4]{char(first),0,0,0};
        for(size_t i=1;i<bytes;++i){
            const int next=_fgetc_nolock(file);
            if(next==EOF){if(!std::ferror(file))errno=EILSEQ;return nullptr;}
            encoded[i]=char(next);
        }
        size_t pos=0;uint32_t cp=0;
        if(!guest_utf8::Next(std::string_view(encoded,bytes),pos,cp)){errno=EILSEQ;return nullptr;}
        chunk[used++]=cp;
        if(used==sizeof(chunk)/sizeof(chunk[0])&&!flush())return nullptr;
        if(cp=='\n')break;
    }
    chunk[used++]=0;
    return flush()?dst:nullptr;
}
inline int64_t Atol(const char* s){return std::strtoll(s,nullptr,10);}
inline int64_t Strtol(const char* s,char** end,int base){return std::strtoll(s,end,base);}
inline uint64_t Strtoul(const char* s,char** end,int base){return std::strtoull(s,end,base);}
inline FILE* OpenFile(const char* path,const char* mode){
    const auto p=files::Wide(path),m=files::Wide(mode);
    if(p.empty()||m.empty()){errno=EINVAL;return nullptr;}
    return _wfopen(p.c_str(),m.c_str());
}
inline int RemoveFile(const char* path){return _wremove(files::Wide(path).c_str());}
inline int RenameFile(const char* a,const char* b){return files::Rename(a,b);}
inline int64_t SeekTell(FILE* f){return _ftelli64(f);}
inline int Seek(FILE* f,int64_t off,int whence){return _fseeki64(f,off,whence);}
inline int64_t Clock(){return int64_t(std::clock())*1000000/CLOCKS_PER_SEC;}
inline std::tm HostTm(const Tm& g){
    std::tm t{};t.tm_sec=g.sec;t.tm_min=g.min;t.tm_hour=g.hour;t.tm_mday=g.mday;
    t.tm_mon=g.mon;t.tm_year=g.year;t.tm_wday=g.wday;t.tm_yday=g.yday;t.tm_isdst=g.isdst;return t;
}
inline void GuestTm(Tm& g,const std::tm& t,int64_t off,const char* zone){
    g={t.tm_sec,t.tm_min,t.tm_hour,t.tm_mday,t.tm_mon,t.tm_year,t.tm_wday,t.tm_yday,t.tm_isdst,0,off,zone};
}
inline Tm* Convert(const int64_t* time,Tm* out,bool local){
    if(!time||!out)return nullptr;
    const time_t value=time_t(*time); std::tm t{};
    if((local?localtime_s(&t,&value):gmtime_s(&t,&value))!=0)return nullptr;
    static char utc[]="UTC";static char local_zone[64]{};
    const char* zone=utc;
    int64_t off=0;
    if(local){
        static std::once_flag once;std::call_once(once,[&]{std::strftime(local_zone,sizeof local_zone,"%Z",&t);vm::ExposeShared(local_zone,sizeof local_zone);});
        zone=local_zone;std::tm copy=t;off=int64_t(_mkgmtime(&copy))-int64_t(value);
    }else vm::ExposeShared(utc,sizeof utc);
    GuestTm(*out,t,off,zone);return out;
}
inline Tm* GmtimeR(const int64_t* t,Tm* out){return Convert(t,out,false);}
inline Tm* LocaltimeR(const int64_t* t,Tm* out){return Convert(t,out,true);}
inline Tm* Gmtime(const int64_t* t){thread_local SharedBuffer b;return GmtimeR(t,static_cast<Tm*>(b.p));}
inline Tm* Localtime(const int64_t* t){thread_local SharedBuffer b;return LocaltimeR(t,static_cast<Tm*>(b.p));}
inline int64_t MakeTime(Tm* t,bool local){if(!t)return -1;std::tm h=HostTm(*t);auto x=local?std::mktime(&h):_mkgmtime(&h);int64_t value=x;if(x!=-1)Convert(&value,t,local);return value;}
inline int64_t Mktime(Tm* t){return MakeTime(t,true);}
inline int64_t Timegm(Tm* t){return MakeTime(t,false);}
inline size_t Strftime(char* dst,size_t n,const char* fmt,const Tm* t){
    if(!t)return 0;auto h=HostTm(*t);return std::strftime(dst,n,fmt,&h);
}
inline std::mutex rng_mutex;
inline uint64_t rng48=0x1234abcd330eULL;
inline void Seed48(int64_t seed){std::lock_guard guard(rng_mutex);rng48=(uint64_t(uint32_t(seed))<<16)|0x330e;}
inline int64_t Rand48(){std::lock_guard guard(rng_mutex);rng48=(rng48*0x5deece66dULL+11)&((1ULL<<48)-1);return rng48>>17;}
}
