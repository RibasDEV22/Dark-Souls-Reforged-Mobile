#include "common/log.h"

#include <fcntl.h>
#include <time.h>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#include <filesystem>
#else
#include <pthread.h>
#include <unistd.h>
#endif

#include <atomic>
#include <chrono>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <mutex>

#if defined(__ANDROID__)
#include <android/log.h>
#endif

namespace dsr {

static std::atomic<int> g_level{static_cast<int>(LogLevel::Info)};
static std::atomic<int> g_file_fd{-1};
static std::mutex g_file_mutex;

static void CloseFd(int fd) {
#if defined(_WIN32)
    _close(fd);
#else
    close(fd);
#endif
}

void SetLogLevel(LogLevel lvl) { g_level = static_cast<int>(lvl); }

bool OpenLogFile(const char* path) {
#if defined(_WIN32)
    int fd = _wopen(std::filesystem::u8path(path).c_str(), _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY | _O_NOINHERIT, 0644);
#else
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
#endif
    if (fd < 0) return false;
    int old = g_file_fd.exchange(fd);
    if (old >= 0) CloseFd(old);
    return true;
}

void SetLogFileFd(int fd) {
    int old = g_file_fd.exchange(fd);
    if (old >= 0) CloseFd(old);
}

int LogFileFd() { return g_file_fd.load(std::memory_order_relaxed); }

static void WriteFileLine(LogLevel lvl, const char* tag, const char* msg) {
    int fd = g_file_fd.load(std::memory_order_relaxed);
    if (fd < 0) return;
    const auto now = std::chrono::system_clock::now();
    const auto secs = std::chrono::floor<std::chrono::seconds>(now);
    const time_t when = std::chrono::system_clock::to_time_t(secs);
    const long millis = static_cast<long>(
        std::chrono::duration_cast<std::chrono::milliseconds>(now - secs).count());
    tm t{};
    char thread[16] = "?";
#if defined(_WIN32)
    localtime_s(&t, &when);
    snprintf(thread, sizeof(thread), "%lu", static_cast<unsigned long>(GetCurrentThreadId()));
#else
    localtime_r(&when, &t);
    pthread_getname_np(pthread_self(), thread, sizeof(thread));
#endif
    static const char* names = "TDIWEF";
    char line[4096];
    int n = snprintf(line, sizeof(line), "%02d:%02d:%02d.%03ld %c %-10s [%s] %s\n", t.tm_hour, t.tm_min, t.tm_sec,
                     millis, names[static_cast<int>(lvl)], tag, thread, msg);
    if (n < 0) return;
    if (n >= int(sizeof(line))) {
        n = sizeof(line);
        line[n - 1] = '\n';
    }
    // Serialize each line and finish partial writes; retry interrupted system calls.
    std::lock_guard<std::mutex> lk(g_file_mutex);
    size_t offset=0;
    while(offset<size_t(n)){
#if defined(_WIN32)
        const int written=_write(fd,line+offset,static_cast<unsigned>(size_t(n)-offset));
#else
        const ssize_t written=write(fd,line+offset,size_t(n)-offset);
#endif
        if(written>0){offset+=size_t(written);continue;}
        if(written<0&&errno==EINTR)continue;
        break;
    }
}

void LogV(LogLevel lvl, const char* tag, const char* fmt, va_list ap) {
    if (static_cast<int>(lvl) < g_level.load(std::memory_order_relaxed)) return;
    char msg[3072];
    vsnprintf(msg, sizeof(msg), fmt, ap);
#if defined(__ANDROID__)
    static const int prio[] = {ANDROID_LOG_VERBOSE, ANDROID_LOG_DEBUG, ANDROID_LOG_INFO,
                               ANDROID_LOG_WARN, ANDROID_LOG_ERROR, ANDROID_LOG_FATAL};
    char full[64];
    snprintf(full, sizeof(full), "DSR/%s", tag);
    __android_log_write(prio[static_cast<int>(lvl)], full, msg);
#else
    static const char* names = "TDIWEF";
    fprintf(stderr, "[%c] %-8s %s\n", names[static_cast<int>(lvl)], tag, msg);
#endif
    WriteFileLine(lvl, tag, msg);
}

void Log(LogLevel lvl, const char* tag, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    LogV(lvl, tag, fmt, ap);
    va_end(ap);
}

void Fatal(const char* tag, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    LogV(LogLevel::Fatal, tag, fmt, ap);
    va_end(ap);
    abort();
}

}  // namespace dsr
