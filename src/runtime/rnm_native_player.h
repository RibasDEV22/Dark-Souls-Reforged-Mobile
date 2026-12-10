#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace dsr::rnm {
// Switch 1.0.0: 05bc76c consumes the basic 0x20-byte spatial record;
// 05bc5f0, 05bc604 and 05bc868 define its position/angle representation.
// DSRM wire format stays unchanged. This is a guest-local adapter only.
using SpatialRecord = std::array<uint8_t, 0x20>;
inline std::optional<SpatialRecord> Spatial(int32_t x, int32_t y, int32_t z, int32_t yaw) {
    if (x < -20000000 || x > 20000000 || y < -20000000 || y > 20000000 ||
        z < -20000000 || z > 20000000 || yaw < -3142 || yaw > 3142) return {};
    SpatialRecord out{};
    const std::array<float,3> p{x/1000.f,y/1000.f,z/1000.f};
    std::memcpy(out.data(),p.data(),12);
    const uint16_t kind=1;
    const uint32_t absent=0xffffffffu;
    constexpr double tau=6.283185307179586;
    const auto angle=uint32_t(int64_t(std::llround((double(yaw)/1000.0/tau+0.5)*65536.0)))&0xffffu;
    const uint32_t rotation=(0x8000u<<16)|angle;
    std::memcpy(out.data()+0x14,&kind,2);
    std::memcpy(out.data()+0x18,&absent,4);
    std::memcpy(out.data()+0x1c,&rotation,4);
    return out;
}
inline constexpr uint64_t kRemoteVtable=0x1b004a8;
inline constexpr uint64_t kSpatialReceive=0x05bc76c;
inline constexpr uint64_t kControllerUpdateBegin=0x02ba3a4;
inline constexpr uint64_t kControllerUpdateEnd=0x02baa98;
inline uint32_t ExpectedBl(uint64_t site,uint64_t target) {
    return 0x94000000u|(uint32_t((int64_t(target)-int64_t(site))/4)&0x03ffffffu);
}
} // namespace dsr::rnm
