#pragma once
#include "runtime/mimic_animation/animation_state.h"
#include "runtime/mimic_animation/critical_actions.h"
#include "runtime/mimic_animation/offline_defense.h"
#include "runtime/mimic_runtime_access.h"
namespace dsr::player_mimic::animation {
using runtime_access::Heap;
void InstallHooks(Runtime& runtime);
void ClearAnimation();
void ResetLocalDiagnostics();
struct LocalCounters { unsigned hooks,replayed,skipped; };
LocalCounters GetLocalCounters();
void ResetLocalHistory(LocalState& state,bool full=false);
void SampleOfflineDefense(const Heap&,uintptr_t local,DefenseSet& destination,std::array<DefenseKey,2>& baseline,bool& initialized);
void ReplayLocalDefense(const Runtime&,const Heap&,uintptr_t local,uintptr_t entity,LocalState&,const DefenseCatalog&,Clock::time_point now);
void ReplayLocalAttacks(const Runtime&,const Heap&,uintptr_t local,uintptr_t entity,LocalState&,Clock::time_point spawned,Clock::time_point now,const DefenseCatalog* reserved=nullptr);
void TickLocalPassive(const Runtime&,const Heap&,uintptr_t local,uintptr_t entity,LocalState&,Clock::time_point spawned,Clock::time_point now);
void TickLocalClips(const Runtime&,const Heap&,uintptr_t local,uintptr_t entity,LocalState&,bool following,Clock::time_point now);
CriticalObservation ReadActiveCritical(const Heap&,uintptr_t actor);
void CaptureSnapshot(const Runtime&,const Heap&,uintptr_t local,NetState&,NetHints&,unsigned epoch=0,uint32_t map=0);
void ObserveNetworkActions(const Heap&,uintptr_t local,uint32_t map,unsigned epoch,const NetState&,Clock::time_point now);
network_animation::ActionBatch NetworkActionBatch(Clock::time_point now);
void ResetNetworkActions();
void TickRemote(const Runtime&,const Heap&,uintptr_t local,uintptr_t entity,Clock::time_point spawned,size_t index,RemoteState&,const NetState&,const NetHints&,const network_animation::ActionBatch&,Clock::time_point sampled,Clock::time_point now);
void TickPassiveRemote(const Runtime&,const Heap&,uintptr_t local,uintptr_t entity,Clock::time_point spawned,size_t index,RemoteState&,const NetState&,Clock::time_point sampled,Clock::time_point now);
std::string PassiveGraphStatus();
void SuspendRemote(size_t index);
void DetachRemote(size_t index);
RemoteState PreserveOnRetirement(const RemoteState&);
void StartRemote(size_t index,RemoteState&,bool generationChanged);
void Diagnose(const Runtime&,const Heap&,uintptr_t local,uintptr_t entity,LocalState&,Clock::time_point now);
std::string LocalStatus();
std::string NetworkStatus();
} // namespace dsr::player_mimic::animation
