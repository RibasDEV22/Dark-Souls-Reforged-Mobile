#include "platform/windows/desktop_media.h"
#include "common/log.h"
#include <windows.h>
#include <objbase.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <propvarutil.h>
#include <algorithm>
#include <limits>
#include <cstring>
#include <cstddef>
#include <mutex>

namespace dsr::desktop::media {
namespace {
constexpr char kTag[]="desktop.media";
constexpr size_t kMaxSample=64*1024*1024;
struct Apartment {
    HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ~Apartment(){if(SUCCEEDED(result))CoUninitialize();}
    bool Good()const{return SUCCEEDED(result)||result==RPC_E_CHANGED_MODE;}
};
bool EnsureApartment(){thread_local Apartment apartment;return apartment.Good();}
template<class T> class Com {
    T* ptr_=nullptr;
public:
    Com()=default;~Com(){Reset();}
    Com(const Com&)=delete;Com& operator=(const Com&)=delete;
    void Reset(){if(ptr_){ptr_->Release();ptr_=nullptr;}}
    T* Get()const{return ptr_;}
    T* operator->()const{return ptr_;}
    T** Put(){Reset();return &ptr_;}
    explicit operator bool()const{return ptr_!=nullptr;}
};
bool Ready(){
    static std::once_flag once;static HRESULT result=E_FAIL;
    // Keep MF started for the process: game worker lifetime is process-wide.
    std::call_once(once,[]{result=MFStartup(MF_VERSION,MFSTARTUP_FULL);});
    return SUCCEEDED(result);
}
bool Failed(HRESULT hr,const char* operation){
    if(SUCCEEDED(hr))return false;
    LOGW(kTag,"%s failed: 0x%08lx",operation,static_cast<unsigned long>(hr));return true;
}
bool Describe(IMFMediaType* type,Track& track){
    GUID major{};if(FAILED(type->GetGUID(MF_MT_MAJOR_TYPE,&major)))return false;
    if(major==MFMediaType_Video){
        UINT32 w=0,h=0;
        if(FAILED(MFGetAttributeSize(type,MF_MT_FRAME_SIZE,&w,&h))||!w||!h||w>8192||h>8192||
           uint64_t(w)*h*4>kMaxSample)return false;
        UINT32 pitch=0;
        track.kind=1;track.width=int(w);track.height=int(h);
        track.stride=SUCCEEDED(type->GetUINT32(MF_MT_DEFAULT_STRIDE,&pitch))?int32_t(pitch):int(w*4);
        if(!track.stride)track.stride=int(w*4);
        track.buffer_size=size_t(w)*h*4;
        return true;
    }
    if(major==MFMediaType_Audio){
        UINT32 rate=0,channels=0;
        if(FAILED(type->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&rate))||
           FAILED(type->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&channels))||
           !rate||rate>384000||!channels||channels>8)return false;
        track.kind=2;track.rate=int(rate);track.channels=int(channels);
        track.buffer_size=std::min<size_t>(kMaxSample,std::max<size_t>(1024*1024,size_t(rate)*channels*2));
        return true;
    }
    return false;
}
void RGBRow(const uint8_t* src,uint8_t* dst,int w){
    // Media Foundation RGB32 stores B,G,R,X in memory. The shared NVN texture
    // uploader consumes R,G,B,A with alpha forced opaque.
    for(int x=0;x<w;++x,src+=4,dst+=4){dst[0]=src[2];dst[1]=src[1];dst[2]=src[0];dst[3]=255;}
}
bool CopySample(IMFSample* sample,const Track& t,std::vector<uint8_t>& out){
    Com<IMFMediaBuffer> buffer;
    if(FAILED(sample->ConvertToContiguousBuffer(buffer.Put())))return false;
    if(t.kind==1){
        out.resize(t.buffer_size);
        Com<IMF2DBuffer> two;
        if(SUCCEEDED(buffer->QueryInterface(IID_IMF2DBuffer,reinterpret_cast<void**>(two.Put())))){
            BYTE* top=nullptr;LONG pitch=0;
            if(SUCCEEDED(two->Lock2D(&top,&pitch))){
                const bool valid=top&&uint64_t(pitch<0?-int64_t(pitch):pitch)>=uint64_t(t.width)*4;
                if(valid)for(int y=0;y<t.height;++y)
                    RGBRow(top+ptrdiff_t(y)*pitch,out.data()+size_t(y)*t.width*4,t.width);
                two->Unlock2D();return valid;
            }
        }
    }
    BYTE* bytes=nullptr;DWORD cap=0,len=0;
    if(FAILED(buffer->Lock(&bytes,&cap,&len)))return false;
    bool ok=bytes&&len<=cap&&len<=kMaxSample;
    if(ok&&t.kind==1){
        const size_t pitch=size_t(t.stride<0?-int64_t(t.stride):t.stride);
        ok=pitch>=size_t(t.width)*4&&pitch<=kMaxSample&&size_t(t.height)<=len/pitch;
        if(ok){
            const auto* top=bytes+(t.stride<0?(size_t(t.height)-1)*pitch:0);
            for(int y=0;y<t.height;++y)RGBRow(top+ptrdiff_t(y)*t.stride,out.data()+size_t(y)*t.width*4,t.width);
        }
    }else if(ok){
        ok=len%(size_t(t.channels)*2)==0&&len<=t.buffer_size;
        if(ok)out.assign(bytes,bytes+len);
    }
    buffer->Unlock();return ok;
}
}
struct Reader::Impl {
    mutable std::mutex lock;
    Com<IMFSourceReader> reader;
    std::vector<Track> tracks;
    std::vector<bool> selected,ended;
};
Reader::Reader():impl_(std::make_unique<Impl>()){}
Reader::~Reader(){EnsureApartment();impl_.reset();}
std::vector<Track> Reader::Tracks()const{std::lock_guard guard(impl_->lock);return impl_->tracks;}
bool Reader::Open(const std::wstring& path){
    if(!EnsureApartment()||!Ready()||path.empty())return false;
    auto& p=*impl_;std::lock_guard guard(p.lock);p.reader.Reset();p.tracks.clear();p.selected.clear();p.ended.clear();
    Com<IMFAttributes> attributes;
    if(Failed(MFCreateAttributes(attributes.Put(),2),"MFCreateAttributes"))return false;
    attributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE);
    if(Failed(MFCreateSourceReaderFromURL(path.c_str(),attributes.Get(),p.reader.Put()),"Open local movie"))return false;
    if(Failed(p.reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE),"Deselect streams"))return false;
    int64_t duration=0;
    PROPVARIANT v{};PropVariantInit(&v);
    if(SUCCEEDED(p.reader->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE,MF_PD_DURATION,&v))&&v.vt==VT_UI8)
        duration=int64_t(std::min<uint64_t>(v.uhVal.QuadPart/10,INT64_MAX));
    PropVariantClear(&v);
    for(DWORD stream=0;stream<64;++stream){
        Com<IMFMediaType> native;
        HRESULT hr=p.reader->GetNativeMediaType(stream,0,native.Put());
        if(hr==MF_E_INVALIDSTREAMNUMBER)break;
        if(FAILED(hr))continue;
        GUID major{},sub{};
        if(FAILED(native->GetGUID(MF_MT_MAJOR_TYPE,&major)))continue;
        native->GetGUID(MF_MT_SUBTYPE,&sub);
        if(major!=MFMediaType_Video&&major!=MFMediaType_Audio)continue;
        Com<IMFMediaType> desired;
        if(FAILED(MFCreateMediaType(desired.Put())))continue;
        desired->SetGUID(MF_MT_MAJOR_TYPE,major);
        desired->SetGUID(MF_MT_SUBTYPE,major==MFMediaType_Video?MFVideoFormat_RGB32:MFAudioFormat_PCM);
        if(major==MFMediaType_Audio){
            UINT32 channels=0,rate=0;
            if(SUCCEEDED(native->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&channels)))desired->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,channels);
            if(SUCCEEDED(native->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&rate)))desired->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,rate);
            desired->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,16);
            if(channels&&rate){desired->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT,channels*2);desired->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,channels*rate*2);}
        }
        if(FAILED(p.reader->SetCurrentMediaType(stream,nullptr,desired.Get())))continue;
        Com<IMFMediaType> actual;
        if(FAILED(p.reader->GetCurrentMediaType(stream,actual.Put())))continue;
        Track track;track.stream=stream;track.duration_us=duration;
        if(!Describe(actual.Get(),track))continue;
        GUID decoded_subtype{};
        if(FAILED(actual->GetGUID(MF_MT_SUBTYPE,&decoded_subtype))||
           (track.kind==1&&decoded_subtype!=MFVideoFormat_RGB32)||
           (track.kind==2&&decoded_subtype!=MFAudioFormat_PCM))continue;
        if(track.kind==2){
            UINT32 bits=0;if(FAILED(actual->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,&bits))||bits!=16)continue;
        }
        if(track.kind==1)track.mime=sub==MFVideoFormat_H264?"video/avc":"video/raw";
        else track.mime=sub==MFAudioFormat_AAC?"audio/mp4a-latm":"audio/raw";
        p.tracks.push_back(track);p.selected.push_back(false);p.ended.push_back(false);
        p.reader->SetStreamSelection(stream,FALSE);
    }
    LOGI(kTag,"opened local media: %zu decodable streams",p.tracks.size());
    return !p.tracks.empty();
}
bool Reader::Select(unsigned index,bool selected){
    auto& p=*impl_;std::lock_guard guard(p.lock);
    if(!EnsureApartment()||!p.reader||index>=p.tracks.size())return false;
    if(Failed(p.reader->SetStreamSelection(p.tracks[index].stream,selected?TRUE:FALSE),"Stream selection"))return false;
    p.selected[index]=selected;p.ended[index]=false;return true;
}
bool Reader::Seek(int64_t time_us){
    auto& p=*impl_;std::lock_guard guard(p.lock);
    if(!EnsureApartment()||!p.reader||time_us<0||time_us>INT64_MAX/10)return false;
    PROPVARIANT pos{};PropVariantInit(&pos);pos.vt=VT_I8;pos.hVal.QuadPart=time_us*10;
    if(Failed(p.reader->Flush(MF_SOURCE_READER_ALL_STREAMS),"Flush before seek"))return false;
    for(unsigned i=0;i<p.tracks.size();++i){
        p.ended[i]=false;
        if(FAILED(p.reader->SetStreamSelection(p.tracks[i].stream,p.selected[i]?TRUE:FALSE)))return false;
    }
    return !Failed(p.reader->SetCurrentPosition(GUID_NULL,pos),"Movie seek");
}
Reader::Result Reader::Next(Sample& result){
    auto& p=*impl_;std::lock_guard guard(p.lock);if(!EnsureApartment()||!p.reader)return Result::Error;
    for(unsigned tries=0;tries<128;++tries){
        bool any=false;for(unsigned i=0;i<p.tracks.size();++i)if(p.selected[i]&&!p.ended[i])any=true;
        if(!any)return Result::End;
        DWORD stream=0,flags=0;LONGLONG time=0;Com<IMFSample> sample;
        if(Failed(p.reader->ReadSample(MF_SOURCE_READER_ANY_STREAM,0,&stream,&flags,&time,sample.Put()),"ReadSample")||
           (flags&MF_SOURCE_READERF_ERROR))return Result::Error;
        auto found=std::find_if(p.tracks.begin(),p.tracks.end(),[&](const Track& t){return t.stream==stream;});
        if(found==p.tracks.end())continue;
        const unsigned index=unsigned(found-p.tracks.begin());
        if(flags&MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED){
            Com<IMFMediaType> actual;
            Track next=*found;
            if(FAILED(p.reader->GetCurrentMediaType(stream,actual.Put()))||!Describe(actual.Get(),next)||
               next.kind!=found->kind||next.width!=found->width||next.height!=found->height||
               next.channels!=found->channels||next.rate!=found->rate){
                LOGW(kTag,"midstream media geometry changed; refusing mismatched guest decoder buffers");return Result::Error;
            }
            // The guest's PCM and texture contracts must remain unchanged.
            GUID subtype{};
            if(FAILED(actual->GetGUID(MF_MT_SUBTYPE,&subtype))||
                (next.kind==1&&subtype!=MFVideoFormat_RGB32)||(next.kind==2&&subtype!=MFAudioFormat_PCM))return Result::Error;
            if(next.kind==2){UINT32 bits=0;if(FAILED(actual->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,&bits))||bits!=16)return Result::Error;}
            *found=next;
        }
        if(flags&MF_SOURCE_READERF_ENDOFSTREAM){p.ended[index]=true;p.reader->SetStreamSelection(stream,FALSE);}
        if(!sample)continue;
        result.track=index;result.time_us=std::max<int64_t>(0,time/10);result.flags=1;
        if(!CopySample(sample.Get(),*found,result.bytes)){LOGW(kTag,"Could not copy decoded source-reader sample");return Result::Error;}
        if(result.bytes.empty())continue;
        return Result::Sample;
    }
    LOGW(kTag,"SourceReader produced no sample after bounded polling");return Result::Error;
}
}
