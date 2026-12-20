#include "platform/windows/desktop_audio.h"
#include <algorithm>
#include <cstring>

namespace dsr::desktop {
bool AudioSink::Open(bool low_latency) {
    Close();
    count_=low_latency?2:kSlots;
    event_=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if(!event_)return false;
    WAVEFORMATEX format{};
    format.wFormatTag=WAVE_FORMAT_PCM;
    format.nChannels=2; format.nSamplesPerSec=48000;
    format.wBitsPerSample=16;
    format.nBlockAlign=4; format.nAvgBytesPerSec=192000;
    if(waveOutOpen(&output_,WAVE_MAPPER,&format,reinterpret_cast<DWORD_PTR>(event_),0,CALLBACK_EVENT)!=MMSYSERR_NOERROR){
        output_=nullptr; Close(); return false;
    }
    cursor_=0;
    for(size_t i=0;i<count_;++i){
        auto& slot=slots_[i];
        slot.hdr={}; slot.hdr.lpData=reinterpret_cast<LPSTR>(slot.samples.data());
        slot.hdr.dwBufferLength=DWORD(slot.samples.size()*sizeof(int16_t));
        if(waveOutPrepareHeader(output_,&slot.hdr,sizeof(WAVEHDR))!=MMSYSERR_NOERROR){Close();return false;}
        slot.prepared=true;
    }
    return true;
}
size_t AudioSink::Write(const int16_t* pcm,size_t frames){
    if(!output_ || !pcm)return 0;
    size_t accepted=0;
    while(accepted<frames){
        auto& slot=slots_[cursor_];
        // Bound the wait so a missing/disconnected audio device cannot keep
        // the guest worker from stopping forever.
        const ULONGLONG start=GetTickCount64();
        while(slot.hdr.dwFlags & WHDR_INQUEUE){
            ULONGLONG elapsed=GetTickCount64()-start;
            if(elapsed>=100 || WaitForSingleObject(event_,DWORD(100-elapsed))!=WAIT_OBJECT_0)return accepted;
        }
        size_t n=std::min(frames-accepted,kChunk);
        std::memcpy(slot.samples.data(),pcm+accepted*2,n*4);
        slot.hdr.dwBufferLength=DWORD(n*4);
        if(waveOutWrite(output_,&slot.hdr,sizeof(WAVEHDR))!=MMSYSERR_NOERROR)return accepted;
        accepted+=n;
        cursor_=(cursor_+1)%count_;
    }
    return accepted;
}
void AudioSink::Pause(bool paused){if(output_){if(paused)waveOutPause(output_);else waveOutRestart(output_);}}
void AudioSink::Close(){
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
