#include "runtime/render_pause.h"
#include <cassert>
#include <chrono>
#include <future>
using namespace dsr::render_pause;
int main() {
    for (unsigned mask=0; mask<32; ++mask) {
        const bool background=mask&1, hold=mask&2, requested=mask&4, authorized=mask&8, ready=mask&16;
        const auto expected=background||hold ? (background||!requested||!authorized||!ready ? Mode::Hard : Mode::Live) : Mode::Running;
        assert(Resolve(background,hold,requested,authorized,ready)==expected);
    }
    assert(SimulationStep(1.0f/60.0f,true)==0.0f);
    assert(SimulationStep(1.0f/60.0f,false)==1.0f/60.0f);
    Request request;
    assert(!request.Active());
    request.WaitForRelease();
    request.Set(true);
    auto waiting=std::async(std::launch::async,[&]{ request.WaitForRelease(); });
    assert(waiting.wait_for(std::chrono::milliseconds(20))==std::future_status::timeout);
    request.Set(false);
    assert(waiting.wait_for(std::chrono::seconds(1))==std::future_status::ready);
    assert(!request.Active());
}
