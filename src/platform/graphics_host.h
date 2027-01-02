#pragma once
// Renderer host services. Shared GPU pipeline below this boundary has no
// platform-specific driver switching, CPU priority or file-descriptor calls.
#if defined(_WIN32)
#include <windows.h>
#endif
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <algorithm>
#include <climits>
#if defined(_WIN32)
#include <io.h>
#include <psapi.h>
#include <dwmapi.h>
#include <filesystem>
#else
#include <pthread.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace dsr::platform::graphics {
inline void ThreadName(const char* name) {
#if defined(_WIN32)
    wchar_t text[64]{};
    MultiByteToWideChar(CP_UTF8, 0, name, -1, text, 64);
    using Fn = HRESULT (WINAPI*)(HANDLE, PCWSTR);
    static Fn set = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription"));
    if (set) set(GetCurrentThread(), text);
#else
    pthread_setname_np(pthread_self(), name);
#endif
}
inline void BackgroundPriority() {
#if defined(_WIN32)
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#else
    setpriority(PRIO_PROCESS, 0, 8);
#endif
}
inline bool LocalTime(const time_t* t, tm* out) {
#if defined(_WIN32)
    return localtime_s(out, t) == 0;
#else
    return localtime_r(t, out) != nullptr;
#endif
}
inline size_t WriteFd(int fd, const void* data, size_t bytes) {
    const auto* p = static_cast<const unsigned char*>(data);
    size_t total = 0;
    while (total < bytes) {
#if defined(_WIN32)
        const int n = _write(fd, p + total, unsigned(std::min<size_t>(bytes - total, INT_MAX)));
#else
        const ssize_t n = write(fd, p + total, bytes - total);
#endif
        if (n <= 0) break;
        total += size_t(n);
    }
    return total;
}
inline void CloseFd(int fd) {
#if defined(_WIN32)
    _close(fd);
#else
    close(fd);
#endif
}
inline bool SyncFile(FILE* f) {
    if (!f || fflush(f) != 0) return false;
#if defined(_WIN32)
    return _commit(_fileno(f)) == 0;
#else
    return fsync(fileno(f)) == 0;
#endif
}
inline bool ReplaceFile(const std::string& temporary, const std::string& path) {
#if defined(_WIN32)
    return MoveFileExW(std::filesystem::u8path(temporary).c_str(), std::filesystem::u8path(path).c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
#else
    return rename(temporary.c_str(), path.c_str()) == 0;
#endif
}
inline long ResidentKiB() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS info{};
    info.cb = sizeof(info);
    return GetProcessMemoryInfo(GetCurrentProcess(), &info, sizeof(info))
        ? long(std::min<size_t>(info.WorkingSetSize / 1024, LONG_MAX)) : 0;
#else
    long pages = 0, resident = 0, result = 0;
    if (FILE* f = fopen("/proc/self/statm", "r")) {
        if (fscanf(f, "%ld %ld", &pages, &resident) == 2) result = resident * (sysconf(_SC_PAGESIZE) / 1024);
        fclose(f);
    }
    return result;
#endif
}
class SelfMemoryReader {
public:
    SelfMemoryReader() {
#if !defined(_WIN32)
        file_ = std::fopen("/proc/self/mem", "rb");
#endif
    }
    ~SelfMemoryReader() {
#if !defined(_WIN32)
        if (file_) std::fclose(file_);
#endif
    }
    SelfMemoryReader(const SelfMemoryReader&) = delete;
    SelfMemoryReader& operator=(const SelfMemoryReader&) = delete;
    explicit operator bool() const {
#if defined(_WIN32)
        return true;
#else
        return file_ != nullptr;
#endif
    }
    bool Read(uint64_t address, void* output, size_t bytes) const {
#if defined(_WIN32)
        SIZE_T copied = 0;
        return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), output, bytes, &copied)
            && copied == bytes;
#else
        return file_ && pread(fileno(file_), output, bytes, static_cast<off_t>(address)) == static_cast<ssize_t>(bytes);
#endif
    }
private:
#if !defined(_WIN32)
    FILE* file_ = nullptr;
#endif
};
// Status snapshots stay in memory until passed to the asynchronous disk writer.
inline void Append(std::string& out, const char* format, ...) {
    va_list args;
    va_start(args, format);
    va_list copy;
    va_copy(copy, args);
    const int n = std::vsnprintf(nullptr, 0, format, copy);
    va_end(copy);
    if (n > 0) {
        const size_t old = out.size();
        out.resize(old + size_t(n) + 1);
        std::vsnprintf(out.data() + old, size_t(n) + 1, format, args);
        out.resize(old + size_t(n));
    }
    va_end(args);
}
} // namespace dsr::platform::graphics
