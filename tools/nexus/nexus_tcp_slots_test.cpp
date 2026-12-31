#include "nexus_tcp_slots.h"
#include <cassert>
#include <vector>
int main(){
    nexus::TcpSlots slots;
    std::vector<int> closed;
    auto close=[&](int fd){closed.push_back(fd);};
    assert(slots.empty()&&!slots.reserve(0,2000)&&!slots.reserve(1,80));
    auto* a=slots.reserve(1,2000);auto* b=slots.reserve(2,2001);
    assert(a&&b&&a!=b);
    a->fd=30;b->listener=31;
    assert(!slots.reserve(3,2000)&&!slots.reserve(1,2002));
    auto* c=slots.reserve(3,2002);auto* d=slots.reserve(4,2003);
    assert(c&&d&&!slots.reserve(5,2004));
    c->fd=32;d->fd=33;
    slots.release(*a,close);
    assert((closed==std::vector<int>{30})&&!slots.find(1)&&slots.find(2)==b);
    auto* e=slots.reserve(5,2000);
    assert(e==a&&!slots.find(1)&&slots.find(5)==e&&e->fd==-1);
    e->fd=34;
    slots.close_all(close);
    assert(slots.empty()&&(closed==std::vector<int>{30,34,31,32,33}));
    slots.close_all(close);
    assert(closed.size()==5);
}
