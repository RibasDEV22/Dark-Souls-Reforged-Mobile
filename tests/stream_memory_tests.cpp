#include "hle/nvn/stream_memory_policy.h"
#include "hle/nvn/tex_disk_cache.h"
#include "hle/nvn/parallel.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <array>
#include <algorithm>

using namespace dsr::hle::nvn;
int main() {
    // Every task must run exactly once, including uneven tails and consecutive batches.
    auto& pool = WorkPool::Get();
    auto checkPool = [&pool] {
        for (size_t n : {size_t(0), size_t(1), size_t(2), size_t(17), size_t(1031), size_t(8193)}) {
            std::vector<std::atomic<unsigned>> seen(n);
            std::vector<size_t> values(n, 0);
            pool.Run(n, [&](size_t i) {
                assert(i < n);
                seen[i].fetch_add(1, std::memory_order_relaxed);
                values[i] = i + 1;
            });
            for (size_t i = 0; i < n; ++i) {
                assert(seen[i].load() == 1);
                assert(values[i] == i + 1);
            }
        }
    };
    std::thread caller(checkPool);
    for (int i = 0; i < 16; ++i) checkPool();
    caller.join();
    std::array<uint8_t, 80> src{}, dst{};
    for (size_t i=0;i<src.size();++i) src[i]=uint8_t(i+1);
    for (size_t n=0;n<=64;++n) {
        dst.fill(0xAA);
        const size_t p=(n+15)&~size_t(15);
        stream_memory::CopyPadded(dst.data(),src.data(),n,p);
        assert(std::equal(src.begin(),src.begin()+n,dst.begin()));
        for(size_t i=n;i<p;++i) assert(dst[i]==0);
        for(size_t i=p;i<dst.size();++i) assert(dst[i]==0xAA);
    }
    stream_memory::TextureLevelCache cache(16);
    cache.Store(1,src.data(),8); cache.Store(2,src.data()+8,8);
    assert(cache.Lookup(1,dst.data(),8));
    cache.Store(3,src.data()+16,8);
    assert(!cache.Lookup(2,dst.data(),8));
    assert(cache.Lookup(1,dst.data(),8));
    assert(cache.Lookup(3,dst.data(),8));
    cache.Store(1,src.data(),16);
    assert(cache.Bytes()==16 && !cache.Lookup(3,dst.data(),8));
    cache.Store(4,src.data(),17); assert(cache.Bytes()==16);
    cache.Clear(); assert(cache.Bytes()==0);
    cache.Store(10,src.data(),8); cache.Store(11,src.data()+8,8);
    assert(cache.Lookup(10,dst.data(),8));
    cache.SetLimit(8); assert(cache.Bytes()==8 && cache.Limit()==8);
    assert(cache.Lookup(10,dst.data(),8) && !cache.Lookup(11,dst.data(),8));
    cache.SetLimit(0); cache.Store(12,src.data(),8); assert(cache.Bytes()==0);
    cache.SetLimit(16); cache.Store(12,src.data(),8); assert(cache.Bytes()==8);
    cache.Clear();
    char dir[]="/tmp/dsr-stream-test-XXXXXX";
    assert(mkdtemp(dir));
    {
        TexDiskCache disk;
        disk.Open(dir,1024*1024);
        uint64_t tag=TexDiskCache::Tag(src.data(),16);
        disk.Store(5,tag,src.data(),16);
        disk.Flush();
        assert(!disk.Lookup(5,tag+1,dst.data(),16,&cache));
        assert(cache.Bytes()==0);
        assert(disk.Lookup(5,tag,dst.data(),16,&cache));
        assert(cache.Bytes()==16);
        dst.fill(0);
        assert(cache.Lookup(5,dst.data(),16));
        assert(std::equal(src.begin(),src.begin()+16,dst.begin()));
    }
    // Cross the index chunk boundary, reopen, and verify the last partial block.
    {
        TexDiskCache disk;
        disk.Open(dir, 32u << 20);
        for (uint64_t i = 100; i < 4300; ++i) disk.Store(i, i + 1, src.data(), 16);
        std::vector<uint8_t> big((4u << 20) + 1, 0xAB);
        disk.Store(9000, 9001, big.data(), big.size());
        disk.Flush();
    }
    {
        TexDiskCache disk;
        disk.Open(dir, 32u << 20);
        for (uint64_t i : {100u, 4194u, 4195u, 4299u}) {
            assert(disk.Lookup(i, i + 1, dst.data(), 16));
            assert(std::equal(src.begin(), src.begin()+16, dst.begin()));
        }
        std::vector<uint8_t> big((4u << 20) + 1);
        assert(disk.Lookup(9000, 9001, big.data(), big.size()));
        assert(std::all_of(big.begin(), big.end(), [](uint8_t v) { return v == 0xAB; }));
    }
    std::filesystem::remove_all(dir);
    std::puts("Streaming memory and disk promotion: PASS");
}
