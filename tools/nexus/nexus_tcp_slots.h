#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace nexus {
// Caller serializes access alongside the global SDK lifecycle.
struct TcpSlot {
    std::int64_t handle=0;
    int fd=-1, listener=-1;
    bool connected=false;
    std::array<unsigned char,4> peer{};
    unsigned short local_port=0, peer_port=0;
};

class TcpSlots {
    std::array<TcpSlot,4> slots_{};
public:
    bool empty() const {
        for(const auto& slot:slots_)if(slot.handle!=0)return false;
        return true;
    }
    TcpSlot* find(std::int64_t handle) {
        if(handle<=0)return nullptr;
        for(auto& slot:slots_)if(slot.handle==handle)return &slot;
        return nullptr;
    }
    TcpSlot* reserve(std::int64_t handle,unsigned short port) {
        if(handle<=0||port<1024||find(handle))return nullptr;
        TcpSlot* free=nullptr;
        for(auto& slot:slots_){
            if(slot.handle!=0&&slot.local_port==port)return nullptr;
            if(slot.handle==0&&!free)free=&slot;
        }
        if(!free)return nullptr;
        *free=TcpSlot{};
        free->handle=handle;free->local_port=port;
        return free;
    }
    template<class Close> void release(TcpSlot& slot,Close close) {
        if(slot.fd>=0)close(slot.fd);
        if(slot.listener>=0&&slot.listener!=slot.fd)close(slot.listener);
        slot=TcpSlot{};
    }
    template<class Close> void close_all(Close close) {
        for(auto& slot:slots_)release(slot,close);
    }
};
}
