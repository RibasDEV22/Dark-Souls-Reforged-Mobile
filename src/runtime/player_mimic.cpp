#include "runtime/player_mimic.h"

// Inert JNI compatibility: no guest memory access, hooks, workers, save or gameplay authority.
namespace dsr::player_mimic {
void Install(Runtime& runtime) {  }
void SetWanted(bool wanted,bool invader) {  }
void SetReplayAttacks(bool enabled) {  }
void SetNetwork(bool enabled) {  }
int32_t ClientReturn(int32_t action) { return 0; }
int32_t VictoryBanner(int32_t action) { return -1; }
std::vector<int32_t> InvasionReward(int32_t action,int32_t token,int32_t souls,int32_t humanity,int32_t resin) { return {}; }
void SetInvasionRoster(bool blocked) {  }
bool ValidateNetworkState(const int32_t* words,size_t count) { return false; }
std::string NetworkStatus() { return "RNM foundation: legacy gameplay removed"; }
std::vector<int32_t> NetworkLocal() { return {}; }
std::vector<int32_t> CombatReceipts() { return {}; }
std::vector<int32_t> EnemyHealthSample() { return {}; }
void SetEnemyHealthAccess(bool enabled) {  }
bool EnemyHealthSubmit(const int32_t* words,size_t count) { return false; }
std::vector<int32_t> PvpReceipts() { return {}; }
bool PvpSubmit(int32_t slot,int32_t generation,int32_t map,int32_t damage) { return false; }
void SetWorldDiagnostics(bool enabled) {  }
void RequestHacTrial() {  }
std::string WorldDiagnostics() { return "RNM foundation: legacy gameplay removed"; }
std::vector<int32_t> WorldProbe() { return {}; }
void RequestWorldReset(uint32_t map) {  }
std::vector<int32_t> WorldResetStatus() { return {}; }
std::vector<int32_t> WorldGateStatus() { return {}; }
std::vector<int32_t> WorldRegistrySample() { return {}; }
int WorldRegistrySubmit(const int32_t* words,size_t count) { return -1; }
void WorldGateSubmit(const int32_t* words,size_t count) {  }
void NetworkSubmit(const int32_t* words,size_t count) {  }
uint64_t Health(bool mimic) { return 0; }
bool HasMimic() { return false; }
void SubmitLocal(const player_reader::MimicSource& source) {  }
const char* Status() { return "RNM foundation: legacy gameplay removed"; }
std::string AnimationStatus() { return "RNM foundation: legacy gameplay removed"; }
}
