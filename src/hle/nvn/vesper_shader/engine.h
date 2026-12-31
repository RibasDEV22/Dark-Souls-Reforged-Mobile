#pragma once
// Vesper Shader Engine: conservative SPIR-V passes and bounded, driver/compiler-local module cache.
// No Vulkan objects cross the writer thread. The cache is an accelerator, never a requirement.
#include "hle/nvn/shader/translator.h"
#include "hle/nvn/enhanced_optimization/engine.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace dsr::hle::nvn::vesper {
inline constexpr uint32_t kCompilerVersion = 2;
inline constexpr size_t kKeyWords = 21;
inline constexpr size_t kMaxWords = 256 * 1024;
inline constexpr size_t kMaxBytes = 32 * 1024 * 1024;
inline constexpr size_t kMaxEntries = 1024;
inline constexpr size_t kQueueBytes = 4 * 1024 * 1024;
inline constexpr uint32_t kMagic = 0x07230203u;
inline std::atomic<uint64_t> progress{0};
inline void Progress(uint32_t phase, uint32_t done = 0, uint32_t total = 0) {
    progress.store((uint64_t(phase) << 48) | (uint64_t(total) << 24) | done,
                   std::memory_order_release);
    using enhanced_optimization::Stage;
    const Stage stage = phase <= uint32_t(Stage::FinalizeCaches)
        ? static_cast<Stage>(phase) : Stage::Idle;
    enhanced_optimization::Global().SetProgress(stage, done, total);
}
struct ProgressScope { ~ProgressScope() { Progress(0); } };

inline bool ValidModule(const std::vector<uint32_t>& words) {
    if (words.size() < 6 || words.size() > kMaxWords || words[0] != kMagic ||
        words[1] != 0x00010000u || words[3] == 0 || words[4] != 0) return false;
    for (size_t i = 5; i < words.size();) {
        const size_t n = words[i] >> 16;
        if (!n || n > words.size() - i) return false;
        i += n;
    }
    return true;
}
// First registered pass: strip only optional names/source/line/Nop instructions.
// No precision changes, FMA fusion, descriptor changes or control-flow assumptions.
// Preserve even unusual opcodes untouched and fall back on malformed input.
inline bool StripDebug(std::vector<uint32_t>& words) {
    if (!ValidModule(words)) return false;
    size_t dst = 5;
    for (size_t i = 5; i < words.size();) {
        const auto op = words[i] & 0xffffu;
        const size_t n = words[i] >> 16;
        if (op != 0 && op != 2 && op != 3 && op != 4 && op != 5 && op != 6 &&
            op != 8 && op != 317 && op != 330) {
            for (size_t j = 0; j < n; ++j) words[dst++] = words[i+j];
        }
        i += n;
    }
    words.resize(dst);
    return true;
}
inline void Optimize(shader::TranslateResult& result) {
    if (result.ok) StripDebug(result.spirv);
}

// Explicit field-wise reflection format: no compiler padding, raw pointers or bool representations.
template <class Info, class Visit>
void VisitInfo(Info& i, Visit&& v) {
    v(i.stage); v(i.cbuf_mask); for (auto& x : i.cbuf_bytes) v(x);
    v(i.texture_mask); v(i.shadow_mask); for (auto& x : i.shadow_lookup_count) v(x);
    v(i.reforged_shadow_candidates); v(i.reforged_shadow_simple); v(i.reforged_shadow_wide_applied);
    v(i.reforged_shadow_applied); v(i.reforged_shadow_quality); v(i.reforged_shadow_size);
    for (auto& x : i.texture_dim) v(x);
    for (auto& x : i.texture_array) v(x);
    v(i.image_mask); for (auto& x : i.image_dim) v(x); for (auto& x : i.image_array) v(x);
    v(i.input_mask); v(i.flat_mask); v(i.output_mask); v(i.writes_depth); v(i.uses_discard);
    v(i.writes_point_size); v(i.uses_primitive_id); v(i.instruction_count); v(i.phantom_emission_applied);
    v(i.unlit_applied); v(i.reforged_water_applied); v(i.vesper_native_material_applied); v(i.vesper_vertex_waves_applied);
}
inline uint32_t Checksum(const uint32_t* p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) {
        uint32_t x = p[i];
        for (int j = 0; j < 4; ++j) { h = (h ^ (x & 255u)) * 16777619u; x >>= 8; }
    }
    return h;
}
struct Entry {
    std::vector<uint32_t> key, spirv;
    shader::ShaderInfo info{};
};
inline std::vector<uint32_t> Encode(const std::vector<uint32_t>& key,
                                    const shader::TranslateResult& r) {
    if (key.size() != kKeyWords || !r.ok || !ValidModule(r.spirv)) return {};
    std::vector<uint32_t> out = key;
    VisitInfo(r.info, [&](auto x) { out.push_back(uint32_t(x)); });
    out.insert(out.end(), r.spirv.begin(), r.spirv.end());
    return out;
}
inline bool Decode(const std::vector<uint32_t>& data, Entry& out) {
    if (data.size() < kKeyWords) return false;
    size_t pos = kKeyWords;
    bool valid = true;
    VisitInfo(out.info, [&](auto& x) {
        using T = std::decay_t<decltype(x)>;
        if (pos >= data.size()) { valid = false; return; }
        const uint32_t w = data[pos++];
        if constexpr (std::is_same_v<T, bool>) { if (w > 1) valid = false; }
        else if constexpr (std::is_same_v<T, shader::Stage>) { if (w > 1) valid = false; }
        else if constexpr (std::is_same_v<T, shader::TexDim>) { if (w > 4) valid = false; }
        else if constexpr (std::is_same_v<T, uint8_t>) { if (w > 255) valid = false; }
        x = static_cast<T>(w);
    });
    if (!valid || pos >= data.size() || (out.info.cbuf_mask & ~0x3ffffu) ||
        (out.info.image_mask & ~0xffu)) return false;
    out.key.assign(data.begin(), data.begin() + kKeyWords);
    out.spirv.assign(data.begin() + pos, data.end());
    return ValidModule(out.spirv);
}

// Append-only journal with an integrity check per entry. A truncated/corrupt or stale cache is discarded.
// The renderer alone calls Load/Record; the worker owns file writes and joins on destruction.
struct ModuleCodec {
    using EntryType = Entry;
    static constexpr size_t MinWords = kKeyWords, MaxWords = kMaxWords + 256;
    static constexpr size_t MaxEntries = kMaxEntries, MaxBytes = kMaxBytes;
    static constexpr const char* Name = "VesperShaderEngine";
    static constexpr uint32_t Version = kCompilerVersion;
    static bool Read(const std::vector<uint32_t>& data, Entry& entry) { return Decode(data, entry); }
};
template <class Codec>
class Journal {
    std::string path_, identity_;
    size_t bytes_ = 0, entries_ = 0, queued_bytes_ = 0;
    bool failed_ = false, stopping_ = false;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::vector<uint32_t>> queue_;
    std::thread thread_;

    bool Append(const std::vector<uint32_t>& data, bool fresh) {
        FILE* f = std::fopen(path_.c_str(), fresh ? "wb" : "ab");
        if (!f) return false;
        const uint32_t header[] = {uint32_t(data.size()), Checksum(data.data(), data.size())};
        bool ok = !fresh || std::fwrite(identity_.data(), 1, identity_.size(), f) == identity_.size();
        ok = ok && std::fwrite(header, sizeof(uint32_t), 2, f) == 2 &&
             std::fwrite(data.data(), sizeof(uint32_t), data.size(), f) == data.size();
        return std::fclose(f) == 0 && ok;
    }
    void Run() {
        for (;;) {
            std::vector<uint32_t> record;
            bool fresh;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                wake_.wait(lock, [&] { return stopping_ || !queue_.empty(); });
                if (queue_.empty()) return;
                record = std::move(queue_.front());
                queue_.pop_front();
                fresh = bytes_ == 0;
            }
            const bool ok = Append(record, fresh);
            {
                std::lock_guard<std::mutex> lock(mutex_);
                queued_bytes_ -= record.size()*4 + 8;
                if (!ok) { failed_ = true; queue_.clear(); queued_bytes_ = 0; wake_.notify_all(); return; }
                bytes_ += record.size()*4 + 8 + (fresh ? identity_.size() : 0);
                ++entries_;
                if (!queued_bytes_) wake_.notify_all();
            }
        }
    }
public:
    ~Journal() { Stop(); }
    void Stop() {
        { std::lock_guard<std::mutex> lock(mutex_); stopping_ = true; }
        wake_.notify_one();
        if (thread_.joinable()) thread_.join();
    }
    bool Flush() {
        std::unique_lock<std::mutex> lock(mutex_);
        wake_.wait(lock, [&] { return !queued_bytes_ || failed_; });
        return !failed_;
    }
    std::vector<typename Codec::EntryType> Load(std::string path, std::string build, bool report_read = true) {
        Stop();
        path_ = std::move(path);
        identity_ = std::string(Codec::Name) + ":" + std::to_string(Codec::Version) + ":" + build + "\n";
        bytes_ = entries_ = queued_bytes_ = 0;
        stopping_ = failed_ = false;
        std::vector<typename Codec::EntryType> result;
        FILE* f = path_.empty() ? nullptr : std::fopen(path_.c_str(), "rb");
        if (!f) return result;
        if (report_read) Progress(1);
        std::string header(identity_.size(), '\0');
        bool ok = std::fread(header.data(), 1, header.size(), f) == header.size() && header == identity_;
        bytes_ = header.size();
        while (ok) {
            uint32_t record[2]{};
            const size_t n = std::fread(record, 1, sizeof(record), f);
            if (!n && std::feof(f) && !std::ferror(f)) break;
            if (n != sizeof(record) || record[0] < Codec::MinWords || record[0] > Codec::MaxWords ||
                result.size() >= Codec::MaxEntries || uint64_t(bytes_) + 8 + uint64_t(record[0])*4 > Codec::MaxBytes) {
                ok = false; break;
            }
            std::vector<uint32_t> payload(record[0]);
            typename Codec::EntryType entry;
            if (std::fread(payload.data(), 4, payload.size(), f) != payload.size() ||
                Checksum(payload.data(), payload.size()) != record[1] || !Codec::Read(payload, entry)) {
                ok = false; break;
            }
            bytes_ += 8 + payload.size()*4;
            result.push_back(std::move(entry));
        }
        std::fclose(f);
        if (!ok) {
            result.clear(); bytes_ = 0;
            // If deletion fails, a later fresh write overwrites the old file rather than appending.
            std::remove(path_.c_str());
        }
        entries_ = result.size();
        return result;
    }
    bool RecordWords(std::vector<uint32_t> data) {
        if (path_.empty() || data.size() < Codec::MinWords || data.size() > Codec::MaxWords) return false;
        const size_t n = data.size()*4 + 8;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (failed_ || stopping_ || queued_bytes_ + n > kQueueBytes ||
                bytes_ + queued_bytes_ + n + identity_.size() > Codec::MaxBytes ||
                entries_ + queue_.size() + 1 >= Codec::MaxEntries) return false;
            if (!thread_.joinable()) thread_ = std::thread([this] { Run(); });
            queued_bytes_ += n;
            queue_.push_back(std::move(data));
        }
        wake_.notify_one();
        return true;
    }
};
class Cache : public Journal<ModuleCodec> {
public:
    bool Record(const std::vector<uint32_t>& key, const shader::TranslateResult& r) {
        return RecordWords(Encode(key, r));
    }
};
} // namespace dsr::hle::nvn::vesper
