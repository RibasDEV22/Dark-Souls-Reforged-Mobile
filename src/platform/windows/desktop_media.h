#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace dsr::desktop::media {
struct Track {
    unsigned stream=0;
    int kind=0,width=0,height=0,rate=0,channels=0,stride=0;
    size_t buffer_size=0;
    int64_t duration_us=0;
    std::string mime;
};
struct Sample {
    unsigned track=0;
    int64_t time_us=0;
    uint32_t flags=0;
    std::vector<uint8_t> bytes;
};
// SourceReader decodes the selected streams. Video is tightly packed RGBA8;
// audio is interleaved signed PCM16. No renderer or game-specific logic here.
class Reader {
public:
    Reader();
    ~Reader();
    Reader(const Reader&)=delete;
    Reader& operator=(const Reader&)=delete;
    bool Open(const std::wstring& path);
    const std::vector<Track>& Tracks() const;
    bool Select(unsigned index,bool selected);
    bool Seek(int64_t time_us);
    enum class Result{Sample,End,Error};
    Result Next(Sample& sample);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
