#pragma once
// AAPCS64 values are marshaled explicitly; never reinterpret a Win64 calling
// convention as AAPCS64. The existing HLE definitions provide the real signature.
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <new>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace dsr::arch::x64 {
struct Frame {
    std::array<uint64_t, 31> x{};
    std::array<std::array<uint64_t, 2>, 32> v{};
    uint64_t sp = 0, pc = 0;
    uint32_t pstate = 0, fpcr = 0, fpsr = 0;
    std::vector<uint64_t> stack_args; // initial host-to-guest arguments beyond registers
};
using Bridge = bool (*)(uintptr_t, Frame&, std::string&);
void RegisterBridge(uintptr_t target, Bridge bridge);
bool DispatchBridge(uintptr_t target, Frame& frame, std::string& error);
bool ReadMemory(uint64_t address, void* out, size_t size);
bool WriteMemory(uint64_t address, const void* in, size_t size);
bool CheckWritableMemory(uint64_t address, size_t size);
bool Execute(Frame& frame, std::string& error);
void NotifyCodeChanged();
bool CurrentGuestStack(uintptr_t* base, size_t* size);
bool ConfigureGuestStack(void* supplied,size_t size);
uintptr_t CurrentGuestReturnAddress();
uintptr_t CurrentGuestFrameAddress();

template<class T>
inline constexpr bool Scalar = !std::is_reference_v<T> &&
    (std::is_null_pointer_v<T> || std::is_pointer_v<T> || std::is_enum_v<T> || std::is_integral_v<T> ||
     std::is_same_v<T, float> || std::is_same_v<T, double>) && sizeof(T) <= 8;
template<class T> constexpr bool Floating = std::is_same_v<T, float> || std::is_same_v<T, double>;
template<class T> uint64_t Encode(T value) {
    if constexpr (std::is_null_pointer_v<T>) return 0;
    else if constexpr (std::is_pointer_v<T>) return reinterpret_cast<uintptr_t>(value);
    else if constexpr (std::is_same_v<T, float>) return std::bit_cast<uint32_t>(value);
    else if constexpr (std::is_same_v<T, double>) return std::bit_cast<uint64_t>(value);
    else return static_cast<uint64_t>(value);
}
template<class T> T Decode(uint64_t bits) {
    if constexpr (std::is_null_pointer_v<T>) return nullptr;
    else if constexpr (std::is_pointer_v<T>) return reinterpret_cast<T>(uintptr_t(bits));
    else if constexpr (std::is_same_v<T, float>) return std::bit_cast<float>(uint32_t(bits));
    else if constexpr (std::is_same_v<T, double>) return std::bit_cast<double>(bits);
    else if constexpr (std::is_same_v<T, bool>) return (bits & 0xff) != 0;
    else return static_cast<T>(bits);
}
struct Cursor {
    unsigned gp = 0, fp = 0;
    uint64_t spill = 0;
    bool valid = true;
    template<class T> T Read(Frame& frame) {
        uint64_t bits = 0;
        if constexpr (Floating<T>) {
            if (fp < 8) return Decode<T>(frame.v[fp++][0]);
        } else {
            if (gp < 8) return Decode<T>(frame.x[gp++]);
        }
        // AAPCS64 scalar stack slots are naturally aligned, minimum 8 bytes.
        if (frame.sp > UINT64_MAX - spill || !ReadMemory(frame.sp + spill, &bits, sizeof(T))) valid = false;
        spill += 8;
        return Decode<T>(bits);
    }
    template<class T> void Pack(Frame& frame, T value) {
        if constexpr (Floating<T>) {
            if (fp < 8) frame.v[fp++][0] = Encode(value); else frame.stack_args.push_back(Encode(value));
        } else {
            if (gp < 8) frame.x[gp++] = Encode(value); else frame.stack_args.push_back(Encode(value));
        }
    }
};
template<class T> constexpr bool ReturnScalar() {
    if constexpr (std::is_void_v<T>) return true;
    else return Scalar<T>;
}
template<class R, class... Args>
bool CallTyped(uintptr_t target, Frame& f, std::string& error) {
    if constexpr (!ReturnScalar<R>() || !(Scalar<Args> && ...)) {
        error = "Unsupported HLE aggregate/reference ABI; explicit adapter required";
        return false;
    } else {
        Cursor cursor;
        // List initialization sequences AAPCS64 argument decoding left-to-right.
        auto args = std::tuple<Args...>{cursor.Read<Args>(f)...};
        if (!cursor.valid) { error = "Unreadable HLE stack arguments"; return false; }
        auto fn = reinterpret_cast<R (*)(Args...)>(target);
        if constexpr (std::is_void_v<R>) std::apply(fn, args);
        else {
            R value = std::apply(fn, args);
            if constexpr (Floating<R>) f.v[0] = {Encode(value), 0};
            else f.x[0] = Encode(value);
        }
        return true;
    }
}
// Explicit adapters for known AAPCS64 indirect results. The caller supplies
// writable result storage in x8; placement-new avoids a shallow copy of
// nontrivial C++ objects. Do not infer homogeneous aggregates here.
template<class R,class... Args>
bool CallIndirect(uintptr_t target,Frame& f,std::string& error) {
    static_assert((Scalar<Args>&&...));
    Cursor cursor;
    auto args=std::tuple<Args...>{cursor.Read<Args>(f)...};
    if(!cursor.valid||f.x[8]%alignof(R)||!CheckWritableMemory(f.x[8],sizeof(R))){
        error="Invalid indirect result storage";return false;
    }
    auto fn=reinterpret_cast<R(*)(Args...)>(target);
    std::apply([&](auto... values){new(reinterpret_cast<void*>(uintptr_t(f.x[8]))) R(fn(values...));},args);
    return true;
}
template<class R,class... Args>
void* IndirectTarget(R(*fn)(Args...)) {
    RegisterBridge(uintptr_t(fn),&CallIndirect<R,Args...>);return reinterpret_cast<void*>(fn);
}
template<class R, class... Args>
void* TypedTarget(R (*fn)(Args...)) {
    auto target = reinterpret_cast<uintptr_t>(fn);
    RegisterBridge(target, &CallTyped<R, Args...>);
    return reinterpret_cast<void*>(target);
}
template<class R, class... Args>
void* TypedTarget(R (*fn)(Args...) noexcept) {
    return TypedTarget(static_cast<R (*)(Args...)>(fn));
}
// Variadic host routines cannot be automatically marshaled. Fail closed at
// dispatch until their format-specific guest va_list adapters are installed.
template<class R, class... Args>
void* TypedTarget(R (*fn)(Args..., ...)) {
    return reinterpret_cast<void*>(fn);
}

template<class R, class... Args>
void* TypedTarget(R (*fn)(Args..., ...) noexcept) {
    return reinterpret_cast<void*>(fn);
}

template<class R, class... Args>
bool PackCall(Frame& f, const void* entry, Args... args) {
    if constexpr (!ReturnScalar<R>() || !(Scalar<Args> && ...)) return false;
    else {
        f.pc = reinterpret_cast<uintptr_t>(entry);
        Cursor cursor;
        (cursor.Pack(f, args), ...);
        return cursor.valid;
    }
}
} // namespace dsr::arch::x64
