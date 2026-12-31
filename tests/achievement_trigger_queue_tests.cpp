#include "runtime/achievement_trigger_queue.h"

#include <cassert>
#include <thread>

int main() {
    dsr::AchievementTriggerQueue q;
    assert(!q.Record(-1) && !q.Record(41));
    assert(q.Record(26) && !q.Record(26));
    assert(q.Record(40));
    assert((q.Drain() == std::vector<int>{26, 40}));
    assert(q.Drain().empty() && !q.Record(26));
    q.Reset();
    for (int id = 0; id < 41; ++id) assert(q.Record(id));
    auto all = q.Drain();
    assert(all.size() == 41);
    for (int id = 0; id < 41; ++id) assert(all[id] == id);
    q.Reset();
    std::thread a([&] { for (int id = 0; id < 41; ++id) q.Record(id); });
    std::thread b([&] { for (int id = 40; id >= 0; --id) q.Record(id); });
    a.join(); b.join();
    assert(q.Drain().size() == 41);
}
