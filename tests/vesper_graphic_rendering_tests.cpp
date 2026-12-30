#include "hle/nvn/vesper_graphic_rendering/render_controller.h"
#include "hle/nvn/vesper_graphic_rendering/queue_policy.h"
#include "hle/nvn/vesper_graphic_rendering/vulkan_context.h"
#include <cassert>
using namespace dsr::hle::nvn::vesper_graphic_rendering;

static VulkanVoidFunction DummyGetInstanceProcAddr(void*, const char*) {
    return nullptr;
}

int main(){
    VulkanContextSnapshot empty_context;
    assert(!empty_context.IsUsable());

    int handle_token = 0;
    VulkanContextSnapshot valid_context;
    valid_context.instance = &handle_token;
    valid_context.physical_device = &handle_token;
    valid_context.device = &handle_token;
    valid_context.original_graphics_queue = &handle_token;
    valid_context.filament_graphics_queue = &handle_token;
    valid_context.get_instance_proc_addr = &DummyGetInstanceProcAddr;
    valid_context.graphics_queue_family_index = 0;
    valid_context.original_graphics_queue_index = 0;
    valid_context.filament_graphics_queue_index = 1;
    valid_context.device_generation = 1;
    assert(valid_context.IsUsable());

    auto missing_filament_queue = valid_context;
    missing_filament_queue.filament_graphics_queue = nullptr;
    assert(!missing_filament_queue.IsUsable());

    auto missing_loader = valid_context;
    missing_loader.get_instance_proc_addr = nullptr;
    assert(!missing_loader.IsUsable());

    auto missing_generation = valid_context;
    missing_generation.device_generation = 0;
    assert(!missing_generation.IsUsable());
    const auto disabled_queues = PlanGraphicsQueues(3, false);
    assert(disabled_queues.device_queue_count == 1);
    assert(disabled_queues.original_queue_index == 0);
    assert(!disabled_queues.filament_reserved);

    const auto single_queue = PlanGraphicsQueues(1, true);
    assert(single_queue.device_queue_count == 1);
    assert(single_queue.original_queue_index == 0);
    assert(!single_queue.filament_reserved);

    const auto multi_queue = PlanGraphicsQueues(4, true);
    assert(multi_queue.device_queue_count == 2);
    assert(multi_queue.original_queue_index == 0);
    assert(multi_queue.filament_queue_index == 1);
    assert(multi_queue.filament_reserved);

    const auto no_queue = PlanGraphicsQueues(0, true);
    assert(no_queue.device_queue_count == 0);
    assert(!no_queue.filament_reserved);
 RenderController c;
 c.Configure(false);
 assert(c.State()==ControllerState::Disabled);
 auto r=c.Resolve(RenderDomain::WorldGeometry);
 assert(r.owner==RenderOwner::OriginalVulkan&&!r.used_fallback);
 c.Configure(true);
 assert(c.State()==ControllerState::AwaitingBackend);
 r=c.Resolve(RenderDomain::WorldGeometry);
 assert(r.owner==RenderOwner::OriginalVulkan&&r.used_fallback);
 assert(!c.SetDomainMigrated(RenderDomain::WorldGeometry,true));
 c.SetFilamentBackendReady(true);
 assert(c.State()==ControllerState::BackendReady);
 assert(c.SetDomainMigrated(RenderDomain::WorldGeometry,true));
 r=c.Resolve(RenderDomain::WorldGeometry);
 assert(r.owner==RenderOwner::Filament&&!r.used_fallback);
 r=c.Resolve(RenderDomain::WorldMaterials);
 assert(r.owner==RenderOwner::OriginalVulkan&&!r.used_fallback);
 c.MarkBackendFailed();
 assert(c.State()==ControllerState::Failed&&c.MigratedCount()==0);
 r=c.Resolve(RenderDomain::WorldGeometry);
 assert(r.owner==RenderOwner::OriginalVulkan&&r.used_fallback);
 c.Configure(false);
 assert(c.State()==ControllerState::Disabled&&c.MigratedCount()==0);
 return 0;
}
