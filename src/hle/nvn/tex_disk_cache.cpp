#include "hle/nvn/tex_disk_cache.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <memory>

#include "common/log.h"
#if defined(_WIN32)
#include "platform/windows/posix_files.h"
#define open(...) ::dsr::desktop::files::Open(__VA_ARGS__)
#define close(...) ::dsr::desktop::files::Close(__VA_ARGS__)
#define pread(...) ::dsr::desktop::files::Pread(__VA_ARGS__)
#define pwrite(...) ::dsr::desktop::files::Pwrite(__VA_ARGS__)
#define ftruncate(...) ::dsr::desktop::files::Truncate(__VA_ARGS__)
#define fstat(...) ::dsr::desktop::files::FdStat(__VA_ARGS__)
#endif

#if defined(_WIN32)
using HostStat=dsr::desktop::files::Stat;
#else
using HostStat=struct stat;
#endif

namespace dsr::hle::nvn {
namespace {

constexpr const char* kTag = "texcache";
constexpr uint32_t kMagic = 0x54525344;  // "DSRT"
constexpr uint32_t kFormatVersion = 1;
constexpr size_t kHeaderBytes = 16;
constexpr size_t kEntryBytes = 40;
constexpr size_t kMaxLevelBytes = 32u << 20;     // a single converted level larger than this is not stored
constexpr uint64_t kMaxPendingBytes = 64u << 20;  // queued for writing; beyond this new levels are dropped
constexpr uint64_t kMaxIndexBytes = 128u << 20;   // an index file larger than this is considered corrupt
constexpr size_t kBatchBytes = 8u << 20;          // the writer takes about this much per round
constexpr uint64_t kTagSeed = 0x6a09e667f3bcc909ull;
constexpr uint64_t kSumSeed = 0xbb67ae8584caa73bull;

// Two-lane multiply/xor-shift hash with a murmur-style final mix. Not cryptographic: it guards against bit rot,
// torn writes and accidental collisions, not against someone editing the cache.
uint64_t Hash64(const void* data, size_t n, uint64_t seed) {
    const auto* p = static_cast<const uint8_t*>(data);
    uint64_t a = seed ^ (uint64_t(n) * 0x9E3779B97F4A7C15ull), b = ~seed;
    size_t i = 0;
    for (; i + 16 <= n; i += 16) {
        uint64_t x, y;
        memcpy(&x, p + i, 8);
        memcpy(&y, p + i + 8, 8);
        a = (a ^ x) * 0xFF51AFD7ED558CCDull;
        a ^= a >> 29;
        b = (b ^ y) * 0xC4CEB9FE1A85EC53ull;
        b ^= b >> 31;
        a += b;
    }
    if (i + 8 <= n) {  // up to 15 bytes are left: one whole word, then fewer than 8 bytes
        uint64_t x;
        memcpy(&x, p + i, 8);
        a = (a ^ x) * 0xFF51AFD7ED558CCDull;
        a ^= a >> 29;
        i += 8;
    }
    if (i < n) {
        uint64_t tail = 0;
        memcpy(&tail, p + i, n - i);
        b = (b ^ tail) * 0xC4CEB9FE1A85EC53ull;
        b ^= b >> 31;
    }
    uint64_t h = a ^ (b * 0x9E3779B97F4A7C15ull);
    h ^= h >> 33;
    h *= 0xFF51AFD7ED558CCDull;
    h ^= h >> 33;
    h *= 0xC4CEB9FE1A85EC53ull;
    h ^= h >> 33;
    return h;
}

bool PReadAll(int fd, void* buf, size_t n, uint64_t off) {
    auto* p = static_cast<uint8_t*>(buf);
    size_t got = 0;
    while (got < n) {
        const ssize_t r = pread(fd, p + got, n - got, int64_t(off + got));
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return false;
        got += size_t(r);
    }
    return true;
}

bool Trunc(int fd, uint64_t n) { return ftruncate(fd, int64_t(n)) == 0; }

bool PWriteAll(int fd, const void* buf, size_t n, uint64_t off) {
    const auto* p = static_cast<const uint8_t*>(buf);
    size_t put = 0;
    while (put < n) {
        const ssize_t r = pwrite(fd, p + put, n - put, int64_t(off + put));
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return false;
        put += size_t(r);
    }
    return true;
}

}  // namespace

TexDiskCache& TexDiskCache::Get() {
    static TexDiskCache* c = new TexDiskCache();  // never destroyed
    return *c;
}

TexDiskCache::~TexDiskCache() {
    {
        std::lock_guard<std::mutex> lk(m_);
        stop_ = true;
    }
    cv_.notify_all();
    if (writer_.joinable()) writer_.join();
    CloseFiles();
}

void TexDiskCache::CloseFiles() {
    if (data_fd_ >= 0) close(data_fd_);
    if (idx_fd_ >= 0) close(idx_fd_);
    data_fd_ = idx_fd_ = -1;
}

uint64_t TexDiskCache::Tag(const void* blocks, size_t bytes) { return Hash64(blocks, bytes, kTagSeed); }

void TexDiskCache::Open(const std::string& dir, uint64_t max_bytes) {
    std::lock_guard<std::mutex> once(open_m_);
    if (opened_) return;
    opened_ = true;
    if (dir.empty() || max_bytes == 0) {
        LOGI(kTag, "texture disk cache off");
        return;
    }
    max_bytes_ = max_bytes;
    data_path_ = dir + "/tex_cache.dat";
    idx_path_ = dir + "/tex_cache.idx";
    data_fd_ = open(data_path_.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0664);
    idx_fd_ = open(idx_path_.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0664);
    if (data_fd_ < 0 || idx_fd_ < 0) {
        LOGW(kTag, "texture disk cache: cannot open files in %s (errno %d): off", dir.c_str(), errno);
        CloseFiles();
        return;
    }
    LoadIndex();
    writer_ = std::thread([this] { WriterMain(); });
    enabled_.store(true, std::memory_order_release);
    LOGI(kTag, "texture disk cache: %zu levels, %.0f MB of %.0f MB used (%s)", index_.size(), data_end_ / 1048576.0,
         max_bytes_ / 1048576.0, dir.c_str());
}

// Reads the index. Anything that does not match this build (format, codec revision) or looks damaged empties
// both files: a cache is only ever worth what it gets back.
void TexDiskCache::LoadIndex() {
    HostStat ist {}, dst {};
    fstat(idx_fd_, &ist);
    fstat(data_fd_, &dst);
    const uint64_t idx_size = uint64_t(ist.st_size), data_size = uint64_t(dst.st_size);

    bool fresh = true;
    uint32_t hdr[4] = {};
    if (idx_size >= kHeaderBytes && idx_size <= kMaxIndexBytes && PReadAll(idx_fd_, hdr, sizeof(hdr), 0) &&
        hdr[0] == kMagic && hdr[1] == kFormatVersion && hdr[2] == kCodecRevision && hdr[3] == kEntryBytes)
        fresh = false;

    if (fresh) {
        if (idx_size || data_size) LOGI(kTag, "texture disk cache: other version or damaged, starting empty");
        if (!Trunc(data_fd_, 0) || !Trunc(idx_fd_, 0)) writes_ok_ = false;
        const uint32_t h[4] = {kMagic, kFormatVersion, kCodecRevision, uint32_t(kEntryBytes)};
        if (!PWriteAll(idx_fd_, h, sizeof(h), 0)) writes_ok_ = false;
        data_end_ = 0;
        idx_end_ = kHeaderBytes;
        return;
    }

    const size_t n = size_t((idx_size - kHeaderBytes) / kEntryBytes);
    // Stream the index in blocks instead of allocating a second copy of the
    // entire index (up to 128 MiB) while building the resident hash table.
    constexpr size_t kEntriesPerRead = 4096;
    static_assert(sizeof(DiskEntry) == kEntryBytes);
    std::vector<DiskEntry> entries(std::min(n, kEntriesPerRead));
    index_.reserve(n);
    uint64_t dropped = 0;
    for (size_t start = 0; start < n; start += entries.size()) {
        const size_t count = std::min(entries.size(), n - start);
        if (!PReadAll(idx_fd_, entries.data(), count * kEntryBytes, kHeaderBytes + uint64_t(start) * kEntryBytes)) {
            LOGW(kTag, "texture disk cache: index unreadable, starting empty");
            index_.clear();
            index_.rehash(0);
            if (!Trunc(data_fd_, 0) || !Trunc(idx_fd_, kHeaderBytes)) writes_ok_ = false;
            data_end_ = 0;
            idx_end_ = kHeaderBytes;
            return;
        }
        for (size_t i = 0; i < count; ++i) {
            const DiskEntry& e = entries[i];
            if (e.size == 0 || e.size > kMaxLevelBytes || e.offset > data_size || e.size > data_size - e.offset) {
                ++dropped;
                continue;
            }
            index_[e.key] = e;  // later entries replace earlier ones
        }
    }
    idx_end_ = kHeaderBytes + uint64_t(n) * kEntryBytes;
    if (idx_size != idx_end_ && !Trunc(idx_fd_, idx_end_)) writes_ok_ = false;  // drop a half-written last entry
    data_end_ = data_size;
    if (dropped) LOGW(kTag, "texture disk cache: %llu index entries point outside the data file", (unsigned long long)dropped);
}

bool TexDiskCache::Lookup(uint64_t key, uint64_t tag, uint8_t* out, size_t bytes,
                          stream_memory::TextureLevelCache* promote) {
    if (!Enabled()) return false;
    DiskEntry e;
    {
        std::lock_guard<std::mutex> lk(m_);
        auto it = index_.find(key);
        if (it == index_.end() || it->second.tag != tag || it->second.size != bytes) {
            misses_++;
            return false;
        }
        e = it->second;
    }
    // Read into ordinary memory and verify before touching `out`: the caller's destination may be GPU-visible
    // memory that is slow to read back.
    if (!bytes || bytes > kMaxLevelBytes) return false;
    // Keep ordinary reads hot but don't pin large temporary allocations on every calling thread.
    struct ReadScratch {
        std::unique_ptr<uint8_t[]> data;
        size_t capacity = 0;
    };
    thread_local ReadScratch scratch;
    std::unique_ptr<uint8_t[]> large;
    uint8_t* buf;
    if (bytes <= (4u << 20)) {
        if (scratch.capacity < bytes) {
            // Geometric growth, bounded by 4 MiB per thread. pread overwrites
            // every byte before checksum/copy, so zero initialization is wasted.
            const size_t capacity = std::max(bytes, std::min(scratch.capacity * 2, size_t(4u << 20)));
            scratch.data.reset(new uint8_t[capacity]);
            scratch.capacity = capacity;
        }
        buf = scratch.data.get();
    } else {
        large.reset(new uint8_t[bytes]);
        buf = large.get();
    }
    if (!PReadAll(data_fd_, buf, bytes, e.offset) || Hash64(buf, bytes, kSumSeed) != e.checksum) {
        corrupt_++;
        std::lock_guard<std::mutex> lk(m_);
        auto it = index_.find(key);
        if (it != index_.end() && it->second.offset == e.offset) index_.erase(it);
        return false;
    }
    memcpy(out, buf, bytes);
    // Promote verified disk data directly from ordinary memory, not the GPU mapping.
    if (promote) promote->Store(key, buf, bytes);
    hits_++;
    return true;
}

void TexDiskCache::Store(uint64_t key, uint64_t tag, const uint8_t* data, size_t bytes) {
    if (!Enabled() || !writes_ok_.load(std::memory_order_relaxed) || bytes == 0 || bytes > kMaxLevelBytes) return;
    {
        std::lock_guard<std::mutex> lk(m_);
        auto it = index_.find(key);
        if ((it != index_.end() && it->second.tag == tag) || pending_keys_.count(key)) return;  // already there
        if (data_end_ + pending_bytes_ + bytes > max_bytes_) {
            if (!full_logged_) {
                full_logged_ = true;
                LOGI(kTag, "texture disk cache full (%.0f MB): new levels are not stored (delete %s to start over)",
                     max_bytes_ / 1048576.0, data_path_.c_str());
            }
            dropped_++;
            return;
        }
        if (pending_bytes_ + bytes > kMaxPendingBytes) {
            dropped_++;
            return;
        }
        pending_keys_.insert(key);
        pending_bytes_ += bytes;
    }
    Item item{key, tag, std::vector<uint8_t>(data, data + bytes)};  // copied outside the lock
    {
        std::lock_guard<std::mutex> lk(m_);
        // The writer may have failed while the payload was copied outside the lock.
        if (!writes_ok_.load(std::memory_order_relaxed)) {
            pending_keys_.erase(key);
            pending_bytes_ -= bytes;
            idle_cv_.notify_all();
            return;
        }
        pending_.push_back(std::move(item));
    }
    cv_.notify_one();
}

void TexDiskCache::WriterMain() {
    std::vector<Item> batch;
    std::vector<DiskEntry> entries;
    std::unique_lock<std::mutex> lk(m_);
    for (;;) {
        cv_.wait(lk, [&] { return stop_ || !pending_.empty(); });
        if (pending_.empty()) {
            if (stop_) break;
            continue;
        }
        if (!writes_ok_.load()) {  // an earlier write failed: discard
            // Leave reservations for producers still copying; those producers
            // release their own reservations when they observe writes_ok_ == false.
            for (const Item& it : pending_) {
                pending_keys_.erase(it.key);
                pending_bytes_ -= it.data.size();
            }
            pending_.clear();
            idle_cv_.notify_all();
            continue;
        }
        batch.clear();
        size_t batch_bytes = 0;
        while (!pending_.empty() && (batch.empty() || batch_bytes < kBatchBytes)) {
            batch_bytes += pending_.front().data.size();
            batch.push_back(std::move(pending_.front()));
            pending_.pop_front();
        }
        writing_ = true;
        uint64_t off = data_end_;
        const uint64_t idx_off = idx_end_;
        lk.unlock();

        entries.clear();
        entries.reserve(batch.size());
        bool ok = true;
        for (const Item& it : batch) {
            if (!PWriteAll(data_fd_, it.data.data(), it.data.size(), off)) {
                ok = false;
                break;
            }
            entries.push_back({it.key, it.tag, off, uint32_t(it.data.size()), 0,
                               Hash64(it.data.data(), it.data.size(), kSumSeed)});
            off += it.data.size();
        }
        // Index after data: an entry never points at bytes that are not in the file.
        if (ok && !PWriteAll(idx_fd_, entries.data(), entries.size() * kEntryBytes, idx_off)) ok = false;

        lk.lock();
        if (ok) {
            for (const DiskEntry& e : entries) index_[e.key] = e;
            data_end_ = off;
            idx_end_ = idx_off + uint64_t(entries.size()) * kEntryBytes;
            stored_ += entries.size();
        } else {
            writes_ok_.store(false);
            LOGW(kTag, "texture disk cache: write failed (errno %d): no more levels are stored this run", errno);
            Trunc(data_fd_, data_end_);  // best effort: back to the last good state
            Trunc(idx_fd_, idx_end_);
        }
        for (const Item& it : batch) {
            pending_keys_.erase(it.key);
            pending_bytes_ -= it.data.size();
        }
        // Release payload memory before waiting for the next batch.
        batch.clear();
        writing_ = false;
        idle_cv_.notify_all();
    }
}

void TexDiskCache::Flush() {
    if (!Enabled()) return;
    std::unique_lock<std::mutex> lk(m_);
    idle_cv_.wait(lk, [&] { return pending_keys_.empty() && !writing_; });  // keys: also those not queued yet
}

TexDiskCache::Stats TexDiskCache::GetStats() const {
    Stats s;
    {
        std::lock_guard<std::mutex> lk(m_);
        s.entries = index_.size();
        s.data_bytes = data_end_;
    }
    s.hits = hits_;
    s.misses = misses_;
    s.corrupt = corrupt_;
    s.stored = stored_;
    s.dropped = dropped_;
    return s;
}

}  // namespace dsr::hle::nvn
