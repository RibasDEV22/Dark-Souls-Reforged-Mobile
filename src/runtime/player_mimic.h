#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <cstddef>

namespace dsr {
struct Runtime;
namespace player_reader { struct MimicSource; }

namespace player_mimic {
inline constexpr size_t kNetworkStateWords=123,kNetworkHintWords=4,kNetworkPeers=5;
inline constexpr size_t kNetworkLegacyFrameWords=kNetworkPeers*(kNetworkStateWords+3);
inline constexpr size_t kNetworkFrameWords=kNetworkPeers*(kNetworkStateWords+kNetworkHintWords+3)+2;
inline constexpr size_t kNetworkOldCombatFrameWords=kNetworkPeers*(kNetworkStateWords+kNetworkHintWords+5+3)+2;
inline constexpr size_t kNetworkCombatWords=64;
inline constexpr size_t kNetworkCombatFrameWords=kNetworkPeers*(kNetworkStateWords+kNetworkHintWords+kNetworkCombatWords+3)+2;
void Install(Runtime& runtime);
inline constexpr size_t kNetworkRoleFrameWords=kNetworkCombatFrameWords+1+kNetworkPeers;
inline constexpr size_t kNetworkActionWords=36;
inline constexpr size_t kNetworkActionFrameWords=kNetworkRoleFrameWords+1+kNetworkPeers*kNetworkActionWords;
bool SetWanted(bool wanted,bool invader=false,int palette=-1);
bool MimicPendingOrPresent();
void SetReplayAttacks(bool enabled);
void SetReplayDefense(bool enabled);
int DefenseCapture(int kind); // 0 status, 1 guard, 2 parry
void SetNetwork(bool enabled);
int32_t ClientReturn(int32_t action);
int32_t VictoryBanner(int32_t action);
std::vector<int32_t> InvasionReward(int32_t action,int32_t token,int32_t souls,int32_t humanity,int32_t resin);
void SetInvasionRoster(bool blocked);
bool ValidateNetworkState(const int32_t* words,size_t count);
std::string NetworkStatus();
std::vector<int32_t> NetworkLocal();
std::vector<int32_t> CombatReceipts();
std::vector<int32_t> EnemyHealthSample();
void SetEnemyHealthAccess(bool enabled);
bool EnemyHealthSubmit(const int32_t* words,size_t count);
std::vector<int32_t> PvpReceipts();
bool PvpSubmit(int32_t slot,int32_t generation,int32_t map,int32_t damage,int32_t reaction,int32_t reactionSlot,
               int32_t pairParam,int32_t pairStates,int32_t age,int32_t sequence,int32_t pairInstance,
               int32_t impact,int32_t stabilityBefore,int32_t stabilityAfter,int32_t reactionToken,int32_t presentationStages,
               const std::string& participant,const std::string& session);
std::vector<int32_t> PvpAlignmentReceipts();
bool PvpAlignmentSubmit(int32_t slot,int32_t generation,int32_t map,int32_t damage,int32_t reaction,int32_t reactionSlot,
               int32_t pairParam,int32_t pairStates,int32_t age,int32_t sequence,int32_t pairInstance,
               int32_t impact,int32_t stabilityBefore,int32_t stabilityAfter,int32_t reactionToken,int32_t presentationStages,
               const std::string& participant,const std::string& session,
               int32_t valid,int32_t x,int32_t y,int32_t z,int32_t yaw,int32_t alignmentFrame);
void SetWorldDiagnostics(bool enabled);
void SetEntityLabAccess(bool enabled);
bool PrepareEntityLab();
bool SpawnEntityLab(int index,int team,int distanceCm);
bool BatchEntityLab(int action);
std::string EntityLabCatalog();
std::string EntityLabStatus();

int SetWalkingEstus(bool enabled);
int WalkingEstusStatus();
void RequestHacTrial();
std::string WorldDiagnostics();
std::vector<int32_t> WorldProbe();
void RequestWorldReset(uint32_t map);
std::vector<int32_t> WorldResetStatus();
std::vector<int32_t> WorldGateStatus();
std::vector<int32_t> WorldRegistrySample();
int WorldRegistrySubmit(const int32_t* words,size_t count);
void WorldGateSubmit(const int32_t* words,size_t count);
void NetworkSubmit(const int32_t* words,size_t count);
uint64_t Health(bool mimic);
bool HasMimic();
void SubmitLocal(const player_reader::MimicSource& source);
const char* Status();
std::string AnimationStatus();
}
}
