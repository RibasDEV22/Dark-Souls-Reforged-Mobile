#include "hle/nvn/vesper_graphic_rendering/render_controller.h"
#include <cassert>
using namespace dsr::hle::nvn::vesper_graphic_rendering;
int main(){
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
