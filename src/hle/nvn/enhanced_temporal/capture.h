#pragma once
#include <chrono>
#include <cmath>
#include <cstdint>
#include "hle/nvn/enhanced_rendering/camera_motion.h"

namespace dsr::hle::nvn::temporal {
using Clock = std::chrono::steady_clock;
using Camera = dsr::enhanced_rendering::MotionCamera;
using Vec3 = dsr::enhanced_rendering::MotionVec;

// Immutable metadata for a real world image. Never store guest image pointers
// across frames: the renderer owns their lifetime and may retire/reuse them.
struct Frame {
    uint32_t id = 0, width = 0, height = 0, format = 0;
    bool clean_hud = false;
    bool current_depth_verified = false;
    Clock::time_point time{};
    Camera camera{};
};

enum class Reject : uint8_t { None, Warmup, Invalid, Gap, Geometry, Cadence };
struct Pair {
    Frame previous{}, current{};
    Reject reject = Reject::Warmup;
    float seconds = 0.f;
    bool valid() const { return reject == Reject::None; }
};

inline bool ValidFrame(const Frame& f) {
    return f.width >= 32 && f.height >= 32 && f.format != 0;
}

// Previous color is a dedicated renderer-owned GPU image. Commit only after
// its copy has been successfully recorded on the ordered graphics queue.
class History {
public:
    void Reset() { valid_ = false; previous_ = {}; }
    void Commit(const Frame& f) {
        if (!ValidFrame(f)) { Reset(); return; }
        previous_ = f;
        valid_ = true;
    }
    Pair Inspect(const Frame& f) const {
        Pair p{previous_, f, Reject::Warmup, 0.f};
        if (!ValidFrame(f)) { p.reject = Reject::Invalid; return p; }
        if (!valid_) return p;
        // Unsigned subtraction deliberately supports uint32_t wraparound.
        if (uint32_t(f.id - previous_.id) != 1u) {
            p.reject = Reject::Gap; return p;
        }
        if (f.width != previous_.width || f.height != previous_.height ||
            f.format != previous_.format || f.clean_hud != previous_.clean_hud) {
            p.reject = Reject::Geometry; return p;
        }
        p.seconds = std::chrono::duration<float>(f.time - previous_.time).count();
        if (!std::isfinite(p.seconds) || p.seconds < 0.004f || p.seconds > 0.100f) {
            p.reject = Reject::Cadence; return p;
        }
        p.reject = Reject::None;
        return p;
    }
private:
    Frame previous_{};
    bool valid_ = false;
};

struct Motion {
    float x = 0.f, y = 0.f;
    bool valid = false;
};

inline bool Finite(Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
inline bool ValidCamera(const Camera& c) {
    using dsr::enhanced_rendering::MotionDot;
    if (!c.valid || !Finite(c.right) || !Finite(c.up) || !Finite(c.forward) ||
        !std::isfinite(c.sx) || !std::isfinite(c.sy) ||
        c.sx < 0.15f || c.sx > 10.f || c.sy < 0.15f || c.sy > 10.f) return false;
    const auto unit = [](Vec3 v) { return std::fabs(MotionDot(v,v)-1.f) < 0.03f; };
    return unit(c.right) && unit(c.up) && unit(c.forward) &&
        std::fabs(MotionDot(c.right,c.up)) < 0.06f &&
        std::fabs(MotionDot(c.right,c.forward)) < 0.06f &&
        std::fabs(MotionDot(c.up,c.forward)) < 0.06f;
}

inline bool RotationCompatible(const Pair& p) {
    using dsr::enhanced_rendering::MotionDot;
    if (!p.valid() || !ValidCamera(p.previous.camera) || !ValidCamera(p.current.camera))
        return false;
    const Camera& a = p.previous.camera;
    const Camera& b = p.current.camera;
    // A conservative angular/zoom discontinuity guard. Not a scene-cut
    // detector; a stationary camera can still observe a completely new scene.
    return MotionDot(a.forward,b.forward) >= 0.975f &&
           MotionDot(a.right,b.right) >= 0.975f &&
           MotionDot(a.up,b.up) >= 0.975f &&
           std::fabs(b.sx/a.sx-1.f) <= 0.035f &&
           std::fabs(b.sy/a.sy-1.f) <= 0.035f;
}

// Rotation-only reprojection of a ray in current camera NDC into previous
// camera NDC. Result = current - previous (forward displacement in NDC).
// Translation, depth/parallax, jitter and object motion are not inferred.
// Callers must establish guest clip-space Y convention before using in UV.
inline Motion CameraMotionAtNdc(const Pair& p, float x, float y) {
    using dsr::enhanced_rendering::MotionDot;
    if (!RotationCompatible(p) || !std::isfinite(x) || !std::isfinite(y) ||
        std::fabs(x) > 1.f || std::fabs(y) > 1.f) return {};
    const Camera& a = p.previous.camera;
    const Camera& b = p.current.camera;
    const float u = x/b.sx, v = y/b.sy;
    const Vec3 ray{b.forward.x + u*b.right.x + v*b.up.x,
                   b.forward.y + u*b.right.y + v*b.up.y,
                   b.forward.z + u*b.right.z + v*b.up.z};
    const float z = MotionDot(ray,a.forward);
    if (!std::isfinite(z) || z <= 0.01f) return {};
    const float px = a.sx*MotionDot(ray,a.right)/z;
    const float py = a.sy*MotionDot(ray,a.up)/z;
    if (!std::isfinite(px) || !std::isfinite(py) ||
        std::fabs(px) > 1.25f || std::fabs(py) > 1.25f) return {};
    return {x-px, y-py, true};
}
} // namespace dsr::hle::nvn::temporal
