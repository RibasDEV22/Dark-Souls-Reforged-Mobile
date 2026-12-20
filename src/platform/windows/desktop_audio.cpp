#include "platform/windows/desktop_audio.h"
#include "common/log.h"
#include <algorithm>
#include <cstring>

namespace dsr::desktop {
bool AudioSink::Open(bool low_latency) {
    if(enabled_&&low_latency_==low_latency)return output_!=nullptr;
    Close();
    enabled_=true;low_latency_=low_latency;
    if(OpenDevice())return true;
    next_retry_=GetTickCount64()+2000;return false;
}
bool AudioSink::OpenDevice() {
    CloseDevice();
    count_=low_latency_?2:kSlots;
    event_=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if(!event_)return false;
    WAVEFORMATEX format{};
    format.wFormatTag=WAVE_FORMAT_PCM;
    format.nChannels=2; format.nSamplesPerSec=48000;
    format.wBitsPerSample=16;
    format.nBlockAlign=4; format.nAvgBytesPerSec=192000;
    if(waveOutOpen(&output_,WAVE_MAPPER,&format,reinterpret_cast<DWORD_PTR>(event_),0,CALLBACK_EVENT)!=MMSYSERR_NOERROR){
        output_=nullptr; CloseDevice(); return false;
    }
    cursor_=0;
    for(size_t i=0;i<count_;++i){
        auto& slot=slots_[i];
        slot.hdr={}; slot.hdr.lpData=reinterpret_cast<LPSTR>(slot.samples.data());
        slot.hdr.dwBufferLength=DWORD(slot.samples.size()*sizeof(int16_t));
        if(waveOutPrepareHeader(output_,&slot.hdr,sizeof(WAVEHDR))!=MMSYSERR_NOERROR){CloseDevice();return false;}
        slot.prepared=true;
    }
    stalled_=0;next_retry_=0;return true;
}
void AudioSink::RetryLater(){
    CloseDevice();stalled_=0;next_retry_=GetTickCount64()+2000;
}
size_t AudioSink::Write(const int16_t* pcm,size_t frames){
    if(!enabled_||paused_||!pcm||!frames)return 0;
    if(!output_){
        if(GetTickCount64()<next_retry_)return 0;
        if(!OpenDevice()){next_retry_=GetTickCount64()+2000;return 0;}
        LOGI("desktop.audio","Windows output recovered");
    }
    size_t accepted=0;
    while(accepted<frames){
        auto& slot=slots_[cursor_];
        // Bound the wait so a missing/disconnected audio device cannot keep
        // the guest worker from stopping forever.
        const ULONGLONG start=GetTickCount64();
        while(*static_cast<volatile DWORD*>(&slot.hdr.dwFlags) & WHDR_INQUEUE){
            ULONGLONG elapsed=GetTickCount64()-start;
            if(elapsed>=100 || WaitForSingleObject(event_,DWORD(100-elapsed))!=WAIT_OBJECT_0){
                if(++stalled_>=3){LOGW("desktop.audio","Windows output stalled; reopening device");RetryLater();}
                return accepted; // shared PCM path paces the unaccepted samples
            }
        }
        size_t n=std::min(frames-accepted,kChunk);
        std::memcpy(slot.samples.data(),pcm+accepted*2,n*4);
        slot.hdr.dwBufferLength=DWORD(n*4);
        if(waveOutWrite(output_,&slot.hdr,sizeof(WAVEHDR))!=MMSYSERR_NOERROR){
            LOGW("desktop.audio","Windows output write failed; reopening device");RetryLater();return accepted;
        }
        stalled_=0;
        accepted+=n;
        cursor_=(cursor_+1)%count_;
    }
    return accepted;
}
void AudioSink::Pause(bool paused){
    paused_=paused;
    if(output_&&(paused?waveOutPause(output_):waveOutRestart(output_))!=MMSYSERR_NOERROR)RetryLater();
}
void AudioSink::Close(){
    enabled_=false;paused_=false;next_retry_=0;stalled_=0;CloseDevice();
}
void AudioSink::CloseDevice(){
    if(output_){
        waveOutReset(output_);
        for(auto& slot:slots_)if(slot.prepared){
            waveOutUnprepareHeader(output_,&slot.hdr,sizeof(WAVEHDR));
            slot.prepared=false;slot.hdr={};
        }
        waveOutClose(output_);output_=nullptr;
    }
    if(event_){CloseHandle(event_);event_=nullptr;}
}
} // namespace dsr::desktop
