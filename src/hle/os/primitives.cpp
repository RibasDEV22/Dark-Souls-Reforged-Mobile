#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <linux/futex.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#endif
#include <chrono>

#include <climits>
#include <thread>

#include "hle/os/os.h"

namespace dsr::hle::os {

int64_t NowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

// 19.2 MHz: ticks = ns * 12 / 625
// Use the exact 64-bit fast path for normal clock and timeout values.
int64_t NsToTicks(int64_t ns) {
    if (ns >= INT64_MIN / 12 && ns <= INT64_MAX / 12) return ns * 12 / 625;
    return int64_t((__int128)ns * 12 / 625);
}
int64_t TicksToNs(int64_t t) {
    if (t >= INT64_MIN / 625 && t <= INT64_MAX / 625) return t * 625 / 12;
    return int64_t((__int128)t * 625 / 12);
}
int64_t NowTicks() { return NsToTicks(NowNs()); }

bool FutexWait(std::atomic<uint32_t>* addr, uint32_t expected, int64_t timeout_ns) {
#if defined(_WIN32)
    // Round upward so Win32's millisecond timeout does not expire early.
    DWORD ms=INFINITE;
    if(timeout_ns>=0) {
        uint64_t rounded=uint64_t(timeout_ns)/1000000 + (timeout_ns%1000000!=0);
        ms=DWORD(rounded>=INFINITE?INFINITE-1:rounded);
    }
    BlockedScope blocked;
    if (addr->load(std::memory_order_acquire) != expected) return true;
    BOOL ok = WaitOnAddress(reinterpret_cast<volatile void*>(addr), &expected, sizeof(expected), ms);
    return ok || GetLastError()!=ERROR_TIMEOUT;
#else
    timespec ts, *pts = nullptr;
    if (timeout_ns >= 0) {
        ts.tv_sec = timeout_ns / 1'000'000'000;
        ts.tv_nsec = timeout_ns % 1'000'000'000;
        pts = &ts;
    }
    BlockedScope blocked;  // diagnostics (DumpGuestThreads)
    long r = syscall(SYS_futex, reinterpret_cast<uint32_t*>(addr), FUTEX_WAIT_PRIVATE, expected, pts, nullptr, 0);
    return !(r == -1 && errno == ETIMEDOUT);
#endif
}

void FutexWake(std::atomic<uint32_t>* addr, int count) {
#if defined(_WIN32)
    if(count<=0)return;
    if(count==1)WakeByAddressSingle(reinterpret_cast<void*>(addr));
    else WakeByAddressAll(reinterpret_cast<void*>(addr));
#else
    syscall(SYS_futex, reinterpret_cast<uint32_t*>(addr), FUTEX_WAKE_PRIVATE, count, nullptr, nullptr, 0);
#endif
}

// Classic three-state futex mutex (0 = free, 1 = locked, 2 = locked with waiters).
void CritSec::Lock(std::atomic<uint32_t>* w) {
    uint32_t c = 0;
    if (w->compare_exchange_strong(c, 1, std::memory_order_acquire)) return;
    if (c != 2) c = w->exchange(2, std::memory_order_acquire);
    while (c != 0) {
        FutexWait(w, 2, -1);
        c = w->exchange(2, std::memory_order_acquire);
    }
}

bool CritSec::TryLock(std::atomic<uint32_t>* w) {
    uint32_t c = 0;
    return w->compare_exchange_strong(c, 1, std::memory_order_acquire);
}

void CritSec::Unlock(std::atomic<uint32_t>* w) {
    if (w->exchange(0, std::memory_order_release) == 2) FutexWake(w, 1);
}

bool CondVar::Wait(std::atomic<uint32_t>* cv, std::atomic<uint32_t>* cs, int64_t timeout_ns) {
    uint32_t seq = cv->load(std::memory_order_relaxed);
    CritSec::Unlock(cs);
    bool ok = FutexWait(cv, seq, timeout_ns);
    CritSec::Lock(cs);
    return ok;
}

void CondVar::Signal(std::atomic<uint32_t>* cv) {
    cv->fetch_add(1, std::memory_order_release);
    FutexWake(cv, 1);
}

void CondVar::Broadcast(std::atomic<uint32_t>* cv) {
    cv->fetch_add(1, std::memory_order_release);
    FutexWake(cv, INT_MAX);
}

// ---- wait epoch ----------------------------------------------------------------------------------
static std::atomic<uint32_t> g_epoch{0};
static std::atomic<uint32_t> g_epoch_waiters{0};

void BumpWaitEpoch() {
    // SC registration handshake plus futex expected-value check prevents
    // a lost wake when a waiter registers concurrently with this update.
    g_epoch.fetch_add(1, std::memory_order_seq_cst);
    if (g_epoch_waiters.load(std::memory_order_seq_cst) != 0)
        FutexWake(&g_epoch, INT_MAX);
}
uint32_t WaitEpoch() { return g_epoch.load(std::memory_order_acquire); }
bool WaitForEpochChange(uint32_t seen, int64_t timeout_ns) {
    g_epoch_waiters.fetch_add(1, std::memory_order_seq_cst);
    const bool changed = g_epoch.load(std::memory_order_seq_cst) != seen;
    const bool ok = changed || FutexWait(&g_epoch, seen, timeout_ns);
    g_epoch_waiters.fetch_sub(1, std::memory_order_seq_cst);
    return ok;
}

}  // namespace dsr::hle::os
