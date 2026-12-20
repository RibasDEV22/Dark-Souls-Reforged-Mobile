#pragma once
#include <windows.h>
#include <mmsystem.h>
#include <array>
#include <cstddef>
#include <cstdint>

namespace dsr::desktop {
// Native PCM output using a small reusable WinMM queue. The shared audio HLE
// still owns mixing, restoration, volume and guest buffer completion.
class AudioSink {
public:
    AudioSink() = default;
    ~AudioSink() { Close(); }
    AudioSink(const AudioSink&) = delete;
    AudioSink& operator=(const AudioSink&) = delete;
    bool Open(bool low_latency);
    size_t Write(const int16_t* pcm, size_t frames);
    void Pause(bool paused);
    void Close();
private:
    bool OpenDevice();
    void CloseDevice();
    void RetryLater();
    bool enabled_=false,low_latency_=false,paused_=false;
    ULONGLONG next_retry_=0;
    unsigned stalled_=0;
    static constexpr size_t kChunk = 960;
    static constexpr size_t kSlots = 4;
    struct Slot {
        WAVEHDR hdr{};
        std::array<int16_t,kChunk*2> samples{};
        bool prepared=false;
    };
    HWAVEOUT output_ = nullptr;
    HANDLE event_ = nullptr;
    std::array<Slot,kSlots> slots_{};
    size_t cursor_=0, count_=kSlots;
};
}
