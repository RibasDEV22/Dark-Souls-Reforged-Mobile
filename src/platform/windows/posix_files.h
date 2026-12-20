#pragma once
// Native Win64 filesystem adapter for the shared HLE and texture cache.
// Keep positioned I/O 64-bit even though Windows long/off_t can be 32-bit.
#include <windows.h>
#include <io.h>
#include <objbase.h>
#include <vector>
#include <fcntl.h>
#include <sys/stat.h>
#include <direct.h>
#include <unistd.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <utility>
#include <mutex>
#include <filesystem>
#include <string>
#include <thread>
#include <chrono>

namespace dsr::desktop::files {
inline std::wstring Wide(const char* s) {
    if(!s)return {};
    int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,nullptr,0);
    if(!count)return {};
    std::wstring result(size_t(count),L'\0');
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,result.data(),count))return {};
    result.pop_back();return result;
}
inline std::string Narrow(const wchar_t* s) {
    if(!s)return {};
    int count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s,-1,nullptr,0,nullptr,nullptr);
    if(!count)return {};
    std::string result(size_t(count),'\0');
    if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s,-1,result.data(),count,nullptr,nullptr))return {};
    result.pop_back();return result;
}
// The CRT's narrow directory enumeration uses the current ANSI code page,
// not the UTF-8 contract of the shared filesystem.
inline bool ListDirectory(const char* path,std::vector<std::string>& names){
    names.clear();
    auto w=Wide(path);
    if(w.empty()){errno=EINVAL;return false;}
    DWORD attrs=GetFileAttributesW(w.c_str());
    if(attrs==INVALID_FILE_ATTRIBUTES){errno=ENOENT;return false;}
    if(!(attrs&FILE_ATTRIBUTE_DIRECTORY)){errno=ENOTDIR;return false;}
    if(attrs&FILE_ATTRIBUTE_REPARSE_POINT){errno=EACCES;return false;}
    WIN32_FIND_DATAW entry{};
    HANDLE find=FindFirstFileW((std::filesystem::path(w)/L"*").c_str(),&entry);
    if(find==INVALID_HANDLE_VALUE){
        if(GetLastError()==ERROR_FILE_NOT_FOUND)return true;
        errno=EACCES;return false;
    }
    bool ok=true;
    do{
        if(wcscmp(entry.cFileName,L".")==0||wcscmp(entry.cFileName,L"..")==0)continue;
        auto name=Narrow(entry.cFileName);
        if(name.empty()){ok=false;errno=EINVAL;break;}
        names.emplace_back(std::move(name));
    }while(FindNextFileW(find,&entry));
    if(ok&&GetLastError()!=ERROR_NO_MORE_FILES){ok=false;errno=EIO;}
    FindClose(find);
    if(!ok)names.clear();
    return ok;
}
inline char* MakeTempDirectory(char* pattern){
    if(!pattern){errno=EINVAL;return nullptr;}
    size_t n=std::strlen(pattern);
    if(n<6||std::strcmp(pattern+n-6,"XXXXXX")!=0){errno=EINVAL;return nullptr;}
    constexpr char hex[]="0123456789abcdef";
    for(unsigned attempt=0;attempt<128;++attempt){
        GUID id{};
        if(FAILED(CoCreateGuid(&id))){errno=EIO;break;}
        for(size_t i=0;i<6;++i)pattern[n-6+i]=hex[(id.Data1>>(i*4))&15];
        const auto wide=Wide(pattern);
        if(wide.empty()){errno=EINVAL;break;}
        if(CreateDirectoryW(wide.c_str(),nullptr))return pattern;
        const DWORD error=GetLastError();
        if(error!=ERROR_ALREADY_EXISTS&&error!=ERROR_FILE_EXISTS){errno=EACCES;break;}
        errno=EEXIST;
    }
    std::memcpy(pattern+n-6,"XXXXXX",6);return nullptr;
}
inline std::mutex& Lock(int fd){
    static std::array<std::mutex,128> locks;
    return locks[unsigned(fd)%locks.size()];
}
constexpr int kNoFollow=0x10000000, kDirectory=0x20000000;
inline int Open(const char* name,int flags,int mode=0666){
    auto path=Wide(name); if(path.empty()){errno=EINVAL;return -1;}
    if(flags&(kNoFollow|kDirectory)){
        auto attrs=GetFileAttributesW(path.c_str());
        if(attrs==INVALID_FILE_ATTRIBUTES){if(!(flags&O_CREAT)){errno=ENOENT;return -1;}}
        else {
            if((flags&kNoFollow)&&(attrs&FILE_ATTRIBUTE_REPARSE_POINT)){errno=EACCES;return -1;}
            if((flags&kDirectory)&&!(attrs&FILE_ATTRIBUTE_DIRECTORY)){errno=ENOTDIR;return -1;}
        }
    }
    if(flags&kDirectory){errno=ENOTSUP;return -1;}
    return _wopen(path.c_str(),(flags&~(kNoFollow|kDirectory))|_O_BINARY|_O_NOINHERIT,mode);
}
inline ssize_t Positioned(int fd,void* data,size_t bytes,int64_t offset,bool write){
    if(fd<0||offset<0){errno=EINVAL;return -1;}
    std::lock_guard guard(Lock(fd));
    if(_lseeki64(fd,offset,SEEK_SET)<0)return -1;
    const unsigned count=unsigned(std::min<size_t>(bytes,INT_MAX));
    return write?_write(fd,data,count):_read(fd,data,count);
}
inline ssize_t Pread(int fd,void* data,size_t bytes,int64_t off){return Positioned(fd,data,bytes,off,false);}
inline ssize_t Pwrite(int fd,const void* data,size_t bytes,int64_t off){return Positioned(fd,const_cast<void*>(data),bytes,off,true);}
inline int Truncate(int fd,int64_t size){
    if(size<0){errno=EINVAL;return -1;}
    std::lock_guard guard(Lock(fd)); auto r=_chsize_s(fd,size);if(r){errno=r;return -1;}return 0;
}
inline int Flush(int fd){std::lock_guard guard(Lock(fd));return _commit(fd);}
inline int Close(int fd){std::lock_guard guard(Lock(fd));return _close(fd);}
inline int Mkdir(const char* path,int){return _wmkdir(Wide(path).c_str());}
inline int Unlink(const char* path){return _wunlink(Wide(path).c_str());}
inline int Rmdir(const char* path){return _wrmdir(Wide(path).c_str());}
inline int Rename(const char* a,const char* b){return _wrename(Wide(a).c_str(),Wide(b).c_str());}
using Stat=struct _stat64;
inline int PathStat(const char* path,Stat* out){return _wstat64(Wide(path).c_str(),out);}
inline int FdStat(int fd,Stat* out){return _fstat64(fd,out);}
inline int Lstat(const char* path,Stat* out){
    auto w=Wide(path);DWORD attrs=GetFileAttributesW(w.c_str());
    if(attrs==INVALID_FILE_ATTRIBUTES){errno=ENOENT;return -1;}
    if(attrs&FILE_ATTRIBUTE_REPARSE_POINT){errno=EACCES;return -1;}
    return _wstat64(w.c_str(),out);
}
inline bool SameFile(int fd,const char* path){
    auto handle=reinterpret_cast<HANDLE>(_get_osfhandle(fd));
    if(handle==INVALID_HANDLE_VALUE)return false;
    auto other=CreateFileW(Wide(path).c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                           nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(other==INVALID_HANDLE_VALUE)return false;
    BY_HANDLE_FILE_INFORMATION a{},b{};
    bool same=GetFileInformationByHandle(handle,&a)&&GetFileInformationByHandle(other,&b)
        && !(b.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)
        && a.dwVolumeSerialNumber==b.dwVolumeSerialNumber && a.nFileIndexHigh==b.nFileIndexHigh
        && a.nFileIndexLow==b.nFileIndexLow;
    CloseHandle(other);return same;
}
inline int SleepUs(unsigned us){std::this_thread::sleep_for(std::chrono::microseconds(us));return 0;}
}
// Local aliases applied only after all system and project headers of a .cpp
// have been parsed; no replacement of declarations in third-party headers.
#ifndef O_CLOEXEC
#define O_CLOEXEC _O_NOINHERIT
#endif
#ifndef O_DIRECTORY
#define O_DIRECTORY dsr::desktop::files::kDirectory
#endif
#ifndef O_NOFOLLOW
#define O_NOFOLLOW dsr::desktop::files::kNoFollow
#endif
#ifndef S_ISDIR
#define S_ISDIR(m) (((m)&_S_IFMT)==_S_IFDIR)
#endif
#ifndef S_ISREG
#define S_ISREG(m) (((m)&_S_IFMT)==_S_IFREG)
#endif
