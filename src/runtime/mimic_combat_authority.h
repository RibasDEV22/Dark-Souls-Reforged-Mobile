#pragma once
#include "runtime/mimic_death/death_resolver.h"
#include "runtime/mimic_animation/native_pair_observer.h"
#include "runtime/mimic_animation/pair_clip_runtime.h"
#include "runtime/mimic_parry_policy.h"
// Included after the combat runtime's binding and verified call-site helpers.
// Native authority adapter for offline Mimics and registered remote Mimics
// in each local world. No forced HP writes or global protection overrides.
namespace dsr::player_mimic::combat::authority {
inline constexpr uint64_t kHitProcess=0x2d6b88,kHitApply=0x2d7adc,kSetHp=0x2cf8cc;
inline constexpr uint64_t kHitEffects=0x2d85e0,kHitImpulse=0x2d9170,kHitReaction=0x2d9428,kHitEquilibrium=0x2d9a68;
inline constexpr uint64_t kHitDeferredReaction=0x2d96b4,kHitDeferredReactionEnd=0x2d975c;
inline constexpr uint64_t kPairContact=0x2d6364,kPairContactCaller=0x319454,kPairContactCallerEnd=0x319568;
inline constexpr uint64_t kHitEligibility=0x2d5eec,kHitEligibilityEnd=0x2d6020,kNativeFactionAllows=0x378884;
inline std::atomic<unsigned> factionHooks{0},factionAllowed{0},factionBlocked{0},factionNativeRejected{0};
inline constexpr uint64_t kNpcVtable=0x1b02148,kPlayerVtable=0x1b02b20;
inline std::atomic<bool> processHook{false},applyHook{false},equilibriumGateHook{false};
inline std::atomic<bool> pairProcessApplyHook{false};
inline std::atomic<unsigned> processDirectCandidates{0},processTailCandidates{0},processTailSites{0};
inline std::atomic<unsigned> pairAdmissions{0},pairAdmitted{0},pairApplyVisual{0};
// An unverified nested Apply remains visual-only if its binding changes
// during Process. Authorized contacts still use native damage mode.
struct IncomingPairScope {
    uintptr_t victim=0,attacker=0;
    IncomingPairScope* previous=nullptr;
    static inline thread_local IncomingPairScope* current=nullptr;
    IncomingPairScope(uintptr_t v,uintptr_t a,bool enabled):victim(enabled?v:0),attacker(enabled?a:0),previous(current){current=this;}
    ~IncomingPairScope(){current=previous;}
    IncomingPairScope(const IncomingPairScope&)=delete;
    IncomingPairScope& operator=(const IncomingPairScope&)=delete;
    static bool Matches(uintptr_t v,uintptr_t a){
        for(auto* s=current;s;s=s->previous)if(s->victim==v&&s->attacker==a&&v&&a)return true;
        return false;
    }
};
// The visual admission permission is independent of incoming HP authority.
// Both valid initiator and recipient paths can choose native special slots.
struct PairAnimationScope {
    uintptr_t previous;
    explicit PairAnimationScope(uintptr_t replica):previous(nativePairAdmissionReplica){
        if(replica)nativePairAdmissionReplica=replica;
    }
    ~PairAnimationScope(){nativePairAdmissionReplica=previous;}
    PairAnimationScope(const PairAnimationScope&)=delete;
};
inline std::atomic<bool> pairContactHook{false};
inline std::atomic<unsigned> pairContactCalls{0},pairContactValidated{0},pairContactOutgoing{0},pairContactIncoming{0},
    pairContactResiduals{0},pairContactIncomingHp{0},pairNativeRecoverySkipped{0};
// Track nested damage and the single eligible local paired hit.
struct PairDamageScope {
    uintptr_t victim=0,attacker=0;
    PairDamageScope* previous=nullptr;
    int32_t accounted=0;
    bool logicalZero=false,receiptPublished=false;
    animation::CriticalObservation publishedReaction{};
    bool localIncoming=false,setterCalled=false,suppressNativeIncoming=false,pairedAction=false;
    unsigned candidates=0;
    int32_t candidateDamage=0,candidateImpact=0;
    bool impactSuppressed=false;
    void Offer(int32_t value,int32_t impact,bool suppress){
        if(!localIncoming)return;
        if(candidates<2)++candidates;
        candidateDamage=value;
        candidateImpact=impact;
        impactSuppressed=suppress||impact<=0;
    }
    static inline thread_local PairDamageScope* current=nullptr;
    PairDamageScope(uintptr_t v,uintptr_t a,bool paired=false):
        victim(v),attacker(a),previous(current),
        pairedAction(paired||(previous&&previous->victim==v&&previous->attacker==a&&previous->pairedAction)){current=this;}
    ~PairDamageScope(){current=previous;}
    PairDamageScope(const PairDamageScope&)=delete;
    static PairDamageScope* Find(uintptr_t v,uintptr_t a){
        if(!v||!a)return nullptr;
        for(auto* p=current;p;p=p->previous)if(p->victim==v&&p->attacker==a)return p;
        return nullptr;
    }
    static bool Matches(uintptr_t v,uintptr_t a){return Find(v,a)!=nullptr;}
    static bool Published(uintptr_t v,uintptr_t a){
        for(auto* p=current;p;p=p->previous)
            if(p->victim==v&&p->attacker==a&&p->receiptPublished)return true;
        return false;
    }
    static void MarkPublished(uintptr_t v,uintptr_t a){
        for(auto* p=current;p;p=p->previous)
            if(p->victim==v&&p->attacker==a)p->receiptPublished=true;
    }
    static void MarkReactionPublished(uintptr_t v,uintptr_t a,animation::CriticalObservation reaction){
        if(!reaction.Valid())return;
        for(auto* p=current;p;p=p->previous)if(p->victim==v&&p->attacker==a)p->publishedReaction=reaction;
    }
    static void Account(uintptr_t v,uintptr_t a,int32_t damage,bool terminal){
        for(auto* p=current;p;p=p->previous)if(p->victim==v&&p->attacker==a){
            if(damage>0&&p->accounted<=10000000-damage)p->accounted+=damage;
            p->logicalZero|=terminal;
        }
    }
};
inline std::atomic<unsigned> processHits{0},applyHits{0},visualHits{0},hpChanged{0},hpUnchanged{0},otherTargets{0},identityRejected{0};
inline std::atomic<unsigned> invasionBlocked{0},pvpHits{0},pvpHpChanged{0};
inline std::atomic<unsigned> npcInvaderLocalBlocked{0},npcInvaderReplicaBlocked{0};
inline std::atomic<unsigned> pvpIncoming{0},pvpOutgoing{0},pvpIncomingReduced{0},pvpOutgoingReduced{0},pvpProcessed{0};
inline std::atomic<unsigned> hpHooks{0},setterCalls{0},applySites{0},processSites{0};
inline std::atomic<unsigned> pvpNativeEntries{0},pvpNativeApply{0},pvpPolicyNative{0},pvpRecovery{0},pvpNoHp{0};
inline std::atomic<unsigned> pvpLocalRecovery{0},presentationHooks{0};
inline std::atomic<unsigned> offlineNativeContacts{0},offlineNativeEffects{0},offlineNativeImpulses{0};
inline std::atomic<unsigned> offlineNativeReactions{0},offlineNativeReactionTracks{0};
inline std::atomic<unsigned> offlineNpcReactionCandidates{0},offlineNpcReactionForwarded{0};
inline std::atomic<unsigned> offlineNpcReactionPairBlocked{0},offlineNpcReactionStages{0};
inline std::atomic<unsigned> offlineNpcReactionTracks{0},offlineNpcReactionNoTrack{0};
inline std::atomic<unsigned> offlineNpcReactionSideEffects{0};
inline std::atomic<unsigned> offlineNpcReactionObserved{0},offlineNpcReactionPreflightRejected{0};
inline std::atomic<unsigned> offlineNpcReactionNoImpact{0},offlineNpcReactionModeBlocked{0};
inline std::atomic<unsigned> offlineNpcReactionIdentityBlocked{0},offlineNpcReactionPostRejected{0};
inline std::atomic<unsigned> offlineNpcReactionStoredContextMissing{0};
inline std::atomic<unsigned> offlineNpcDeferredRequested{0},offlineNpcDeferredDispatched{0};
inline std::atomic<unsigned> offlineNpcDeferredRejected{0},offlineNpcDeferredContextCleared{0};
inline std::atomic<unsigned> offlineNpcSourceDeferredDispatched{0},offlineNpcSourceDeferredRejected{0};
inline std::atomic<unsigned> onlineNpcReactionCandidates{0},onlineNpcReactionDispatched{0},onlineNpcReactionRejected{0},onlineNpcReactionNoTrack{0},onlineNpcReactionSideEffects{0};
inline std::atomic<unsigned> offlineNpcEquilibriumGated{0},offlineNpcEquilibriumGateUnavailable{0};
inline std::atomic<unsigned> onlineNpcEquilibriumGated{0},onlineNpcEquilibriumGateUnavailable{0};
inline std::atomic<unsigned> deferredPresentationHooks{0};
inline std::atomic<unsigned> pvpCalculated{0},pvpProduced{0},pvpProducerRejected{0},pvpNativeSuppressed{0},pvpConfirmedFallback{0};
inline std::atomic<unsigned> pvpScopedAdmission{0},pvpPairAdmission{0},pvpIncomingNoHp{0},pvpOutgoingNoHp{0};
// Authority is scoped to the actual native call stack, never a network
// receipt or a wall-clock grace period. Identity is checked again on use.
struct NativeContactScope {
    NativeContactKey key{};
    Binding binding{};
    animation::CriticalObservation priorReaction{};
    impact::Change recovered{};
    impact::Feedback feedback{};
    uintptr_t recoveredProfile=0;
    bool impactCaptured=false,impactJournaled=false,ordinaryImpactAllowed=false,offlineObservation=false,offlineForwardObservation=false;
    bool suppressEquilibriumObservation=false;
    NativeContactScope* previous=nullptr;
    static inline thread_local NativeContactScope* current=nullptr;
    NativeContactScope(uintptr_t v,uintptr_t a,const void* payload,const Binding& b,bool enabled,bool pairDispatch=false,
                       animation::CriticalObservation prior={},bool ordinaryImpact=false,bool offline=false,
                       bool offlineForward=false,bool suppressEquilibrium=false):
        key{enabled?v:0,enabled?a:0,reinterpret_cast<uintptr_t>(payload),pairDispatch},
        binding(b),priorReaction(prior),ordinaryImpactAllowed(ordinaryImpact),offlineObservation(offline),
        offlineForwardObservation(offlineForward),suppressEquilibriumObservation(suppressEquilibrium),
        previous(current){current=this;}
    ~NativeContactScope(){current=previous;}
    NativeContactScope(const NativeContactScope&)=delete;
    NativeContactScope& operator=(const NativeContactScope&)=delete;
    static bool Matches(uintptr_t v,uintptr_t a,const void* payload,const Binding& b){
        for(auto* s=current;s;s=s->previous)
            if(s->key.Matches(v,a,reinterpret_cast<uintptr_t>(payload))&&SameBinding(s->binding,b))return true;
        return false;
    }
    static NativeContactScope* FindOrdinary(uintptr_t v,uintptr_t a,const void* payload,const Binding& b){
        for(auto* s=current;s;s=s->previous)
            if(!s->key.pairDispatch&&s->key.Matches(v,a,reinterpret_cast<uintptr_t>(payload))&&SameBinding(s->binding,b))return s;
        return nullptr;
    }
    static bool VisualOnlyMatches(uintptr_t v,uintptr_t a,uintptr_t payload){
        for(auto* s=current;s;s=s->previous)
            if((s->offlineForwardObservation||s->suppressEquilibriumObservation)&&
               s->key.Matches(v,a,payload))return true;
        return false;
    }
    static bool OfflineForwardMatches(uintptr_t v,uintptr_t a,uintptr_t payload){
        for(auto* s=current;s;s=s->previous)
            if(s->offlineForwardObservation&&s->key.Matches(v,a,payload))return true;
        return false;
    }
    static bool VisualOnlyEquilibriumMatches(uintptr_t v,uintptr_t a){
        for(auto* s=current;s;s=s->previous)
            if((s->offlineForwardObservation||s->suppressEquilibriumObservation)&&
               s->key.victim==v&&s->key.attacker==a&&v&&a)return true;
        return false;
    }
    static bool OfflineForwardActorsMatch(uintptr_t v,uintptr_t a){
        for(auto* s=current;s;s=s->previous)
            if(s->offlineForwardObservation&&s->key.victim==v&&s->key.attacker==a&&v&&a)return true;
        return false;
    }
    static void Presented(uintptr_t v,uintptr_t a,uintptr_t payload,impact::Stage stage){
        bool observedRead=false;
        animation::CriticalObservation observed{};
        for(auto* s=current;s;s=s->previous)
            if(s->key.Matches(v,a,payload)){
                const bool firstStage=!s->feedback.Dispatched(stage);
                s->feedback.Mark(stage);
                if(s->offlineObservation&&firstStage){
                    if(stage==impact::Stage::Effects)++offlineNativeEffects;
                    else if(stage==impact::Stage::Impulse)++offlineNativeImpulses;
                    else if(stage==impact::Stage::Reaction)++offlineNativeReactions;
                }
                if(s->offlineForwardObservation&&firstStage&&stage==impact::Stage::Reaction)
                    ++offlineNpcReactionStages;
                if(stage==impact::Stage::Reaction&&(s->binding.actor==a||s->binding.actor==v)&&v!=a){
                    if(!observedRead){
                        Heap heap;
                        observed=animation::ReadActiveCritical(heap,v);
                        observedRead=true;
                    }
                    if(animation::NewCritical(s->priorReaction,observed)){
                        s->feedback.reactionTrack=observed.id;
                        s->feedback.reactionSlot=observed.slot;
                        s->feedback.reactionToken=observed.token;
                        if(s->offlineObservation)++offlineNativeReactionTracks;
                    }
                }
            }
    }
    static bool MatchesPair(uintptr_t v,uintptr_t a,const Binding& b){
        for(auto* s=current;s;s=s->previous)
            if(s->key.pairDispatch&&s->key.Matches(v,a,0)&&SameBinding(s->binding,b))return true;
        return false;
    }
};
inline std::atomic<unsigned> invaderContact{0},invaderAuthorized{0},invaderOutgoingApplied{0},invaderReceipts{0};
inline std::atomic<unsigned> botRawIncoming{0},botRawOutgoing{0};
inline std::atomic<unsigned> hostProcessHits{0},hostApplyHits{0},hostHpChanged{0},hostHpUnchanged{0};
inline std::atomic<unsigned> clientProcessHits{0},clientApplyHits{0},clientHpChanged{0},clientHpUnchanged{0},unboundHits{0};
inline std::atomic<uint32_t> lastMode{0},lastProtect{0},lastWorldProtect{0},lastTargetFlags{0},lastDamageBits{0};
inline std::atomic<int32_t> lastDamage{0},lastBefore{0},lastAfter{0};
inline std::atomic<uint64_t> lastTargetClass{0};
// Logical terminal HP is tracked separately from the temporary presentation
// HP. Only an owned replica may be staged; never stage the actual player.
struct TerminalMark { uintptr_t actor=0,profile=0; int32_t key=0; Clock::time_point at{}; };
inline std::mutex terminalMutex;
inline std::array<TerminalMark,6> terminalMarks{};
inline std::atomic<unsigned> deferredFatal{0};
inline Clock::time_point TerminalAt(const Heap& heap,uintptr_t actor){
    std::lock_guard lock(terminalMutex);
    for(const auto& m:terminalMarks)
        if(m.actor==actor&&actor&&heap.Contains(actor,0x510)&&
           heap.Read<uintptr_t>(actor+0x508)==m.profile&&heap.Read<int32_t>(actor+0x500)==m.key)return m.at;
    return {};
}
inline bool MarkedTerminal(const Heap& heap,uintptr_t actor){return TerminalAt(heap,actor)!=Clock::time_point{};}
inline void ClearTerminal(uintptr_t actor){
    std::lock_guard lock(terminalMutex);
    for(auto& m:terminalMarks)if(m.actor==actor)m={};
}
inline bool StageTerminal(const Heap& heap,const Binding& b){
    const auto& rt=GetRuntime();const auto live=ReadLivePlayerTable(rt,heap);
    if(!live||b.manager!=live.manager||!RegisteredMimic(rt,heap,live,b.actor,b.profile,b.key)||
       !b.actor||b.slot<1||b.slot>5||heap.Read<uintptr_t>(live.entries+b.slot*0x38)!=b.actor||!heap.Contains(b.actor,0x510)||
       heap.Read<uintptr_t>(b.actor+0x508)!=b.profile||heap.Read<int32_t>(b.actor+0x500)!=b.key)return false;
    std::lock_guard lock(terminalMutex);
    auto& mark=terminalMarks[b.slot];
    if(mark.actor!=b.actor||mark.profile!=b.profile||mark.key!=b.key){
        mark={b.actor,b.profile,b.key,Clock::now()};++deferredFatal;
        death::ArmFatalTrace(heap,b.actor,b.slot);
    }
    return true;
}
struct Scope {
    uintptr_t victim=0;
    Scope* parent=nullptr;
    bool setterCalled=false;
    bool deferReplica=false,logicalZero=false,suppressNativeIncoming=false;
    Binding replica{};
};
inline thread_local Scope* currentHit=nullptr;
struct ScopedHit {
    Scope scope{};
    explicit ScopedHit(uintptr_t victim):scope{victim,currentHit}{currentHit=&scope;}
    ~ScopedHit(){currentHit=scope.parent;}
    ScopedHit(const ScopedHit&)=delete;
    ScopedHit& operator=(const ScopedHit&)=delete;
};
inline bool Registered(const Runtime& rt,const Heap& heap,const Binding& b,
                       uintptr_t manager,uintptr_t entries,uintptr_t local,bool offline){
    return b.actor&&b.actor!=local&&b.profile&&b.profile!=heap.Read<uintptr_t>(local+0x508)&&b.manager==manager&&b.slot>=1&&b.slot<6&&
       ReservedMimicKey(b.key)&&(!offline||b.key==32765||b.key==32766)&&
       heap.Contains(b.actor,0x510)&&heap.Contains(b.profile,0x640)&&
       heap.Read<uintptr_t>(b.actor)==rt.main.Addr(kPlayerVtable)&&
       heap.Read<uintptr_t>(b.actor+0x508)==b.profile&&
       heap.Read<int32_t>(b.actor+0x500)==b.key&&
       heap.Read<uintptr_t>(entries+b.slot*0x38)==b.actor;
}
inline bool FreshBinding(const Binding& b){
    const auto age=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-b.at).count();
    return b.at!=Clock::time_point{}&&age>=0&&age<=kMaxAge;
}
// Resolve the NPC -> player direction before Eligible's player-attacker
// binding gate. NPCs deliberately have no player combat binding.
inline bool BlockNpcInvaderContact(const Runtime& rt,const Heap& heap,uintptr_t victim,uintptr_t attacker){
    if(!netEnabled.load()||!victim||!attacker||victim==attacker||
       !heap.Contains(attacker,sizeof(uintptr_t))||!heap.Contains(victim,0x510)||
       heap.Read<uintptr_t>(attacker)!=rt.main.Addr(kNpcVtable)||
       heap.Read<uintptr_t>(victim)!=rt.main.Addr(kPlayerVtable))return false;
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!live)return false;
    if(victim==live.local){
        const auto key=heap.Read<int32_t>(live.local+0x500);
        const bool valid=!ReservedMimicKey(key)&&key==heap.Read<int32_t>(live.profile+0x10)&&
            invasion::LocalInvaderProtectionActive();
        if(!invasion::BlockIncomingNpcHit(netEnabled.load(),true,invasion::localRole.load(),valid))return false;
        ++npcInvaderLocalBlocked;return true;
    }
    // Never protect an offline diagnostic bot, an arbitrary phantom, or a
    // recycled slot. Only the active online combat binding determines role.
    std::lock_guard lock(combatMutex);
    if(!netEnabled.load())return false;
    for(const auto& b:targets){
        if(b.actor!=victim||b.role!=invasion::Role::Invader||b.generation<=0||
           b.receiptEpoch!=receiptEpoch.load())continue;
        const bool valid=Registered(rt,heap,b,live.manager,live.entries,live.local,false)&&
            heap.Read<int32_t>(b.profile+0x10)==b.key;
        if(invasion::BlockIncomingNpcHit(true,true,b.role,valid)){
            ++npcInvaderReplicaBlocked;return true;
        }
    }
    return false;
}
inline bool ReservedActor(const Runtime& rt,const Heap& heap,uintptr_t actor){
    return heap.Contains(actor,0x510)&&heap.Read<uintptr_t>(actor)==rt.main.Addr(kPlayerVtable)&&
        ReservedMimicKey(heap.Read<int32_t>(actor+0x500));
}
inline bool LiveOnlineBinding(const Binding& b){
    return netEnabled.load()&&b.generation>0&&b.map>0&&b.receiptEpoch==receiptEpoch.load()&&
        invasion::SessionRole(int32_t(b.role))&&FreshBinding(b);
}
inline HitAuthority Eligible(const Runtime& rt,const Heap& heap,uintptr_t victim,uintptr_t attacker,Binding* accepted=nullptr,
                             const void* payload=nullptr,bool verifiedPairDispatch=false){
    if(!victim||!attacker||victim==attacker)return HitAuthority::None;
    // Also enforce at Process and Apply: not all native contacts traverse the
    // early faction predicate (e.g. a different native hit mode).
    if(BlockNpcInvaderContact(rt,heap,victim,attacker))return HitAuthority::Blocked;
    const bool online=netEnabled.load(),offline=offlineBound.load()&&hasInstance.load();
    // A retired replica can still have an active attack collider during
    // teardown. Treat only the reserved player class/key as a candidate;
    // never gate an ordinary local player, NPC or environmental contact.
    const bool reserved=ReservedActor(rt,heap,attacker);
    if(!online&&!offline&&!reserved)return HitAuthority::None;
    const auto invalid=reserved?HitAuthority::Blocked:HitAuthority::None;
    if(!heap.Contains(victim,0x4b8)||!heap.Contains(attacker,0x510))return invalid;
    uintptr_t manager=0;
    std::memcpy(&manager,reinterpret_cast<const void*>(rt.main.Addr(0x22cf620)),sizeof(manager));
    if(!heap.Contains(manager,0x68)||heap.Read<int32_t>(manager+0x30)!=6)return invalid;
    const auto entries=heap.Read<uintptr_t>(manager+0x38);
    const auto local=heap.Read<uintptr_t>(manager+0x60);
    if(!heap.Contains(entries,6*0x38)||!heap.Contains(local,0x510)||
       heap.Read<uintptr_t>(entries)!=local||heap.Read<uintptr_t>(local)!=rt.main.Addr(kPlayerVtable))
        return invalid;
    const auto table=heap.Read<uintptr_t>(victim);
    const auto base=rt.main.Addr(0);
    lastTargetClass=table>=base?uint64_t(table-base):0;
    Binding a{},v{};bool aOffline=false,vOffline=false;
    {
        std::lock_guard lock(combatMutex);
        if(offline&&offlineTarget.actor==attacker){a=offlineTarget;aOffline=true;}
        if(offline&&offlineTarget.actor==victim){v=offlineTarget;vOffline=true;}
        if(online)for(const auto& b:targets){
            if(!a.actor&&b.actor==attacker)a=b;
            if(!v.actor&&b.actor==victim)v=b;
        }
    }
    const bool aLocal=attacker==local,vLocal=victim==local;
    const auto localRole=online?invasion::localRole.load():invasion::Role::Host;
    const bool reservedVictim=ReservedActor(rt,heap,victim);
    const bool victimNeedsBinding=RequiresReplicaBinding(vLocal,reservedVictim,v.actor!=0);
    bool victimBindingValid=false;
    if(victimNeedsBinding){
        victimBindingValid=v.actor&&Registered(rt,heap,v,manager,entries,local,vOffline)&&
            FreshBinding(v)&&(vOffline||LiveOnlineBinding(v))&&
            heap.Read<int32_t>(v.profile+0x10)==v.key;
        if(!victimBindingValid){
            if(v.actor)++identityRejected;
            else ++unboundHits;
            ++guardUnbound;
            return HitAuthority::Blocked;
        }
    }
    if(!aLocal&&!Registered(rt,heap,a,manager,entries,local,aOffline)){
        if(a.actor)++identityRejected;
        else if(reserved)++unboundHits;
        const bool boundMimicVictim=victimBindingValid&&table==rt.main.Addr(kPlayerVtable);
        const bool npcAttacker=heap.Read<uintptr_t>(attacker)==rt.main.Addr(kNpcVtable);
        if(reserved||a.actor||
           RejectUnboundPlayerSource(aLocal,a.actor!=0,boundMimicVictim,npcAttacker)){
            ++guardUnbound;return HitAuthority::Blocked;
        }
        return HitAuthority::None;
    }
    if((!aLocal&&MarkedTerminal(heap,attacker))||(!vLocal&&MarkedTerminal(heap,victim)))return HitAuthority::Blocked;
    if(!aLocal&&!aOffline){
        if(!LiveOnlineBinding(a)||heap.Read<int32_t>(attacker+0x388)<=0||
           heap.Read<int32_t>(a.profile+0x10)!=a.key){
            ++guardUnbound;return HitAuthority::Blocked;
        }
        // Fresh contacts still require a live remote action. A nested call
        // may reuse the exact live binding and native descriptor checked by
        // its parent, even when Process advanced/replaced the animation.
        // PairContact can also attest an exact reciprocal native node after
        // independent caller/parameter validation, not visual-only playback.
        const bool scoped=vLocal&&NativeContactScope::Matches(victim,attacker,payload,a);
        const bool verified=vLocal&&verifiedPairDispatch;
        if(!scoped&&!verified){
            if(!GuardAttack(heap,a,Clock::now()))return HitAuthority::Blocked;
            if(vLocal){
                const auto pair=animation::native_pair::Read(rt,heap,local,attacker);
                if(pair&&pair.remoteState!=1&&pair.remoteState!=3)return HitAuthority::Blocked;
            }
        }else if(scoped)++pvpScopedAdmission;
        else ++pvpPairAdmission;
    }
    const auto aRole=aLocal?localRole:a.role;
    const bool vReplica=!vLocal&&table==rt.main.Addr(kPlayerVtable)&&victimBindingValid;
    const auto target=table==rt.main.Addr(kNpcVtable)?invasion::Target::Npc:
                      (vLocal||vReplica)?invasion::Target::Player:invasion::Target::Other;
    const auto vRole=vLocal?localRole:v.role;
    const bool diagnosticPair=(!online)&&(aOffline||vOffline);
    const auto decision=diagnosticPair?
        invasion::DecideOfflineHit(aRole,vRole,target,aOffline,vOffline):
        invasion::DecideHit(aRole,vRole,target,!aLocal,vReplica);
    if(decision==invasion::HitDecision::Block)return HitAuthority::Blocked;
    if(decision!=invasion::HitDecision::Authorize){if(target==invasion::Target::Player)++pvpPolicyNative;if(!aLocal)++otherTargets;return HitAuthority::None;}
    if((!aLocal&&!FreshBinding(a))||(vReplica&&!FreshBinding(v))||
       (vReplica&&!vOffline&&!LiveOnlineBinding(v))||heap.Read<int32_t>(victim+0x388)<=0)
        return HitAuthority::Blocked;
    if(accepted){if(!aLocal)*accepted=a;else if(vReplica)*accepted=v;}
    return LocalAuthority(aOffline||vOffline,online,netHosting.load());
}
// Observe player-class contacts even if policy later rejects the binding.
inline bool PlayerContact(const Runtime& rt,const Heap& heap,uintptr_t victim,uintptr_t attacker){
    return victim&&attacker&&victim!=attacker&&heap.Contains(victim,0x510)&&heap.Contains(attacker,0x510)&&
        heap.Read<uintptr_t>(victim)==rt.main.Addr(kPlayerVtable)&&
        heap.Read<uintptr_t>(attacker)==rt.main.Addr(kPlayerVtable);
}
// 02d5eec checks the target's live collision state before consulting
// 0378884, which indexes the native TeamType attack matrix. Body/ghost
// rendering is unrelated to that matrix. Override only its single call
// within hit eligibility, never the global faction getter or actor memory.
inline void ArmParryEligibilityTrace(const Runtime& rt,const Heap& heap,const Binding& b,uintptr_t victim,uintptr_t attacker);
inline uintptr_t FactionAllows(uintptr_t attacker,uintptr_t victim){
    const auto& rt=GetRuntime();
    const auto native=Call<uintptr_t>(rt,kNativeFactionAllows,attacker,victim);
    if(!netEnabled.load()||!invasion::SessionRole(int32_t(invasion::localRole.load())))return native;
    Heap heap;
    if(BlockNpcInvaderContact(rt,heap,victim,attacker)){++factionBlocked;return 0;}
    // Previously replica PvE never reached Eligible here. A native
    // faction denial could discard the contact before Process/Apply
    // could grant its existing role-checked damage authority.
    const bool playerContact=PlayerContact(rt,heap,victim,attacker);
    const bool npcVictim=heap.Contains(victim,0x4b8)&&heap.Read<uintptr_t>(victim)==rt.main.Addr(kNpcVtable);
    if(!CheckFactionContact(playerContact,ReservedActor(rt,heap,attacker),npcVictim))return native;
    Binding b{};
    const auto decision=Eligible(rt,heap,victim,attacker,&b);
    if(decision==HitAuthority::Blocked){++factionBlocked;return 0;}
    if((decision==HitAuthority::Host||decision==HitAuthority::Client)&&invasion::SessionRole(int32_t(b.role))){
        ++factionAllowed;
        if(!(native&1u))++factionNativeRejected;
        if(playerContact)ArmParryEligibilityTrace(rt,heap,b,victim,attacker);
        return 1;
    }
    return native;
}
inline int32_t CalculatedWord(const void* payload,size_t offset){
    float value=0.f;std::memcpy(&value,static_cast<const std::byte*>(payload)+offset,sizeof(value));
    return impact::CalculatedAmount(value);
}
inline bool LocalHpProtected(const Runtime& rt,const Heap& heap,uintptr_t victim,const void* payload,
                             uint32_t hpFlags,uint32_t targetFlags,uint8_t worldFlags){
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId||!heap.Contains(victim,0x510))return true;
    const auto controller=animation::Controller(heap,victim);
    if(!controller)return true;
    const auto flag=[](uintptr_t address){uint8_t value=0;std::memcpy(&value,reinterpret_cast<const void*>(address),1);return value!=0;};
    const auto* bytes=static_cast<const uint8_t*>(payload);
    const auto effects=heap.Read<uintptr_t>(victim+0x248);
    // Native Apply also clamps protected terminal HP through this effect
    // lookup. Use the same read-only query, with the original local manager.
    const bool effectProtected=effects&&(!heap.Contains(effects,0x28)||!TextTarget(rt,rt.main.Addr(0x33e24c))||
        (Call<uint64_t>(rt,0x33e24c,effects,0xebu)&1u));
    return impact::ProtectedHp(hpFlags,targetFlags,
        worldFlags||flag(rt.main.Addr(0x22cf658))||flag(rt.main.Addr(0x22cf661)),
        (heap.Read<uint8_t>(controller+0xa0)&4u)!=0,
        bytes&&(bytes[0x179]||bytes[0x17a]),effectProtected);
}
// Frame-thread completion of an ordinary, locally witnessed impact.
// The validated network receipt owns its amount only if local Apply had
// no amount. No forced animation or replay of a native descriptor.
inline bool RecoverReceiptStability(const Runtime& rt,const Heap& heap,const Binding& b,
                                    uintptr_t victim,const impact::Feedback& witness,int32_t amount,
                                    impact::Feedback& result){
    if(amount<=0||!witness.receiptStabilityEligible)return false;
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!live||live.local!=victim||live.manager!=b.manager||!LiveOnlineBinding(b)||
       !RegisteredMimic(rt,heap,live,b.actor,b.profile,b.key)||
       heap.Read<int32_t>(victim+0x388)<=0||animation::native_pair::ReadNode(heap,victim).address||
       animation::ReadActiveCritical(heap,victim).Valid())return false;
    uint32_t targetFlags=0;std::memcpy(&targetFlags,reinterpret_cast<const void*>(victim+0x275),4);
    uint8_t worldFlags=0,stabilityGate=0;
    std::memcpy(&worldFlags,reinterpret_cast<const void*>(rt.main.Addr(0x22cf662)),1);
    std::memcpy(&stabilityGate,reinterpret_cast<const void*>(rt.main.Addr(0x22cf65a)),1);
    const auto hpFlags=heap.Read<uint32_t>(victim+0x4b0);
    const bool protectedNow=stabilityGate||(hpFlags&(1u<<10))||
        LocalHpProtected(rt,heap,victim,nullptr,hpFlags,targetFlags,worldFlags);
    const auto current=heap.Read<int32_t>(victim+0x398),cap=heap.Read<int32_t>(victim+0x39c);
    const auto expected=impact::ReceiptStability(witness,current,cap,amount,protectedNow);
    if(expected==current)return false;
    Write<int32_t>(victim+0x398,expected);
    if(heap.Read<int32_t>(victim+0x398)!=expected)return false;
    result.stabilityBefore=current;result.stabilityAfter=expected;
    result.stabilityRecovered=true;
    ++impactReceiptStabilityRecovered;
    if(impact::CrossedBalance(current,expected,cap))++impactReceiptBalanceCrossed;
    return true;
}
inline void Capture(const Runtime& rt,const Heap& heap,uintptr_t victim,const void* payload,uintptr_t flags){
    lastMode=uint32_t(flags);
    lastProtect=heap.Read<uint32_t>(victim+0x4b0);
    // 0x275 is unaligned; Heap::Read<uint32_t> would silently return zero.
    uint32_t protection=0;std::memcpy(&protection,reinterpret_cast<const void*>(victim+0x275),4);
    lastTargetFlags=protection;
    uint8_t global=0;
    std::memcpy(&global,reinterpret_cast<const void*>(rt.main.Addr(0x22cf662)),1);
    lastWorldProtect=global;
    uint32_t bits=0;std::memcpy(&bits,static_cast<const std::byte*>(payload)+0x18c,4);
    lastDamageBits=bits;
    lastDamage=CalculatedWord(payload,0x18c);
}
inline bool IdlePairNode(const Heap& heap,uintptr_t actor){
    if(!heap.Contains(actor,0x510))return false;
    const auto node=heap.Read<uintptr_t>(actor+0x3e8);
    return heap.Contains(node,0xb0)&&heap.Read<uintptr_t>(node+8)==actor&&
        heap.Read<uint8_t>(node+0x20)==0;
}
// Bounded diagnostics: report only the first occurrence and powers of two.
enum class PairReject : unsigned { Hooks, Binding, Payload, Identity, Manager, Isolation, Health, LocalNode, RemoteNode, Count };
inline std::array<std::atomic<unsigned>,static_cast<unsigned>(PairReject::Count)> pairRejects{};
inline std::atomic<unsigned> pairMarkerMissing{0},pairMarkerSeen{0},pairNativeUnobserved{0};
inline bool RejectPair(PairReject reason){
    const auto index=static_cast<unsigned>(reason);
    const unsigned count=pairRejects[index].fetch_add(1,std::memory_order_relaxed)+1;
    if(count && !(count&(count-1)))
        LOGI("MimicCombat","pair admission rejected reason=%u count=%u",index,count);
    return false;
}
inline bool CanAdmitPair(const Runtime& rt,const Heap& heap,const Binding& b,
                                 uintptr_t victim,uintptr_t attacker,const void* payload,uintptr_t arg5,bool incoming,
                                 bool entityTarget=false){
    if(!payload||!netEnabled.load())return RejectPair(PairReject::Hooks);
    const auto bytes=static_cast<const uint8_t*>(payload);
    // Distinguish ordinary contacts from marked candidates and exclusions.
    if(bytes[0xb5]!=1){++pairMarkerMissing;return false;}
    ++pairMarkerSeen;
    if(!pairProcessApplyHook.load()||hpHooks.load()!=2)return RejectPair(PairReject::Hooks);
    if(b.receiptEpoch!=receiptEpoch.load()||!FreshBinding(b))return RejectPair(PairReject::Binding);
    if(!IncomingPairCandidate(true,true,bytes[0xb5],bytes[0x114],arg5))return RejectPair(PairReject::Payload);
    const auto live=ReadLivePlayerTable(rt,heap);
    const auto local=incoming?victim:attacker,replica=entityTarget?attacker:(incoming?attacker:victim);
    if(!live||(!entityTarget&&live.local!=local)||b.actor!=replica||b.manager!=live.manager)
        return RejectPair(PairReject::Identity);
    if(!heap.Contains(live.manager,0x548)||heap.Read<int32_t>(live.manager+0x544)!=0)
        return RejectPair(PairReject::Manager);
    if(!RegisteredMimic(rt,heap,live,replica,b.profile,b.key))return RejectPair(PairReject::Identity);
    if(entityTarget){
        // Reuse the same validated handle resolver used by PAS. This scope
        // permits native animation selection only; it never authorizes HP.
        if(incoming||b.role==invasion::Role::Invader||
           !heap.Contains(victim,0x510)||
           animation::native_pair::ResolveEntityHandle(rt,heap,live,heap.Read<uint32_t>(victim+8))!=victim)
            return RejectPair(PairReject::Identity);
        if(!IsolatedAnimationGraphs(heap,victim,attacker))return RejectPair(PairReject::Isolation);
    }else if(!IsolatedAnimation(rt,heap,local,replica))return RejectPair(PairReject::Isolation);
    if(heap.Read<int32_t>(victim+0x388)<=0||heap.Read<int32_t>(attacker+0x388)<=0)
        return RejectPair(PairReject::Health);
    if(!IdlePairNode(heap,entityTarget?victim:local))return RejectPair(PairReject::LocalNode);
    if(!IdlePairNode(heap,replica))return RejectPair(PairReject::RemoteNode);
    return true;
}
// Read-only evidence from existing, validated animation readers. No clip
// ID is classified as a parry until confirmed by a native success signal.
inline std::atomic<unsigned> parryCandidates{0},reversedPairEntries{0},parryNativeStateChanges{0};
inline ParryProbe ProbeParryTracks(const Heap& heap,uintptr_t actor){
    ParryProbe result{};
    const auto component=animation::Component(heap,actor),slots=animation::Slots(heap,component);
    if(!component||!slots)return result;
    for(size_t i=0;i<kParryProbeSlots.size();++i){
        const int slot=kParryProbeSlots[i];
        const auto record=slots+size_t(slot)*0xa8;
        if(!heap.Contains(record,0xa8))return {};
        const auto track=animation::ReadTimeline(heap,component,slot);
        result.tracks[i]={heap.Read<int32_t>(record),track.id,track.token,
            heap.Read<uint8_t>(record+0xa1)!=0&&!animation::SlotLoops(heap,slots,slot),
            !track.loop&&track.state>=1&&track.state<3};
    }
    if(animation::Component(heap,actor)!=component||animation::Slots(heap,component)!=slots)return {};
    result.valid=true;return result;
}
inline ParryNativeState ProbeParryNativeState(const Heap& heap,uintptr_t actor){
    ParryNativeState result{};
    if(!heap.Contains(actor,0x4b8))return result;
    result.hp=heap.Read<int32_t>(actor+0x388);
    result.stability=heap.Read<int32_t>(actor+0x398);
    result.stabilityCap=heap.Read<int32_t>(actor+0x39c);
    result.hpFlags=heap.Read<uint32_t>(actor+0x4b0);
    std::memcpy(&result.targetFlags,reinterpret_cast<const void*>(actor+0x275),sizeof(result.targetFlags));
    result.critical=animation::ReadActiveCritical(heap,actor);
    result.valid=true;
    return result;
}
inline bool SameParryNativeState(const ParryNativeState& a,const ParryNativeState& b){
    if(!a.valid||!b.valid)return a.valid==b.valid;
    const bool sameCritical=a.critical.Valid()==b.critical.Valid()&&
        (!a.critical.Valid()||animation::SameCritical(a.critical,b.critical));
    return a.hp==b.hp&&a.stability==b.stability&&a.stabilityCap==b.stabilityCap&&
        a.hpFlags==b.hpFlags&&a.targetFlags==b.targetFlags&&sameCritical;
}
inline void LogParryNativeBaseline(const ParryTrace& trace){
    const auto logSide=[&](const char* side,const ParryNativeState& state){
        if(!state.valid)return;
        LOGI("MimicParryState",
            "baseline contact=%llu origin=%s incoming=%d peer=%d gen=%d map=%d side=%s hp=%d stability=%d/%d hpFlags=%08x targetFlags=%08x critical=%d/%d/%d",
            static_cast<unsigned long long>(trace.serial),trace.eligibilityOnly?"eligibility":"process",
            int(trace.incoming),trace.binding.logicalSlot,trace.binding.generation,trace.binding.map,side,
            state.hp,state.stability,state.stabilityCap,static_cast<unsigned>(state.hpFlags),
            static_cast<unsigned>(state.targetFlags),state.critical.id,state.critical.slot,state.critical.token);
    };
    logSide("attacker",trace.attackerNativePrior);
    logSide("defender",trace.defenderNativePrior);
}
inline void LogParryNativeChange(const ParryTrace& trace,const char* side,
                                 const ParryNativeState& before,const ParryNativeState& after,
                                 int64_t now,bool delayed){
    if(!before.valid||!after.valid||SameParryNativeState(before,after))return;
    const auto n=parryNativeStateChanges.fetch_add(1,std::memory_order_relaxed)+1;
    const auto& a=before.critical;const auto& b=after.critical;
    LOGI("MimicParryState",
        "change=%u contact=%llu origin=%s delayed=%d age=%lld incoming=%d peer=%d gen=%d map=%d side=%s hp=%d->%d stability=%d/%d->%d/%d hpFlags=%08x->%08x targetFlags=%08x->%08x critical=%d/%d/%d->%d/%d/%d",
        n,static_cast<unsigned long long>(trace.serial),trace.eligibilityOnly?"eligibility":"process",
        int(delayed),static_cast<long long>(now-trace.clock.contact),int(trace.incoming),
        trace.binding.logicalSlot,trace.binding.generation,trace.binding.map,side,
        before.hp,after.hp,before.stability,before.stabilityCap,after.stability,after.stabilityCap,
        static_cast<unsigned>(before.hpFlags),static_cast<unsigned>(after.hpFlags),
        static_cast<unsigned>(before.targetFlags),static_cast<unsigned>(after.targetFlags),
        a.id,a.slot,a.token,b.id,b.slot,b.token);
}
inline bool ValidParryTrace(const Runtime& rt,const Heap& heap,const ParryTrace& trace){
    const auto& b=trace.binding;
    const auto peer=trace.incoming?trace.attacker:trace.victim;
    const auto live=ReadLivePlayerTable(rt,heap);
    return trace.serial&&netEnabled.load()&&b.receiptEpoch==receiptEpoch.load()&&
        live&&live.local==trace.local&&live.manager==b.manager&&
        RegisteredMimic(rt,heap,live,peer,b.profile,b.key)&&FreshBinding(b)&&
        heap.Contains(trace.victim,0x510)&&heap.Contains(trace.attacker,0x510)&&
        heap.Read<int32_t>(trace.victim+0x388)>0&&heap.Read<int32_t>(trace.attacker+0x388)>0;
}
inline void LogParryChanges(const ParryTrace& trace,const ParryProbe& after,
                            const ParryProbe& defenseAfter,int32_t hpAfter,int64_t now,bool delayed){
    if(!trace.attackerPrior.valid||!trace.defenderPrior.valid||!after.valid||!defenseAfter.valid)return;
    const auto& b=trace.binding;
    const auto recordSide=[&](const char* side,const ParryProbe& before,const ParryProbe& current,
                              const ParryProbe& otherBefore,const ParryProbe& otherAfter){
        for(size_t i=0;i<current.tracks.size();++i){
            const auto& prior=before.tracks[i];
            const auto& track=current.tracks[i];
            if(!parry::NewCandidate(prior,track))continue;
            const auto n=parryCandidates.fetch_add(1,std::memory_order_relaxed)+1;
            if(n>64)return;
            const auto& peerBefore=otherBefore.tracks;
            const auto& peerAfter=otherAfter.tracks;
            LOGI("MimicParry","candidate=%u contact=%llu origin=%s delayed=%d age=%lld incoming=%d peer=%d gen=%d map=%d side=%s slot=%d req=%d->%d clip=%d->%d token=%d->%d pending=%d->%d oneShot=%d->%d peer0=%d/%d/%d->%d/%d/%d peer14=%d/%d/%d->%d/%d/%d peer12=%d/%d/%d->%d/%d/%d peer28=%d/%d/%d->%d/%d/%d hp=%d->%d",
                n,static_cast<unsigned long long>(trace.serial),trace.eligibilityOnly?"eligibility":"process",int(delayed),static_cast<long long>(now-trace.clock.contact),
                int(trace.incoming),b.logicalSlot,b.generation,b.map,side,kParryProbeSlots[i],
                prior.request,track.request,prior.clip,track.clip,prior.token,track.token,
                int(prior.pending),int(track.pending),int(prior.oneShot),int(track.oneShot),
                peerBefore[0].request,peerBefore[0].clip,peerBefore[0].token,peerAfter[0].request,peerAfter[0].clip,peerAfter[0].token,
                peerBefore[1].request,peerBefore[1].clip,peerBefore[1].token,peerAfter[1].request,peerAfter[1].clip,peerAfter[1].token,
                peerBefore[2].request,peerBefore[2].clip,peerBefore[2].token,peerAfter[2].request,peerAfter[2].clip,peerAfter[2].token,
                peerBefore[3].request,peerBefore[3].clip,peerBefore[3].token,peerAfter[3].request,peerAfter[3].clip,peerAfter[3].token,
                trace.hpBefore,hpAfter);
        }
    };
    recordSide("attacker",trace.attackerPrior,after,trace.defenderPrior,defenseAfter);
    if(parryCandidates.load(std::memory_order_relaxed)<64)
        recordSide("defender",trace.defenderPrior,defenseAfter,trace.attackerPrior,after);
}
inline void ObserveParryCandidate(const Runtime& rt,const Heap& heap,ParryTrace trace){
    const auto now=GuardStamp(Clock::now());
    if(!trace.clock.Live(now)||!trace.attackerPrior.valid||!trace.defenderPrior.valid||
       !ValidParryTrace(rt,heap,trace))return;
    const auto after=ProbeParryTracks(heap,trace.attacker),defense=ProbeParryTracks(heap,trace.victim);
    const auto attackerNative=ProbeParryNativeState(heap,trace.attacker);
    const auto defenderNative=ProbeParryNativeState(heap,trace.victim);
    if(!after.valid||!defense.valid||!attackerNative.valid||!defenderNative.valid||
       !ValidParryTrace(rt,heap,trace))return;
    LogParryNativeBaseline(trace);
    const auto hpAfter=heap.Read<int32_t>(trace.victim+0x388);
    LOGI("MimicParry","contact=%llu incoming=%d peer=%d gen=%d map=%d hp=%d->%d",
        static_cast<unsigned long long>(trace.serial),int(trace.incoming),trace.binding.logicalSlot,
        trace.binding.generation,trace.binding.map,trace.hpBefore,hpAfter);
    LogParryChanges(trace,after,defense,hpAfter,now,false);
    LogParryNativeChange(trace,"attacker",trace.attackerNativePrior,attackerNative,now,false);
    LogParryNativeChange(trace,"defender",trace.defenderNativePrior,defenderNative,now,false);
    if(parryCandidates.load(std::memory_order_relaxed)>=64)return;
    trace.attackerPrior=after;trace.defenderPrior=defense;
    trace.attackerNativePrior=attackerNative;trace.defenderNativePrior=defenderNative;
    trace.clock.last=now;trace.clock.next=now+parry::kTraceIntervalMs;
    const auto index=trace.binding.logicalSlot;
    if(index<0||size_t(index)>=targets.size())return;
    std::lock_guard lock(combatMutex);
    if(!SameBinding(trace.binding,targets[size_t(index)]))return;
    auto& pending=parryTraces[size_t(index)][trace.incoming?1:0];
    // Nested native callbacks cannot overwrite a newer contact trace.
    if(pending.serial>=trace.serial)return;
    pending=trace;
    parryTraceMask.fetch_or(uint32_t(1)<<index,std::memory_order_relaxed);
}
// The native eligibility call precedes Process and sometimes no Process
// follows. Sample only already-authorized PvP participants; do not change
// the native outcome. Repeated checks must not keep the trace alive.
inline void ArmParryEligibilityTrace(const Runtime& rt,const Heap& heap,const Binding& b,uintptr_t victim,uintptr_t attacker){
    constexpr unsigned kEligibilityBudget=32;
    // Process already owns a more precise before/after sample on this stack.
    for(auto* scope=NativeContactScope::current;scope;scope=scope->previous)
        if(scope->key.victim==victim&&scope->key.attacker==attacker&&SameBinding(scope->binding,b))return;
    if(parryCandidates.load(std::memory_order_relaxed)>=64||
       parryEligibilityProbes.load(std::memory_order_relaxed)>=kEligibilityBudget||
       b.logicalSlot<0||size_t(b.logicalSlot)>=targets.size())return;
    const bool incoming=b.actor==attacker;
    if(!incoming&&b.actor!=victim)return;
    const size_t index=size_t(b.logicalSlot),direction=incoming?1:0;
    const auto now=GuardStamp(Clock::now());
    {
        std::unique_lock lock(combatMutex,std::try_to_lock);
        if(!lock||!SameBinding(b,targets[index]))return;
        const auto& pending=parryTraces[index][direction];
        if(pending.serial&&pending.clock.Live(now))return;
    }
    ParryTrace trace{};
    trace.binding=b;trace.local=incoming?victim:attacker;
    trace.attacker=attacker;trace.victim=victim;trace.incoming=incoming;trace.eligibilityOnly=true;
    trace.serial=parryTraceSerial.fetch_add(1,std::memory_order_relaxed)+1;
    if(!trace.clock.Begin(now)||!ValidParryTrace(rt,heap,trace))return;
    trace.attackerPrior=ProbeParryTracks(heap,attacker);
    trace.defenderPrior=ProbeParryTracks(heap,victim);
    trace.attackerNativePrior=ProbeParryNativeState(heap,attacker);
    trace.defenderNativePrior=ProbeParryNativeState(heap,victim);
    trace.hpBefore=heap.Read<int32_t>(victim+0x388);
    if(!trace.attackerPrior.valid||!trace.defenderPrior.valid||
       !trace.attackerNativePrior.valid||!trace.defenderNativePrior.valid||
       !ValidParryTrace(rt,heap,trace))return;
    {
        std::lock_guard lock(combatMutex);
        auto& pending=parryTraces[index][direction];
        if(!SameBinding(b,targets[index])||pending.serial>=trace.serial||
           (pending.serial&&pending.clock.Live(now))||
           parryEligibilityProbes.load(std::memory_order_relaxed)>=kEligibilityBudget)return;
        ++parryEligibilityProbes;
        pending=trace;
        parryTraceMask.fetch_or(uint32_t(1)<<index,std::memory_order_relaxed);
    }
    LogParryNativeBaseline(trace);
}
// Only trace a bounded, already-authorized contact. A delayed clip is
// correlation evidence, not authority; never change HP or animation here.
inline void TickParryProbe(const Runtime& rt,const Heap& heap,size_t index,
                           uintptr_t local,uintptr_t peer,int32_t generation,int32_t map){
    if(index>=targets.size()||!(parryTraceMask.load(std::memory_order_relaxed)&(uint32_t(1)<<index)))return;
    for(size_t direction=0;direction<2;++direction){
        ParryTrace trace{};
        const auto now=GuardStamp(Clock::now());
        {
            std::unique_lock lock(combatMutex,std::try_to_lock);
            if(!lock)return;
            auto& pending=parryTraces[index][direction];
            if(!pending.serial)continue;
            if(!pending.clock.Live(now)||parryCandidates.load(std::memory_order_relaxed)>=64||
               !SameBinding(pending.binding,targets[index])||pending.local!=local||
               pending.binding.actor!=peer||pending.binding.generation!=generation||pending.binding.map!=map){
                pending={};continue;
            }
            if(!pending.clock.Poll(now))continue;
            trace=pending;
        }
        const bool live=ValidParryTrace(rt,heap,trace);
        const auto after=live?ProbeParryTracks(heap,trace.attacker):ParryProbe{};
        const auto defense=live?ProbeParryTracks(heap,trace.victim):ParryProbe{};
        const auto attackerNative=live?ProbeParryNativeState(heap,trace.attacker):ParryNativeState{};
        const auto defenderNative=live?ProbeParryNativeState(heap,trace.victim):ParryNativeState{};
        bool valid=live&&after.valid&&defense.valid&&attackerNative.valid&&defenderNative.valid&&
            ValidParryTrace(rt,heap,trace);
        const auto hpAfter=valid?heap.Read<int32_t>(trace.victim+0x388):0;
        {
            std::lock_guard lock(combatMutex);
            auto& pending=parryTraces[index][direction];
            if(pending.serial!=trace.serial||!SameBinding(trace.binding,targets[index]))continue;
            if(!valid){pending={};continue;}
            pending.attackerPrior=after;pending.defenderPrior=defense;
            pending.attackerNativePrior=attackerNative;pending.defenderNativePrior=defenderNative;
        }
        LogParryChanges(trace,after,defense,hpAfter,now,true);
        LogParryNativeChange(trace,"attacker",trace.attackerNativePrior,attackerNative,now,true);
        LogParryNativeChange(trace,"defender",trace.defenderNativePrior,defenderNative,now,true);
    }
    std::lock_guard lock(combatMutex);
    if(!parryTraces[index][0].serial&&!parryTraces[index][1].serial)ClearParryTraceLocked(index);
}
// Recover a native paired HP loss that bypassed the hooked Apply path.
// This is an observed delta, not a guessed attack value. Existing per-phase
// receipts and synchronous nested receipts always take precedence.
inline bool PublishConfirmedPairLoss(const Binding& b,uintptr_t victim,uintptr_t attacker,
                                     int32_t before,int32_t after,animation::PairEvidence evidence,
                                     PairDamageScope& ledger){
    const auto residual=ConfirmedPairResidual(before,after,ledger.accounted);
    if(residual<=0||PairDamageScope::Published(victim,attacker)||
       !animation::pair_clip::ActiveFromInitiator(evidence))return false;
    PublishPair(b,attacker,before,evidence,{},true,false);
    const auto instance=CurrentPairInstance(b,attacker,evidence);
    if(instance<=0)return false;
    const auto phase=PvpPairPhase(evidence);
    const auto seq=RecordPvp(b,before,after,{},evidence,instance,0,
        kUnknownPvpStability,kUnknownPvpStability,-1,0,residual);
    if(!seq){++pvpProducerRejected;return false;}
    MarkPairDamagePublished(b,attacker,instance,phase,int32_t(seq));
    PairDamageScope::MarkPublished(victim,attacker);
    PairDamageScope::Account(victim,attacker,residual,after==0);
    ++pairContactResiduals;++pvpProduced;
    if(invasion::localRole.load()==invasion::Role::Invader)++invaderReceipts;
    return true;
}
struct OfflineNpcReactionTarget {
    Binding mimic{};
    uintptr_t local=0;
};
inline bool ResolveOfflineNpcReactionTarget(const Runtime& rt,const Heap& heap,
    uintptr_t victim,uintptr_t attacker,OfflineNpcReactionTarget& out){
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId||netEnabled.load()||
       !offlineBound.load()||!hasInstance.load()||!victim||!attacker||victim==attacker||
       !heap.Contains(victim,0x510)||!heap.Contains(attacker,0x510)||
       heap.Read<uintptr_t>(victim)!=rt.main.Addr(kPlayerVtable)||
       heap.Read<uintptr_t>(attacker)!=rt.main.Addr(kNpcVtable))return false;
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!live||!heap.Contains(live.local,0x510)||!heap.Contains(live.profile,0x640)||
       live.local==victim||live.local==attacker||
       heap.Read<uintptr_t>(live.local)!=rt.main.Addr(kPlayerVtable)||
       heap.Read<uintptr_t>(live.local+0x508)!=live.profile||
       heap.Read<int32_t>(live.local+0x388)<=0||heap.Read<int32_t>(victim+0x388)<=0)return false;
    Binding source{};
    {
        std::lock_guard lock(combatMutex);
        if(!offlineBound.load()||offlineTarget.actor!=victim)return false;
        source=offlineTarget;
    }
    if(source.actor!=victim||source.manager!=live.manager||
       !Registered(rt,heap,source,live.manager,live.entries,live.local,true)||
       !heap.Contains(source.profile,0x640)||heap.Read<int32_t>(source.profile+0x10)!=source.key)
        return false;
    out={source,live.local};
    return true;
}
inline bool OfflineNpcReactionNodeClaims(const Heap& heap,uintptr_t actor,uintptr_t partner){
    if(!heap.Contains(actor,0x510)||!heap.Contains(partner,0x510))return false;
    const auto node=heap.Read<uintptr_t>(actor+0x3e8);
    if(!heap.Contains(node,0xb0)||heap.Read<uintptr_t>(node+8)!=actor)return false;
    const auto state=heap.Read<uint8_t>(node+0x20);
    if(state<1||state>6)return false;
    const auto handle=heap.Read<uint32_t>(partner+8);
    return handle!=0xffffffffu&&heap.Read<uint32_t>(node+0x24)==handle&&
        heap.Read<uintptr_t>(actor+0x3e8)==node&&heap.Read<uintptr_t>(node+8)==actor;
}
inline uintptr_t ResolveOfflineNpcDeferredHandle(const Runtime& rt,const Heap& heap,
    const LivePlayerTable& live,uint32_t handle){
    // Mirror FUN_7100323B58's manager group/index lookup, then validate that
    // the resolved entry is the exact NPC actor whose handle was stored.
    if(!live||handle==0xffffffffu||!heap.Contains(live.manager,0x68))return 0;
    const uint32_t group=(handle>>14)&0x3fu,index=handle&0x3fffu;
    const auto data=heap.Read<uintptr_t>(live.manager+8);
    if(!heap.Contains(data,0x1c))return 0;
    const int groups=heap.Read<int32_t>(data+0x18);
    if(groups<0||groups>62||group>=uint32_t(groups+2))return 0;
    const auto groupAddress=live.manager+0x430+size_t(group)*8;
    if(!heap.Contains(groupAddress,sizeof(uintptr_t)))return 0;
    const auto groupTable=heap.Read<uintptr_t>(groupAddress);
    if(!heap.Contains(groupTable,0x10))return 0;
    const int count=heap.Read<int32_t>(groupTable);
    const auto entries=heap.Read<uintptr_t>(groupTable+8);
    if(count<=0||count>2048||index>=uint32_t(count)||
       !heap.Contains(entries,size_t(count)*0x38))return 0;
    const auto entry=entries+size_t(index)*0x38;
    const auto actor=heap.Read<uintptr_t>(entry);
    if(!heap.Contains(actor,0x510)||actor==live.local||
       heap.Read<uintptr_t>(actor)!=rt.main.Addr(kNpcVtable)||
       heap.Read<uint32_t>(actor+8)!=handle)return 0;
    const auto current=ReadLivePlayerTable(rt,heap);
    if(!current||current.manager!=live.manager||current.entries!=live.entries||
       current.local!=live.local||current.profile!=live.profile||
       heap.Read<uintptr_t>(live.manager+8)!=data||
       heap.Read<int32_t>(data+0x18)!=groups||
       heap.Read<uintptr_t>(groupAddress)!=groupTable||
       heap.Read<int32_t>(groupTable)!=count||
       heap.Read<uintptr_t>(groupTable+8)!=entries||
       heap.Read<uintptr_t>(entry)!=actor||
       heap.Read<uint32_t>(actor+8)!=handle)return 0;
    return actor;
}
inline bool OfflineDeferredNodeMatchesAttacker(const Runtime& rt,const Heap& heap,
    const LivePlayerTable& live,uintptr_t local,uintptr_t attacker,uintptr_t& nodeAddress){
    nodeAddress=0;
    if(!live||live.local!=local||!heap.Contains(local,0x510)||
       !heap.Contains(attacker,0x510))return false;
    const auto node=heap.Read<uintptr_t>(local+0x3e8);
    if(!heap.Contains(node,0xb0)||heap.Read<uintptr_t>(node+8)!=local)return false;
    const auto partner=heap.Read<uint32_t>(node+0x24);
    const auto attackerHandle=heap.Read<uint32_t>(attacker+8);
    if(partner==0xffffffffu||partner!=attackerHandle||
       ResolveOfflineNpcDeferredHandle(rt,heap,live,partner)!=attacker)return false;
    if(heap.Read<uintptr_t>(local+0x3e8)!=node||
       heap.Read<uintptr_t>(node+8)!=local||heap.Read<uint32_t>(node+0x24)!=partner||
       heap.Read<uint32_t>(attacker+8)!=attackerHandle)return false;
    nodeAddress=node;
    return true;
}
inline bool OfflineDeferredNodeMatchesNpcAttacker(const Runtime& rt,const Heap& heap,
    const LivePlayerTable& live,uintptr_t actor,uintptr_t attacker,uintptr_t& nodeAddress){
    nodeAddress=0;
    if(!live||!actor||actor==live.local||!heap.Contains(actor,0x510)||
       !heap.Contains(attacker,0x510)||
       heap.Read<uintptr_t>(actor)!=rt.main.Addr(kPlayerVtable)||
       heap.Read<uintptr_t>(attacker)!=rt.main.Addr(kNpcVtable))return false;
    const auto node=heap.Read<uintptr_t>(actor+0x3e8);
    if(!heap.Contains(node,0xb0)||heap.Read<uintptr_t>(node+8)!=actor)return false;
    const auto partner=heap.Read<uint32_t>(node+0x24);
    const auto attackerHandle=heap.Read<uint32_t>(attacker+8);
    if(partner==0xffffffffu||partner!=attackerHandle||
       ResolveOfflineNpcDeferredHandle(rt,heap,live,partner)!=attacker)return false;
    if(heap.Read<uintptr_t>(actor+0x3e8)!=node||
       heap.Read<uintptr_t>(node+8)!=actor||heap.Read<uint32_t>(node+0x24)!=partner||
       heap.Read<uint32_t>(attacker+8)!=attackerHandle)return false;
    nodeAddress=node;
    return true;
}
inline bool OfflineNpcReactionActionOwned(const Heap& heap,uintptr_t local,
    uintptr_t mimic,uintptr_t attacker){
    // Only the participating actors' real native partner handles count as
    // ownership. A generic one-sided node or an ordinary attack clip is not
    // enough to classify a hit as a backstab/paired action.
    const bool paired=OfflineNpcReactionNodeClaims(heap,local,mimic)||
        OfflineNpcReactionNodeClaims(heap,mimic,local)||
        OfflineNpcReactionNodeClaims(heap,local,attacker)||
        OfflineNpcReactionNodeClaims(heap,attacker,local)||
        OfflineNpcReactionNodeClaims(heap,mimic,attacker)||
        OfflineNpcReactionNodeClaims(heap,attacker,mimic);
    return paired||animation::ReadActiveCritical(heap,local).Valid()||
        animation::ReadActiveCritical(heap,mimic).Valid()||
        animation::ReadActiveCritical(heap,attacker).Valid();
}
inline bool OfflineNpcReactionReady(const Runtime& rt,const Heap& heap,
    uintptr_t victim,uintptr_t attacker,const void* payload,uintptr_t mode,
    OfflineNpcReactionTarget* resolved=nullptr,bool requireImpact=true){
    // Source-side native continuation does not touch local gameplay state.
    // The equilibrium gate is required only for the separate visual-only
    // forwarding into the real local player.
    if(requireImpact&&!equilibriumGateHook.load()){
        ++offlineNpcEquilibriumGateUnavailable;return false;
    }
    if(!payload){++offlineNpcReactionIdentityBlocked;return false;}
    OfflineNpcReactionTarget target{};
    if(!ResolveOfflineNpcReactionTarget(rt,heap,victim,attacker,target)){
        ++offlineNpcReactionIdentityBlocked;return false;
    }
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!live||live.local!=target.local||live.manager!=target.mimic.manager){
        ++offlineNpcReactionIdentityBlocked;return false;
    }
    const bool registered=Registered(rt,heap,target.mimic,live.manager,live.entries,live.local,true)&&
        heap.Read<int32_t>(target.mimic.profile+0x10)==target.mimic.key;
    if(!registered){++offlineNpcReactionIdentityBlocked;return false;}
    const bool actionOwned=OfflineNpcReactionActionOwned(heap,target.local,victim,attacker);
    if(actionOwned)++offlineNpcReactionPairBlocked;
    const bool hasImpact=CalculatedWord(payload,0x18c)>0||CalculatedWord(payload,0x190)>0;
    if(requireImpact&&!hasImpact){++offlineNpcReactionNoImpact;return false;}
    if(mode&uintptr_t(1)){++offlineNpcReactionModeBlocked;return false;}
    const bool allowed=OfflineNpcReactionForwardPolicy(
        rt.main_nso.build_id_hex==player_reader::kSwitch100BuildId,
        !netEnabled.load()&&offlineBound.load()&&hasInstance.load(),
        heap.Read<uintptr_t>(attacker)==rt.main.Addr(kNpcVtable),
        heap.Read<uintptr_t>(victim)==rt.main.Addr(kPlayerVtable),
        registered,target.local==live.local&&heap.Read<uintptr_t>(target.local)==rt.main.Addr(kPlayerVtable),
        OfflineNpcReactionImpactAvailable(hasImpact,requireImpact),actionOwned,mode);
    if(allowed&&resolved)*resolved=target;
    return allowed;
}
inline bool OfflineNpcReactionSourceCandidate(const Runtime& rt,const Heap& heap,
    uintptr_t victim,uintptr_t attacker){
    if(netEnabled.load()||!offlineBound.load()||!hasInstance.load()||
       !victim||!attacker||victim==attacker||
       !heap.Contains(victim,0x510)||!heap.Contains(attacker,sizeof(uintptr_t))||
       heap.Read<uintptr_t>(victim)!=rt.main.Addr(kPlayerVtable)||
       heap.Read<uintptr_t>(attacker)!=rt.main.Addr(kNpcVtable))return false;
    std::lock_guard lock(combatMutex);
    return offlineBound.load()&&offlineTarget.actor==victim;
}
inline bool SameOfflineNpcReactionTarget(const OfflineNpcReactionTarget& a,
                                         const OfflineNpcReactionTarget& b){
    return a.local==b.local&&a.mimic.actor==b.mimic.actor&&
        a.mimic.profile==b.mimic.profile&&a.mimic.manager==b.mimic.manager&&
        a.mimic.slot==b.mimic.slot&&a.mimic.key==b.mimic.key;
}
inline bool ForwardOfflineNpcReaction(const Runtime& rt,uintptr_t victim,uintptr_t attacker,
    const OfflineNpcReactionTarget& initial,const impact::NativeHitContext& context,
    uintptr_t mode,uintptr_t arg5,uintptr_t arg6,uintptr_t arg7,uintptr_t arg8){
    if(!equilibriumGateHook.load()||!context.Valid()||
       !impact::NativeHitReactionInputsPresent(context.Data()))return false;
    Heap heap;
    OfflineNpcReactionTarget current{};
    if(!ResolveOfflineNpcReactionTarget(rt,heap,victim,attacker,current)||
       !SameOfflineNpcReactionTarget(initial,current))return false;
    const auto local=current.local;
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!live||live.local!=local||live.manager!=current.mimic.manager||
       heap.Read<uintptr_t>(local+0x508)!=live.profile||
       heap.Read<int32_t>(local+0x388)<=0||
       heap.Read<uintptr_t>(local+0x268)!=0||
       OfflineNpcReactionNodeClaims(heap,local,victim)||
       OfflineNpcReactionNodeClaims(heap,victim,local))return false;

    const auto tracksBefore=animation::ReadNativeTracks(heap,local);
    const auto priorReaction=animation::ReadActiveCritical(heap,local);
    const int32_t hpBefore=heap.Read<int32_t>(local+0x388);
    const int32_t stabilityBefore=heap.Read<int32_t>(local+0x398);
    Binding localObservation{};
    localObservation.actor=local;
    localObservation.profile=live.profile;
    localObservation.manager=current.mimic.manager;

    impact::Feedback processFeedback{};
    impact::Feedback deferredFeedback{};
    const bool deferredRequested=impact::NativeDeferredReactionRequested(context.Data());
    if(deferredRequested)++offlineNpcDeferredRequested;

    {
        // Let the player's own native Process path build its own stored
        // context and native reaction prerequisites. Visual-only mode
        // prevents HP application and pair admission; the scoped equilibrium
        // hook below handles HitReaction's separate balance update gate.
        NativeContactScope processObservation(local,attacker,context.Data(),localObservation,
            true,false,priorReaction,false,false,true);
        IncomingPairScope visualOnly(local,attacker,true);
        dsr_guest_call8(reinterpret_cast<const void*>(rt.main.Addr(kHitProcess)),
            local,attacker,reinterpret_cast<uintptr_t>(context.Data()),
            OfflineNpcReactionVisualMode(mode),arg5,arg6,arg7,arg8);
        processFeedback=processObservation.feedback;
    }

    bool deferredDispatched=false;
    if(deferredRequested){
        const auto storedContext=heap.Read<uintptr_t>(local+0x268);
        const auto refreshed=ReadLivePlayerTable(rt,heap);
        uintptr_t localNode=0;
        const bool storedValid=impact::NativeHitContextPointerValid(storedContext)&&
            heap.Contains(storedContext,impact::kNativeHitContextAllocationBytes,16)&&
            impact::NativeDeferredReactionRequested(reinterpret_cast<const void*>(storedContext));
        const bool attackerResolved=refreshed&&refreshed.local==local&&
            refreshed.manager==current.mimic.manager&&
            OfflineDeferredNodeMatchesAttacker(rt,heap,refreshed,local,attacker,localNode);
        const bool nodeValid=localNode!=0;
        const bool competingPairOwned=OfflineNpcReactionNodeClaims(heap,local,victim)||
            OfflineNpcReactionNodeClaims(heap,victim,local);
        const bool canDispatch=OfflineDeferredReactionDispatchPolicy(
            deferredRequested,storedValid,nodeValid,attackerResolved,
            competingPairOwned,processFeedback.Dispatched(impact::Stage::Reaction));
        if(canDispatch){
            // FUN_71002D96B4 is the game's deferred continuation. It resolves
            // the attacker from local+0x3E8, runs native HitEffects/HitReaction
            // with local+0x268, then releases and clears that stored context.
            NativeContactScope deferredObservation(local,attacker,
                reinterpret_cast<const void*>(storedContext),localObservation,
                true,false,priorReaction,false,false,true);
            IncomingPairScope visualOnly(local,attacker,true);
            dsr_guest_call8(reinterpret_cast<const void*>(rt.main.Addr(kHitDeferredReaction)),
                local,0,0,0,0,arg6,arg7,arg8);
            deferredFeedback=deferredObservation.feedback;
            deferredDispatched=true;
            ++offlineNpcDeferredDispatched;
            if(heap.Read<uintptr_t>(local+0x268)==0)++offlineNpcDeferredContextCleared;
        }else{
            ++offlineNpcDeferredRejected;
            LOGI("MimicCombat","offline deferred reaction not dispatched source=%d context=%d node=%d attacker=%d competingPair=%d alreadyPresented=%d",
                current.mimic.key,int(storedValid),int(nodeValid),int(attackerResolved),
                int(competingPairOwned),int(processFeedback.Dispatched(impact::Stage::Reaction)));
        }
    }

    const auto tracksAfter=animation::ReadNativeTracks(heap,local);
    unsigned newTracks=0;
    for(size_t slot=0;slot<tracksAfter.size();++slot){
        const auto& track=tracksAfter[slot];
        if(!track.NewOccurrenceFrom(tracksBefore[slot]))continue;
        ++newTracks;++offlineNpcReactionTracks;
        LOGI("MimicCombat","offline local native reaction clip=%d slot=%d token=%d state=%d time=%.3f duration=%.3f loop=%d",
            track.id,track.slot,track.token,track.state,track.time,track.duration,int(track.loop));
    }
    if(!newTracks)++offlineNpcReactionNoTrack;
    const int32_t hpAfter=heap.Read<int32_t>(local+0x388);
    const int32_t stabilityAfter=heap.Read<int32_t>(local+0x398);
    if(hpAfter!=hpBefore||stabilityAfter!=stabilityBefore){
        ++offlineNpcReactionSideEffects;
        LOGE("MimicCombat","offline local visual hit changed gameplay state HP %d->%d stability %d->%d",
            hpBefore,hpAfter,stabilityBefore,stabilityAfter);
    }
    const uint32_t stages=processFeedback.stages|deferredFeedback.stages;
    ++offlineNpcReactionForwarded;
    LOGI("MimicCombat","offline NPC impact forwarded to local native Process stages=%u deferredRequested=%d deferredDispatched=%d newTracks=%u HP unchanged=%d stability unchanged=%d",
        stages,int(deferredRequested),int(deferredDispatched),newTracks,
        int(hpAfter==hpBefore),int(stabilityAfter==stabilityBefore));
    return true;
}

struct OnlineNpcReactionTarget { Binding mimic{}; };
inline bool ResolveOnlineNpcReactionTarget(const Runtime& rt,const Heap& heap,
    uintptr_t victim,uintptr_t attacker,OnlineNpcReactionTarget& out){
    if(rt.main_nso.build_id_hex!=player_reader::kSwitch100BuildId||!netEnabled.load()||
       !victim||!attacker||victim==attacker||!heap.Contains(victim,0x510)||
       !heap.Contains(attacker,0x510)||
       heap.Read<uintptr_t>(victim)!=rt.main.Addr(kPlayerVtable)||
       heap.Read<uintptr_t>(attacker)!=rt.main.Addr(kNpcVtable))return false;
    const auto live=ReadLivePlayerTable(rt,heap);
    if(!live||victim==live.local||!heap.Contains(live.local,0x510)||
       !heap.Contains(live.profile,0x640)||heap.Read<int32_t>(victim+0x388)<=0||
       heap.Read<int32_t>(live.local+0x388)<=0)return false;
    Binding binding{};
    {
        std::lock_guard lock(combatMutex);
        if(!netEnabled.load())return false;
        for(const auto& candidate:targets)if(candidate.actor==victim){binding=candidate;break;}
    }
    if(binding.actor!=victim||binding.manager!=live.manager||!LiveOnlineBinding(binding)||
       !Registered(rt,heap,binding,live.manager,live.entries,live.local,false)||
       !heap.Contains(binding.profile,0x640)||heap.Read<int32_t>(binding.profile+0x10)!=binding.key)
        return false;
    const auto current=ReadLivePlayerTable(rt,heap);
    if(!current||current.local!=live.local||current.manager!=live.manager||
       current.entries!=live.entries||current.profile!=live.profile||!LiveOnlineBinding(binding)||
       heap.Read<uintptr_t>(current.entries+binding.slot*0x38)!=victim||
       heap.Read<uintptr_t>(victim+0x508)!=binding.profile||
       heap.Read<int32_t>(victim+0x500)!=binding.key)return false;
    out={binding};return true;
}
inline bool SameOnlineNpcReactionTarget(const OnlineNpcReactionTarget& a,
                                        const OnlineNpcReactionTarget& b){return SameBinding(a.mimic,b.mimic);}
inline bool ProcessOnlineNpcReaction(const Runtime& rt,uintptr_t victim,uintptr_t attacker,
    void* payload,uintptr_t mode,uintptr_t arg5,uintptr_t arg6,uintptr_t arg7,uintptr_t arg8,
    const OnlineNpcReactionTarget& initial){
    if(!payload)return false;
    Heap heap;OnlineNpcReactionTarget current{};
    if(!ResolveOnlineNpcReactionTarget(rt,heap,victim,attacker,current)||
       !SameOnlineNpcReactionTarget(initial,current))return false;
    const bool pairOwned=OfflineNpcReactionNodeClaims(heap,victim,attacker)||
        OfflineNpcReactionNodeClaims(heap,attacker,victim);
    const bool actionActive=animation::ReadActiveCritical(heap,victim).Valid();
    if(pairOwned||actionActive){
        ++onlineNpcReactionRejected;
        LOGI("MimicCombat","online NPC reaction kept native action key=%d pair=%d action=%d",
            current.mimic.key,int(pairOwned),int(actionActive));
        return true;
    }
    if(!equilibriumGateHook.load()){
        ++onlineNpcEquilibriumGateUnavailable;
        ++onlineNpcReactionRejected;
        LOGW("MimicCombat","online NPC reaction skipped: native equilibrium guard unavailable key=%d",
            current.mimic.key);
        return true;
    }
    const auto tracksBefore=animation::ReadNativeTracks(heap,victim);
    const auto priorReaction=animation::ReadActiveCritical(heap,victim);
    const int32_t hpBefore=heap.Read<int32_t>(victim+0x388),stabilityBefore=heap.Read<int32_t>(victim+0x398);
    const bool deferredRequested=impact::NativeDeferredReactionRequested(payload);
    impact::Feedback processFeedback{},deferredFeedback{};
    {
        NativeContactScope observation(victim,attacker,payload,current.mimic,true,false,
            priorReaction,false,false,false,true);
        IncomingPairScope visualOnly(victim,attacker,true);
        dsr_guest_call8(reinterpret_cast<const void*>(rt.main.Addr(kHitProcess)),
            victim,attacker,reinterpret_cast<uintptr_t>(payload),
            IncomingProcessMode(mode,false),arg5,arg6,arg7,arg8);
        processFeedback=observation.feedback;
    }
    bool deferredDispatched=false;
    if(deferredRequested&&!processFeedback.Dispatched(impact::Stage::Reaction)){
        const auto storedContext=heap.Read<uintptr_t>(victim+0x268);
        const auto refreshed=ReadLivePlayerTable(rt,heap);uintptr_t node=0;
        const bool storedValid=impact::NativeHitContextPointerValid(storedContext)&&
            heap.Contains(storedContext,impact::kNativeHitContextAllocationBytes,16)&&
            heap.Read<uintptr_t>(victim+0x268)==storedContext&&
            impact::NativeDeferredReactionRequested(reinterpret_cast<const void*>(storedContext));
        const bool attackerResolved=refreshed&&refreshed.manager==current.mimic.manager&&
            OfflineDeferredNodeMatchesNpcAttacker(rt,heap,refreshed,victim,attacker,node);
        const bool pairOwned=OfflineNpcReactionNodeClaims(heap,victim,attacker)||
            OfflineNpcReactionNodeClaims(heap,attacker,victim);
        const bool actionActive=animation::ReadActiveCritical(heap,victim).Valid();
        if(storedValid&&attackerResolved&&!pairOwned&&!actionActive){
            NativeContactScope deferredObservation(victim,attacker,
                reinterpret_cast<const void*>(storedContext),current.mimic,true,false,
                animation::ReadActiveCritical(heap,victim),false,false,false,true);
            IncomingPairScope visualOnly(victim,attacker,true);
            dsr_guest_call8(reinterpret_cast<const void*>(rt.main.Addr(kHitDeferredReaction)),
                victim,0,0,0,0,arg6,arg7,arg8);
            deferredFeedback=deferredObservation.feedback;
            deferredDispatched=true;++onlineNpcReactionDispatched;
        }else{
            ++onlineNpcReactionRejected;
            LOGI("MimicCombat","online Mimic deferred reaction rejected key=%d context=%d attacker=%d pair=%d action=%d",
                current.mimic.key,int(storedValid),int(attackerResolved),int(pairOwned),int(actionActive));
        }
    }
    OnlineNpcReactionTarget after{};
    if(!ResolveOnlineNpcReactionTarget(rt,heap,victim,attacker,after)||
       !SameOnlineNpcReactionTarget(initial,after))return true;
    const auto tracksAfter=animation::ReadNativeTracks(heap,victim);unsigned newTracks=0;
    for(size_t slot=0;slot<tracksAfter.size();++slot)if(tracksAfter[slot].NewOccurrenceFrom(tracksBefore[slot])){
        ++newTracks;
        LOGI("MimicCombat","online Mimic native reaction key=%d clip=%d slot=%d token=%d state=%d time=%.3f duration=%.3f",
            current.mimic.key,tracksAfter[slot].id,tracksAfter[slot].slot,tracksAfter[slot].token,
            tracksAfter[slot].state,tracksAfter[slot].time,tracksAfter[slot].duration);
    }
    if(!newTracks)++onlineNpcReactionNoTrack;
    const int32_t hpAfter=heap.Read<int32_t>(victim+0x388),stabilityAfter=heap.Read<int32_t>(victim+0x398);
    if(hpAfter!=hpBefore||stabilityAfter!=stabilityBefore){
        ++onlineNpcReactionSideEffects;
        LOGE("MimicCombat","online visual NPC hit changed replica state key=%d HP %d->%d stability %d->%d",
            current.mimic.key,hpBefore,hpAfter,stabilityBefore,stabilityAfter);
    }
    LOGI("MimicCombat","online NPC impact key=%d role=%d stages=%u deferred=%d dispatched=%d tracks=%u HP unchanged=%d stability unchanged=%d",
        current.mimic.key,int(current.mimic.role),unsigned(processFeedback.stages|deferredFeedback.stages),
        int(deferredRequested),int(deferredDispatched),newTracks,int(hpAfter==hpBefore),int(stabilityAfter==stabilityBefore));
    return true;
}
inline void Process(uintptr_t victim,uintptr_t attacker,void* payload,uintptr_t mode,
                    uintptr_t arg5,uintptr_t arg6,uintptr_t arg7,uintptr_t arg8){
    const auto& rt=GetRuntime();
    const auto original=[&](uintptr_t flags){
        dsr_guest_call8(reinterpret_cast<const void*>(rt.main.Addr(kHitProcess)),
                        victim,attacker,reinterpret_cast<uintptr_t>(payload),
                        flags,arg5,arg6,arg7,arg8);
    };
    Heap heap;
    if(payload&&PlayerContact(rt,heap,victim,attacker)){
        ++pvpNativeEntries;
        const auto live=ReadLivePlayerTable(rt,heap);
        if(live&&live.local==attacker&&netEnabled.load()&&invasion::localRole.load()==invasion::Role::Invader)
            ++invaderContact;
    }
    Binding accepted{};
    const auto eligible=Eligible(rt,heap,victim,attacker,&accepted,payload);
    const auto authority=(eligible==HitAuthority::Blocked||payload)?eligible:HitAuthority::None;
    if(authority==HitAuthority::Blocked){++invasionBlocked;return;}
    if(authority==HitAuthority::None){
        OnlineNpcReactionTarget onlineNpcTarget{};
        if(ResolveOnlineNpcReactionTarget(rt,heap,victim,attacker,onlineNpcTarget)){
            ++onlineNpcReactionCandidates;
            if(!ProcessOnlineNpcReaction(rt,victim,attacker,payload,mode,arg5,arg6,arg7,arg8,onlineNpcTarget))
                ++onlineNpcReactionRejected;
            return;
        }
        const bool offlineNpcSource=OfflineNpcReactionSourceCandidate(rt,heap,victim,attacker);
        OfflineNpcReactionTarget reactionTarget{};
        const bool forwardCandidate=offlineNpcSource&&
            OfflineNpcReactionReady(rt,heap,victim,attacker,payload,mode,&reactionTarget,false);
        if(forwardCandidate){
            ++offlineNpcReactionObserved;
            ++offlineNpcReactionCandidates;
            impact::Feedback sourceFeedback{};
            // Snapshot the deferred branch before native Process can mutate
            // or recycle the caller's descriptor.
            const bool sourceDeferred=impact::NativeDeferredReactionRequested(payload);
            {
                NativeContactScope sourceObservation(victim,attacker,payload,reactionTarget.mimic,true,
                    false,animation::ReadActiveCritical(heap,victim),false,true);
                ++offlineNativeContacts;
                // Let the Mimic finish its ordinary native hit processing first.
                original(IncomingPairScope::Matches(victim,attacker)?IncomingApplyMode(mode):mode);
                sourceFeedback=sourceObservation.feedback;
            }
            // FUN_71002D8388 defers reaction only when (int)descriptor[0x6C] >= 1.
            // Copy the saved block in that case; otherwise preserve the final
            // immediate descriptor passed through this Process invocation.
            impact::NativeHitContext reactionContext{};
            bool captured=false;
            uintptr_t storedSourceContext=0;
            if(sourceDeferred){
                storedSourceContext=heap.Read<uintptr_t>(victim+0x268);
                captured=impact::NativeHitContextPointerValid(storedSourceContext)&&
                    heap.Contains(storedSourceContext,impact::kNativeHitContextAllocationBytes,16)&&
                    reactionContext.Capture(reinterpret_cast<const void*>(storedSourceContext));
            }else captured=reactionContext.Capture(payload);
            if(!captured)++offlineNpcReactionStoredContextMissing;

            // Process can leave the Mimic's native descriptor queued without
            // reaching HitReaction. Resume that exact continuation on the
            // Mimic before handing the immutable descriptor to the local path.
            bool sourceDeferredDispatched=false;
            if(sourceDeferred&&captured&&!sourceFeedback.Dispatched(impact::Stage::Reaction)){
                const auto refreshed=ReadLivePlayerTable(rt,heap);
                uintptr_t sourceNode=0;
                const bool storedValid=impact::NativeHitContextPointerValid(storedSourceContext)&&
                    heap.Contains(storedSourceContext,impact::kNativeHitContextAllocationBytes,16)&&
                    heap.Read<uintptr_t>(victim+0x268)==storedSourceContext&&
                    impact::NativeDeferredReactionRequested(reinterpret_cast<const void*>(storedSourceContext));
                const bool attackerResolved=refreshed&&refreshed.manager==reactionTarget.mimic.manager&&
                    OfflineDeferredNodeMatchesNpcAttacker(rt,heap,refreshed,victim,attacker,sourceNode);
                const bool competingPairOwned=OfflineNpcReactionNodeClaims(heap,victim,reactionTarget.local)||
                    OfflineNpcReactionNodeClaims(heap,reactionTarget.local,victim);
                const bool sourceActionActive=animation::ReadActiveCritical(heap,victim).Valid();
                if(storedValid&&attackerResolved&&!competingPairOwned&&!sourceActionActive){
                    const auto sourceTracksBefore=animation::ReadNativeTracks(heap,victim);
                    const auto sourcePrior=animation::ReadActiveCritical(heap,victim);
                    NativeContactScope sourceDeferredObservation(victim,attacker,
                        reinterpret_cast<const void*>(storedSourceContext),reactionTarget.mimic,
                        true,false,sourcePrior,false,true,false);
                    dsr_guest_call8(reinterpret_cast<const void*>(rt.main.Addr(kHitDeferredReaction)),
                        victim,0,0,0,0,arg6,arg7,arg8);
                    sourceFeedback.stages|=sourceDeferredObservation.feedback.stages;
                    const auto sourceTracksAfter=animation::ReadNativeTracks(heap,victim);
                    for(size_t slot=0;slot<sourceTracksAfter.size();++slot){
                        const auto& track=sourceTracksAfter[slot];
                        if(!track.NewOccurrenceFrom(sourceTracksBefore[slot]))continue;
                        ++offlineNpcReactionTracks;
                        LOGI("MimicCombat","offline Mimic deferred native reaction clip=%d slot=%d token=%d state=%d time=%.3f duration=%.3f",
                            track.id,track.slot,track.token,track.state,track.time,track.duration);
                    }
                    sourceDeferredDispatched=true;
                    ++offlineNpcSourceDeferredDispatched;
                    LOGI("MimicCombat","offline Mimic native deferred reaction dispatched source=%d stages=%u contextCleared=%d",
                        reactionTarget.mimic.key,unsigned(sourceDeferredObservation.feedback.stages),
                        int(heap.Read<uintptr_t>(victim+0x268)==0));
                }else{
                    ++offlineNpcSourceDeferredRejected;
                    LOGI("MimicCombat","offline Mimic deferred reaction rejected source=%d context=%d attacker=%d competingPair=%d action=%d",
                        reactionTarget.mimic.key,int(storedValid),int(attackerResolved),
                        int(competingPairOwned),int(sourceActionActive));
                }
            }
            LOGI("MimicCombat","offline NPC impact source=%d stages=%u critical=%d slot=%d token=%d damage=%d impact=%d deferred=%d snapshot=%d sourceDeferred=%d",
                reactionTarget.mimic.key,unsigned(sourceFeedback.stages),sourceFeedback.reactionTrack,
                sourceFeedback.reactionSlot,sourceFeedback.reactionToken,
                captured?CalculatedWord(reactionContext.Data(),0x18c):0,
                captured?CalculatedWord(reactionContext.Data(),0x190):0,int(sourceDeferred),int(captured),
                int(sourceDeferredDispatched));
            const bool reactionInputs=captured&&impact::NativeHitReactionInputsPresent(reactionContext.Data());
            if(captured&&!reactionInputs)++offlineNpcReactionNoImpact;
            const bool forwarded=reactionInputs&&ForwardOfflineNpcReaction(rt,victim,attacker,reactionTarget,
                reactionContext,mode,arg5,arg6,arg7,arg8);
            if(!forwarded){
                ++offlineNpcReactionPostRejected;
                LOGI("MimicCombat","offline NPC impact source=%d local native forwarding rejected after source Process",
                    reactionTarget.mimic.key);
            }
        }else{
            if(offlineNpcSource)++offlineNpcReactionPreflightRejected;
            original(IncomingPairScope::Matches(victim,attacker)?IncomingApplyMode(mode):mode);
        }
        return;
    }
    if(heap.Read<uintptr_t>(victim)==rt.main.Addr(kPlayerVtable))++pvpProcessed;
    if(authority==HitAuthority::Host)++hostProcessHits;
    else if(authority==HitAuthority::Client)++clientProcessHits;
    else ++processHits;
    if(mode&1u)++visualHits;
    // Propagate authority to the entire native hit pipeline, including its
    // reaction/death logic; preserve all other flags and all arguments.
    const bool incomingPvp=authority!=HitAuthority::Offline&&accepted.actor==attacker&&
        heap.Read<uintptr_t>(victim)==rt.main.Addr(kPlayerVtable);
    const bool offlinePlayerContact=authority==HitAuthority::Offline&&accepted.actor==victim&&
        ObserveNativePresentation(authority,PlayerContact(rt,heap,victim,attacker));
    // Capture authorized incoming contact even when the original Process
    // takes a paired/reaction branch without reaching Apply.
    if(incomingPvp)RecordIncomingContact(accepted,victim);
    else if(authority!=HitAuthority::Offline&&accepted.actor==victim&&invasion::localRole.load()==invasion::Role::Invader)
        ++invaderAuthorized;
    // Native Process otherwise cannot enter its paired-action branch.
    // Open that branch only for an authorized real native contact, with
    // both idle, isolated nodes and the direct Apply call-site hook ready.
    // Let the original engine validate geometry/parameters and initialize
    // both nodes; never synthesize an action from a network receipt.
    const bool outgoingPvp=authority!=HitAuthority::Offline&&accepted.actor==victim&&
        heap.Read<uintptr_t>(victim)==rt.main.Addr(kPlayerVtable);
    const bool observeNativeContact=incomingPvp||outgoingPvp||offlinePlayerContact;
    const auto before=outgoingPvp?heap.Read<int32_t>(victim+0x388):0;
    // The original visual mode can be promoted by NativeHitMode; observing
    // it is harmless and must not exclude an otherwise authorized contact.
    const bool probeParry=(incomingPvp||outgoingPvp)&&OnlineHit(authority)&&
        parryCandidates.load(std::memory_order_relaxed)<64&&parryProcessProbes.load(std::memory_order_relaxed)<64;
    ParryTrace parryTrace{};
    if(probeParry&&parryProcessProbes.fetch_add(1,std::memory_order_relaxed)<64){
        parryTrace.binding=accepted;parryTrace.local=incomingPvp?victim:attacker;
        parryTrace.attacker=attacker;parryTrace.victim=victim;parryTrace.incoming=incomingPvp;
        parryTrace.serial=parryTraceSerial.fetch_add(1,std::memory_order_relaxed)+1;
        parryTrace.clock.Begin(GuardStamp(Clock::now()));
        parryTrace.attackerPrior=ProbeParryTracks(heap,attacker);
        parryTrace.defenderPrior=ProbeParryTracks(heap,victim);
        parryTrace.attackerNativePrior=ProbeParryNativeState(heap,attacker);
        parryTrace.defenderNativePrior=ProbeParryNativeState(heap,victim);
        parryTrace.hpBefore=heap.Read<int32_t>(victim+0x388);
    }
    const bool canAdmit=(incomingPvp||outgoingPvp)&&CanAdmitPair(rt,heap,accepted,victim,attacker,payload,arg5,incomingPvp);
    const bool admitPair=incomingPvp&&canAdmit;
    // An ordinary incoming descriptor can still produce a native role
    // reversal. Only observe a genuinely new reciprocal pair, never open
    // the native admission gate from this diagnostic.
    const bool reverseEntryEligible=incomingPvp&&(admitPair||
        (IdlePairNode(heap,victim)&&IdlePairNode(heap,attacker)));
    const int32_t reversePriorInstance=reverseEntryEligible?PairInstanceSnapshot(accepted,victim):0;
    const bool entityContact=authority!=HitAuthority::Offline&&accepted.actor==attacker&&
        heap.Read<uintptr_t>(victim)==rt.main.Addr(kNpcVtable);
    const bool admitEntityVisual=entityContact&&CanAdmitPair(rt,heap,accepted,victim,attacker,payload,arg5,false,true);
    IncomingPairScope scope(victim,attacker,ScopePvpVisualFallback(incomingPvp,outgoingPvp));
    PairAnimationScope animationScope((canAdmit||admitEntityVisual)?accepted.actor:0);
    PairDamageScope damage((outgoingPvp||incomingPvp)?victim:0,(outgoingPvp||incomingPvp)?attacker:0,canAdmit);
    damage.localIncoming=incomingPvp;
    damage.suppressNativeIncoming=incomingPvp;
    if(admitPair)++pairAdmissions;
    {
        // Do not make Apply sample a different animation occurrence in the
        // middle of an already authorized incoming native contact.
        const auto nativeTracksBefore=offlinePlayerContact?animation::ReadNativeTracks(heap,victim):animation::NativeTrackSnapshot{};
        NativeContactScope contact(victim,attacker,payload,accepted,observeNativeContact,false,
            observeNativeContact?animation::ReadActiveCritical(heap,victim):animation::CriticalObservation{},
            incomingPvp&&!(mode&1u)&&!canAdmit,offlinePlayerContact);
        if(offlinePlayerContact)++offlineNativeContacts;
        const int32_t localHpBefore=incomingPvp?heap.Read<int32_t>(victim+0x388):0;
        const int32_t stabilityBefore=incomingPvp?heap.Read<int32_t>(victim+0x398):0;
        original(incomingPvp&&OnlineHit(authority)?IncomingProcessMode(mode,admitPair):
            NativeHitMode(mode,authority));
        if(contact.offlineObservation){
            LOGI("MimicCombat","offline native impact actor=%d stages=%u critical=%d slot=%d token=%d",
                accepted.key,unsigned(contact.feedback.stages),contact.feedback.reactionTrack,
                contact.feedback.reactionSlot,contact.feedback.reactionToken);
            const auto nativeTracksAfter=animation::ReadNativeTracks(heap,victim);
            unsigned observedTracks=0;
            for(size_t slot=0;slot<nativeTracksAfter.size();++slot){
                const auto& track=nativeTracksAfter[slot];
                if(!track.NewOccurrenceFrom(nativeTracksBefore[slot]))continue;
                ++observedTracks;
                LOGI("MimicCombat","offline native track actor=%d clip=%d slot=%d token=%d state=%d time=%.3f duration=%.3f loop=%d",
                    accepted.key,track.id,track.slot,track.token,track.state,track.time,track.duration,int(track.loop));
            }
            if(!observedTracks)
                LOGI("MimicCombat","offline native impact actor=%d has no newly resolved track after reaction stage",
                    accepted.key);
        }
        if(incomingPvp&&OnlineHit(authority)&&!contact.impactJournaled&&!(mode&1u)&&
           heap.Contains(victim,0x4b8)){
            auto feedback=contact.feedback;
            feedback.calculatedImpact=std::max(feedback.calculatedImpact,CalculatedWord(payload,0x190));
            feedback.stabilityBefore=stabilityBefore;
            feedback.stabilityAfter=heap.Read<int32_t>(victim+0x398);
            if(feedback.calculatedImpact>0||feedback.stabilityBefore!=feedback.stabilityAfter||
               feedback.stabilityRecovered||heap.Read<int32_t>(victim+0x39c)!=feedback.stabilityCap)
                feedback.receiptStabilityEligible=false;
            uint32_t targetFlags=0;std::memcpy(&targetFlags,reinterpret_cast<const void*>(victim+0x275),4);
            uint8_t worldFlags=0;std::memcpy(&worldFlags,reinterpret_cast<const void*>(rt.main.Addr(0x22cf662)),1);
            const auto hpFlags=heap.Read<uint32_t>(victim+0x4b0);
            const auto* bytes=static_cast<const uint8_t*>(payload);
            const bool protectedContact=bytes[0x179]||bytes[0x17a]||
                LocalHpProtected(rt,heap,victim,payload,hpFlags,targetFlags,worldFlags);
            if(!protectedContact&&feedback.HasPresentationEvidence()){
                impact::Route route=impact::Route::Ordinary;
                int32_t parameter=-1,phase=-1;
                impact::PairVisual visualPair{};
                const auto observedPair=canAdmit?animation::native_pair::Read(rt,heap,victim,attacker):
                    animation::native_pair::Observation{};
                if(observedPair){
                    const auto evidence=observedPair.Evidence();
                    phase=PvpPairPhase(evidence);
                    const auto base=animation::pair_clip::ReadPlan(rt,heap,int32_t(observedPair.param));
                    const auto source=base.Valid()?animation::pair_clip::CapturePairedTrack(
                        heap,attacker,base,observedPair.remoteState,28):animation::pair_clip::PhaseTrack{};
                    const auto plan=animation::pair_clip::PhasePlan(base,source.phase);
                    if(source.phase>=0&&source.track.token>=0&&source.track.time>=0.f&&
                       source.track.time<=.70f&&plan.Valid()){
                        route=impact::Route::Paired;parameter=int32_t(observedPair.param);
                        visualPair={source.track.id,plan.recipient,source.track.slot,source.track.token,source.phase};
                    }else if(evidence.Valid()){
                        route=impact::Route::Paired;parameter=int32_t(observedPair.param);
                    }
                }
                const auto current=ReadLivePlayerTable(rt,heap);
                if(current&&current.local==victim&&current.manager==accepted.manager&&
                   RegisteredMimic(rt,heap,current,attacker,accepted.profile,accepted.key)&&FreshBinding(accepted)){
                    RecordLocalImpact(accepted,victim,current.profile,
                        {localHpBefore,heap.Read<int32_t>(victim+0x388),heap.Read<int32_t>(victim+0x38c)},
                        route,parameter,visualPair,feedback,0,0,phase);
                    contact.impactJournaled=true;
                }
            }
        }
        // An ordinary native reaction can resolve after the nested Apply
        // returned. Publish that observed track once without repeating HP.
        if(outgoingPvp&&!damage.pairedAction&&contact.feedback.Dispatched(impact::Stage::Reaction)&&
           heap.Contains(victim,0x510)){
            const auto live=ReadLivePlayerTable(rt,heap);
            if(live&&live.local==attacker&&live.manager==accepted.manager&&
               RegisteredMimic(rt,heap,live,victim,accepted.profile,accepted.key)&&LiveOnlineBinding(accepted)&&
               !animation::native_pair::Read(rt,heap,attacker,victim)){
                const auto observed=animation::ReadActiveCritical(heap,victim);
                if(animation::NewCritical(contact.priorReaction,observed)&&
                   !animation::SameCritical(damage.publishedReaction,observed)){
                    const auto hp=heap.Read<int32_t>(victim+0x388);
                    if(RecordPvp(accepted,hp,hp,observed,{},0,0,kUnknownPvpStability,
                                 kUnknownPvpStability,observed.token,contact.feedback.stages))
                        PairDamageScope::MarkReactionPublished(victim,attacker,observed);
                }
            }
        }
        // Collect impact evidence only after native Process returns; never
        // replay its original descriptor.
        if(contact.recovered.Valid()&&contact.recoveredProfile){
            const auto live=ReadLivePlayerTable(rt,heap);
            if(live&&live.local==victim&&live.profile==contact.recoveredProfile&&live.manager==accepted.manager&&
               RegisteredMimic(rt,heap,live,attacker,accepted.profile,accepted.key)&&FreshBinding(accepted))
                RecordLocalImpact(accepted,victim,live.profile,contact.recovered,impact::Route::Ordinary,-1,{},contact.feedback);
        }
    }
    // Capture real reciprocal entry immediately; the frame sampler can
    // miss state 1/2 if the native controller advances in this same frame.
    if(outgoingPvp&&canAdmit){
        const auto pair=animation::native_pair::Read(rt,heap,attacker,victim);
        const auto live=ReadLivePlayerTable(rt,heap);
        if(pair&&pair.localState==1&&pair.remoteState==2&&live&&live.local==attacker&&
           live.manager==accepted.manager&&RegisteredMimic(rt,heap,live,victim,accepted.profile,accepted.key)){
            // A nested Apply may already have opened this exact occurrence.
            // Do not clear its damage sequence when Process sees entry again.
            PublishPair(accepted,attacker,before,pair.Evidence(),{},true,
                !PairDamageScope::Published(victim,attacker));
            const auto after=damage.logicalZero?0:heap.Read<int32_t>(victim+0x388);
            if(FreshBinding(accepted)&&accepted.receiptEpoch==receiptEpoch.load())
                PublishConfirmedPairLoss(accepted,victim,attacker,before,after,pair.Evidence(),damage);
        }
    }
    if(reverseEntryEligible){
        const auto pair=animation::native_pair::Read(rt,heap,victim,attacker);
        if(admitPair&&pair&&pair.localState==2&&pair.remoteState==1){
            ++pairAdmitted;
            LOGI("MimicCombat","native incoming pair admitted param=%u",pair.param);
        }else if(pair&&parry::ReversedEntry(incomingPvp,pair.localState,pair.remoteState)){
            // Defender became the actual initiator. Publish the real native
            // entry through the existing pair stream before it can advance.
            // No HP, forced animation or fabricated parry receipt is added.
            const auto live=ReadLivePlayerTable(rt,heap);
            if(live&&live.local==victim&&live.manager==accepted.manager&&
               RegisteredMimic(rt,heap,live,attacker,accepted.profile,accepted.key)&&
               LiveOnlineBinding(accepted)&&IsolatedAnimation(rt,heap,victim,attacker)&&
               PublishPair(accepted,victim,heap.Read<int32_t>(attacker+0x388),pair.Evidence(),{},true,true,-1,nullptr,reversePriorInstance)){
                ++reversedPairEntries;
                LOGI("MimicParry","native role-reversed pair entry observed param=%u peer=%d",pair.param,accepted.logicalSlot);
            }
        }else if(admitPair)++pairNativeUnobserved;
    }
    if(parryTrace.serial)ObserveParryCandidate(rt,heap,parryTrace);
}
inline void Apply(uintptr_t victim,uintptr_t attacker,void* payload,uintptr_t arg4,uintptr_t mode){
    const auto& rt=GetRuntime();
    const auto original=[&](uintptr_t flags){Call(rt,kHitApply,victim,attacker,payload,arg4,flags);};
    Heap heap;
    if(payload&&PlayerContact(rt,heap,victim,attacker)){
        ++pvpNativeApply;
        std::lock_guard lock(combatMutex);
        if(offlineBound.load()&&offlineTarget.actor==attacker)++botRawIncoming;
        if(offlineBound.load()&&offlineTarget.actor==victim)++botRawOutgoing;
    }
    Binding accepted{};
    const auto eligible=Eligible(rt,heap,victim,attacker,&accepted,payload);
    const auto authority=(eligible==HitAuthority::Blocked||payload)?eligible:HitAuthority::None;
    if(authority==HitAuthority::Blocked){++invasionBlocked;return;}
    if(authority==HitAuthority::None){
        // A nested native Apply must never become authoritative if a
        // binding expired during the synchronous admission. An existing
        // reciprocal local/replica pair also remains presentation-only.
        const bool visual=IncomingPairScope::Matches(victim,attacker)||
            (netEnabled.load()&&PlayerContact(rt,heap,victim,attacker)&&
             bool(animation::native_pair::Read(rt,heap,victim,attacker)));
        if(visual)++pairApplyVisual;
        original(visual?IncomingApplyMode(mode):mode);return;
    }
    const auto targetTable=heap.Read<uintptr_t>(victim);
    const bool pvp=targetTable==rt.main.Addr(kPlayerVtable);
    // For an authorized player hit the accepted binding is the replica.
    // Its identity tells us which side is local without guessing team flags.
    const bool incoming=pvp&&accepted.actor==attacker;
    if(pvp){++pvpHits;if(incoming)++pvpIncoming;else ++pvpOutgoing;}
    if(authority==HitAuthority::Host)++hostApplyHits;
    else if(authority==HitAuthority::Client)++clientApplyHits;
    else ++applyHits;
    if(mode&1u)++visualHits;
    const int32_t before=heap.Read<int32_t>(victim+0x388);
    const bool observeReaction=pvp&&!incoming&&authority!=HitAuthority::Offline;
    const auto priorReaction=observeReaction?animation::ReadActiveCritical(heap,victim):animation::CriticalObservation{};
    const auto livePair=pvp?animation::native_pair::Read(rt,heap,incoming?victim:attacker,incoming?attacker:victim):
        animation::native_pair::Observation{};
    auto* pairLedger=pvp?PairDamageScope::Find(victim,attacker):nullptr;
    const bool nativePairDamage=pvp&&NativePairDamagePath(static_cast<const uint8_t*>(payload)[0xb5],
        bool(livePair),pairLedger&&pairLedger->pairedAction);
    const int32_t stabilityBefore=pvp?heap.Read<int32_t>(victim+0x398):0;
    const int32_t stabilityCapBefore=pvp&&incoming?heap.Read<int32_t>(victim+0x39c):0;
    const auto hpFlagsBefore=heap.Read<uint32_t>(victim+0x4b0);
    uint32_t targetFlagsBefore=0;std::memcpy(&targetFlagsBefore,reinterpret_cast<const void*>(victim+0x275),4);
    uint8_t worldFlagsBefore=0;std::memcpy(&worldFlagsBefore,reinterpret_cast<const void*>(rt.main.Addr(0x22cf662)),1);
    const auto* payloadBytes=static_cast<const uint8_t*>(payload);
    const bool descriptorProtectedBefore=pvp&&(payloadBytes[0x179]||payloadBytes[0x17a]);
    Capture(rt,heap,victim,payload,mode);
    // No reinterpretation or threshold can veto a legitimate native hit.
    // Preserve invulnerability and all other native checks. Apply only once.
    ScopedHit hit(victim);
    hit.scope.suppressNativeIncoming=pvp&&incoming&&OnlineHit(authority);
    // Keep a registered replica renderable while its terminal animation
    // plays. Logical damage and outgoing PvP receipts still report zero.
    hit.scope.deferReplica=pvp&&!incoming&&accepted.actor==victim;
    if(hit.scope.deferReplica)hit.scope.replica=accepted;
    // The remote sender's validated receipt owns online incoming PvP HP.
    // Keep native contact/reaction processing, but suppress this local write.
    if(incoming&&OnlineHit(authority))++pvpNativeSuppressed;
    original(incoming&&OnlineHit(authority)?IncomingApplyMode(mode):
        NativeHitMode(mode,authority));
    // A disappearing/recycled target must never be interpreted as zero HP.
    if(!heap.Contains(victim,0x4b8)||heap.Read<uintptr_t>(victim)!=targetTable)return;
    int32_t after=hit.scope.logicalZero?0:heap.Read<int32_t>(victim+0x388);
    if(pvp&&incoming&&OnlineHit(authority)&&after<before){
        Call(rt,kSetHp,victim,before);
        after=heap.Read<int32_t>(victim+0x388);
        ++pvpNativeSuppressed;
    }
    if(pvp&&incoming&&authority!=HitAuthority::Offline&&after>0)
        RecordIncomingContact(accepted,victim);
    if(pvp){
        // Offline diagnostics retain their existing recovery. Online recovery
        // is scoped to the actual local player and the current native contact.
        const bool owner=authority==HitAuthority::Offline;
        int32_t legacyDamage=0;std::memcpy(&legacyDamage,static_cast<const std::byte*>(payload)+0x18c,4);
        // Preserve the offline diagnostic path. Online PvP uses the actual
        // calculated float field consumed by the native application.
        const int32_t damage=owner?legacyDamage:CalculatedWord(payload,0x18c);
        uint32_t targetFlags=0;std::memcpy(&targetFlags,reinterpret_cast<const void*>(victim+0x275),4);
        uint8_t worldFlags=0;std::memcpy(&worldFlags,reinterpret_cast<const void*>(rt.main.Addr(0x22cf662)),1);
        // Revalidate the registered pair after the native call. A native
        // setter (including an unchanged value) is authoritative; do not
        // bypass it. The online gate uses the verified native protection bits.
        const bool valid=owner&&hpHooks.load()==2&&Eligible(rt,heap,victim,attacker)==authority;
        if(nativePairDamage&&owner&&before==after&&damage>0&&!hit.scope.setterCalled)++pairNativeRecoverySkipped;
        const auto hpFlags=heap.Read<uint32_t>(victim+0x4b0);
        // Defer paired recovery until the verified outer callback returns.
        // Visual-only applications cannot supply a damage candidate.
        if(incoming&&OnlineHit(authority)&&pairLedger&&pairLedger->localIncoming&&
           NativeContactScope::MatchesPair(victim,attacker,accepted)){
            const bool protectedPair=descriptorProtectedBefore||
                LocalHpProtected(rt,heap,victim,payload,hpFlags|hpFlagsBefore,
                    targetFlags|targetFlagsBefore,worldFlags|worldFlagsBefore);
            uint8_t stabilityGate=0;std::memcpy(&stabilityGate,reinterpret_cast<const void*>(rt.main.Addr(0x22cf65a)),1);
            const auto cap=heap.Read<int32_t>(victim+0x39c);
            const bool suppressImpact=stabilityGate||cap!=stabilityCapBefore||
                ((hpFlags|hpFlagsBefore)&(1u<<10))||payloadBytes[0x114]||
                payloadBytes[0x174]||payloadBytes[0x175]||payloadBytes[0x179]||payloadBytes[0x17a]||after<=0;
            const bool reject=(mode&1u)||(hit.scope.setterCalled&&!hit.scope.suppressNativeIncoming)||
                after!=before||protectedPair;
            pairLedger->Offer(reject?0:damage,CalculatedWord(payload,0x190),
                (mode&1u)||suppressImpact||protectedPair);
        }
        auto* contact=incoming&&OnlineHit(authority)?
            NativeContactScope::FindOrdinary(victim,attacker,payload,accepted):nullptr;
        const bool scoped=contact&&!contact->impactCaptured&&!contact->recovered.Valid();
        const bool protectedLocal=scoped&&(descriptorProtectedBefore||
            LocalHpProtected(rt,heap,victim,payload,hpFlags|hpFlagsBefore,targetFlags|targetFlagsBefore,
                worldFlags|worldFlagsBefore));
        const bool recoverOffline=invasion::RecoverPlayerHit(valid&&!nativePairDamage,
            hit.scope.setterCalled,before,after,damage,hpFlags,targetFlags,worldFlags);
        bool artificialHp=false;
        if(recoverOffline){
            const bool terminal=damage>=before&&hit.scope.deferReplica&&StageTerminal(heap,accepted);
            Call(rt,kSetHp,victim,terminal?1:damage>=before?0:before-damage);
            after=terminal?0:heap.Read<int32_t>(victim+0x388);
            if(after<before){
                ++pvpRecovery;
                artificialHp=true;
            }
        }
        // Stability is calculated from the validated contact, independently
        // of which peer later applies the authoritative HP change.
        // Incoming Process deliberately passes visual-only mode to nested
        // Apply to protect HP. The original authorized ordinary contact
        // still owns equilibrium; do not confuse that forced bit with an
        // originally visual-only contact.
        if(scoped&&contact->ordinaryImpactAllowed&&!protectedLocal&&!nativePairDamage&&
           (!hit.scope.setterCalled||hit.scope.suppressNativeIncoming)&&after==before){
            const auto live=ReadLivePlayerTable(rt,heap);
            if(live&&live.local==victim&&live.manager==accepted.manager&&
               ((damage>0&&damage<=10000000)||CalculatedWord(payload,0x190)>0)){
                const auto* bytes=static_cast<const uint8_t*>(payload);
                const auto stabilityAfter=heap.Read<int32_t>(victim+0x398);
                const auto cap=heap.Read<int32_t>(victim+0x39c);
                auto& feedback=contact->feedback;
                feedback.calculatedImpact=CalculatedWord(payload,0x190);
                feedback.stabilityBefore=stabilityBefore;
                feedback.stabilityAfter=stabilityAfter;
                feedback.hpRecovered=false;
                feedback.stabilityObserved=true;
                feedback.stabilityCap=cap;
                uint8_t stabilityGate=0;std::memcpy(&stabilityGate,reinterpret_cast<const void*>(rt.main.Addr(0x22cf65a)),1);
                // Native stability is retained whenever it changed, or
                // when the native calculation marked guard/stagger/reset.
                const bool suppress=stabilityGate||cap!=stabilityCapBefore||
                    ((hpFlags|hpFlagsBefore)&(1u<<10))||bytes[0x114]||
                    bytes[0x174]||bytes[0x175]||bytes[0x179]||bytes[0x17a]||after<=0;
                feedback.receiptStabilityEligible=!suppress&&feedback.calculatedImpact==0&&
                    stabilityBefore==stabilityAfter&&cap>=-50&&cap<=10000000&&
                    stabilityBefore>=-50&&stabilityBefore<=cap;
                const auto expected=impact::MissingStability(true,suppress,stabilityBefore,stabilityAfter,
                    cap,feedback.calculatedImpact);
                if(expected!=stabilityAfter){
                    Write<int32_t>(victim+0x398,expected);
                    feedback.stabilityAfter=heap.Read<int32_t>(victim+0x398);
                    feedback.stabilityRecovered=feedback.stabilityAfter==expected;
                }
                contact->impactCaptured=true;
            }
        }
        if(after==before){
            ++pvpNoHp;
            if(OnlineHit(authority)){
                if(incoming)++pvpIncomingNoHp;
                else ++pvpOutgoingNoHp;
            }
        }
    }
    lastBefore=before;lastAfter=after;
    if(pvp){
        if(after<before){
            ++pvpHpChanged;
            if(incoming)++pvpIncomingReduced;
            else ++pvpOutgoingReduced;
        }
        if(observeReaction){
            const auto live=ReadLivePlayerTable(rt,heap);
            if(!live||live.local!=attacker||live.manager!=accepted.manager||
               !RegisteredMimic(rt,heap,live,victim,accepted.profile,accepted.key)||!LiveOnlineBinding(accepted))return;
            const bool localInvader=invasion::localRole.load()==invasion::Role::Invader;
            if(localInvader&&after<before)++invaderOutgoingApplied;
            const auto observed=animation::ReadActiveCritical(heap,victim);
            const auto reaction=animation::NewCritical(priorReaction,observed)?observed:animation::CriticalObservation{};
            const auto hpFlags=heap.Read<uint32_t>(victim+0x4b0);
            uint32_t targetFlags=0;std::memcpy(&targetFlags,reinterpret_cast<const void*>(victim+0x275),4);
            uint8_t worldFlags=0;std::memcpy(&worldFlags,reinterpret_cast<const void*>(rt.main.Addr(0x22cf662)),1);
            const bool protectedHit=descriptorProtectedBefore||
                LocalHpProtected(rt,heap,victim,payload,hpFlags|hpFlagsBefore,
                    targetFlags|targetFlagsBefore,worldFlags|worldFlagsBefore);
            const int32_t calculated=CalculatedWord(payload,0x18c);
            // The descriptor may be cleared or the original mode may have
            // been visual before NativeHitMode authorized this local contact.
            // A verified native HP reduction is independent evidence.
            const int32_t confirmed=ConfirmedPairResidual(before,after,0);
            const bool useCalculated=calculated>0&&!(mode&1u)&&!protectedHit;
            const int32_t damage=useCalculated?calculated:confirmed;
            const bool validDamage=damage>0&&!PairDamageScope::Published(victim,attacker);
            if(validDamage){
                if(useCalculated)++pvpCalculated;else ++pvpConfirmedFallback;
                const int32_t receiptAfter=damage>=before?0:before-damage;
                const auto observedPair=livePair.Evidence();
                if(!incoming&&animation::pair_clip::ActiveFromInitiator(observedPair))
                    PublishPair(accepted,attacker,before,observedPair,{},true,false);
                const auto activePairInstance=!incoming?CurrentPairInstance(accepted,attacker,observedPair):0;
                auto pairEvidence=activePairInstance>0?observedPair:animation::PairEvidence{};
                const auto pairReaction=reaction.Valid()&&reaction.PairValid()?reaction:animation::CriticalObservation{};
                if(pairEvidence.Valid()&&!animation::PairFields(damage,
                       pairReaction.Valid()?pairReaction.id:-1,pairReaction.Valid()?pairReaction.slot:-1,pairEvidence)){
                    pairEvidence={};
                }
                const auto receiptPairInstance=pairEvidence.Valid()?activePairInstance:0;
                const int32_t pairPhase=PvpPairPhase(pairEvidence);
                const auto stabilityAfter=heap.Read<int32_t>(victim+0x398);
                const int32_t impactValue=CalculatedWord(payload,0x190);
                const auto receiptReaction=pairEvidence.Valid()?pairReaction:reaction;
                const auto* presentation=NativeContactScope::FindOrdinary(victim,attacker,payload,accepted);
                const auto receiptSequence=RecordPvp(accepted,before,receiptAfter,receiptReaction,
                       pairEvidence,receiptPairInstance,impactValue,stabilityBefore,stabilityAfter,
                       receiptReaction.Valid()?receiptReaction.token:-1,
                       presentation?presentation->feedback.stages:0,damage);
                if(receiptSequence){
                    ++pvpProduced;
                    PairDamageScope::MarkReactionPublished(victim,attacker,receiptReaction);
                    if(activePairInstance>0)MarkPairDamagePublished(accepted,attacker,activePairInstance,pairPhase,
                        int32_t(receiptSequence));
                    if(pairLedger){
                        PairDamageScope::MarkPublished(victim,attacker);
                        PairDamageScope::Account(victim,attacker,std::min(damage,before),damage>=before);
                    }
                    if(localInvader)++invaderReceipts;
                }else ++pvpProducerRejected;
            }else if(!(mode&1u)&&!protectedHit&&!PairDamageScope::Published(victim,attacker)&&
                     (reaction.Valid()||CalculatedWord(payload,0x190)>0)){
                const int32_t impactValue=CalculatedWord(payload,0x190);
                const auto* presentation=NativeContactScope::FindOrdinary(victim,attacker,payload,accepted);
                if(RecordPvp(accepted,before,before,reaction,{},0,impactValue,stabilityBefore,
                    heap.Read<int32_t>(victim+0x398),reaction.Valid()?reaction.token:-1,
                    presentation?presentation->feedback.stages:0))
                    PairDamageScope::MarkReactionPublished(victim,attacker,reaction);
            }
        }
        return;
    }
    if(authority==HitAuthority::Host){
        if(after<before){++hostHpChanged;RecordHostReceipt(accepted,before,after);}
        else ++hostHpUnchanged;
    }
    else if(authority==HitAuthority::Client){if(after<before)++clientHpChanged;else ++clientHpUnchanged;}
    else if(after<before)++hpChanged;else ++hpUnchanged;
}
// Unique direct BL from the native ThrowNode recipient handler 0319454.
// 02d6364 constructs the game's actual paired attack descriptor and invokes
// the recipient's native combat virtual. Observe confirmed health loss
// around that call, accounting for nested Apply receipts exactly once.
inline uint64_t PairContact(uintptr_t victim,uintptr_t attacker,uintptr_t parameter,uintptr_t mode,
                            uintptr_t arg5,uintptr_t arg6,uintptr_t arg7,uintptr_t arg8){
    const auto& rt=GetRuntime();
    const auto original=[&](uintptr_t flags){return dsr_guest_call8(reinterpret_cast<const void*>(rt.main.Addr(kPairContact)),
        victim,attacker,parameter,flags,arg5,arg6,arg7,arg8);};
    Heap heap;
    if(!PlayerContact(rt,heap,victim,attacker))return original(mode);
    const auto live=ReadLivePlayerTable(rt,heap);
    const bool localEndpoint=live&&(live.local==victim||live.local==attacker);
    const bool incoming=localEndpoint&&live.local==victim;
    const uintptr_t local=localEndpoint?live.local:0,replica=incoming?attacker:victim;
    // The verified native recipient callback can outlive the ordinary
    // source animation. Validate its reciprocal nodes and exact parameter
    // before using that contact as alternative action evidence.
    bool verified=false;
    int32_t verifiedParameter=-1;
    unsigned verifiedSourceState=0;
    animation::PairEvidence verifiedEvidence{};
    if(parameter&&localEndpoint){
        const auto pair=animation::native_pair::Read(rt,heap,local,replica);
        if(pair&&IsolatedAnimation(rt,heap,local,replica)&&
           (!incoming||pair.remoteState==1||pair.remoteState==3)){
            const auto node=animation::native_pair::ReadNode(heap,victim);
            // Verified caller's on-stack {ThrowParam row, param ID}.
            uintptr_t row=0;uint32_t id=0;
            std::memcpy(&row,reinterpret_cast<const void*>(parameter),sizeof(row));
            std::memcpy(&id,reinterpret_cast<const void*>(parameter+8),sizeof(id));
            verified=node.address&&row==node.parameter&&id==node.param&&id==pair.param;
            if(verified&&id<=0x7fffffffu){
                verifiedParameter=int32_t(id);verifiedSourceState=pair.remoteState;verifiedEvidence=pair.Evidence();
            }
        }
    }
    Binding b{};
    const auto authority=Eligible(rt,heap,victim,attacker,&b,nullptr,verified&&incoming);
    if(authority==HitAuthority::Blocked)return 0;
    if(!OnlineHit(authority))return original(mode);
    ++pairContactCalls;
    const auto rejected=[&]()->uint64_t{return b.actor==attacker?0:original(mode);};
    if(!verified||!localEndpoint||incoming!=(b.actor==attacker))return rejected();
    if(b.actor!=replica||b.manager!=live.manager||
       !RegisteredMimic(rt,heap,live,replica,b.profile,b.key)||
       b.receiptEpoch!=receiptEpoch.load()||!FreshBinding(b))return rejected();
    ++pairContactValidated;
    const int before=heap.Read<int32_t>(victim+0x388);
    const auto hp=heap.Read<int32_t>(victim+0x38c);
    if(before<=0||before>hp||hp>10000000)return rejected();
    const int32_t stabilityBefore=incoming?heap.Read<int32_t>(victim+0x398):0;
    const int32_t stabilityCapBefore=incoming?heap.Read<int32_t>(victim+0x39c):0;
    // Capture the exact local replica track, and only nominate a missing
    // recipient clip if neither native recipient slot owns a request.
    impact::PairVisual missingVisual{};
    if(incoming&&verifiedParameter>=0){
        using namespace animation::pair_clip;
        const auto base=ReadPlan(rt,heap,verifiedParameter);
        const auto source=CapturePairedTrack(heap,attacker,base,verifiedSourceState,28);
        const auto plan=PhasePlan(base,source.phase);
        if(source.phase>=0&&source.track.token>=0&&plan.Valid()&&source.track.time>=0.f&&source.track.time<=.70f){
            const auto slots=InspectEntrySlots(heap,animation::Component(heap,victim),plan.recipient);
            if(!slots.pending&&!slots.occupied&&!slots.matching)
                missingVisual={source.track.id,plan.recipient,source.track.slot,source.track.token,source.phase};
        }
    }
    if(incoming){++pairContactIncoming;RecordIncomingContact(b,victim);}
    else ++pairContactOutgoing;
    IncomingPairScope visual(victim,attacker,incoming);
    PairDamageScope damage(victim,attacker,true);
    damage.localIncoming=incoming;
    damage.suppressNativeIncoming=incoming;
    // Pass the original ABI/flag unchanged. Known nested Process/Apply
    // hooks still enforce their own authority; no synthetic hit is called.
    impact::Feedback pairedFeedback{};
    const auto result=[&](){
        NativeContactScope contact(victim,attacker,nullptr,b,incoming,true,
            incoming?animation::ReadActiveCritical(heap,victim):animation::CriticalObservation{});
        const auto result=original(mode);
        pairedFeedback=contact.feedback;
        return result;
    }();
    const auto afterLive=ReadLivePlayerTable(rt,heap);
    if(!afterLive||afterLive.local!=local||afterLive.manager!=live.manager||afterLive.profile!=live.profile||
       !RegisteredMimic(rt,heap,afterLive,replica,b.profile,b.key)||
       b.receiptEpoch!=receiptEpoch.load()||!netEnabled.load())return result;
    const int observed=heap.Read<int32_t>(victim+0x388);
    if(incoming){
        // Direct native reductions are observable, but must
        // not be turned into another outgoing damage receipt.
        if(observed>=0&&observed<before)++pairContactIncomingHp;
        // The remote receipt owns HP; preserve calculated pair stability
        // without depending on a native reduction.
        uint32_t targetFlags=0;std::memcpy(&targetFlags,reinterpret_cast<const void*>(victim+0x275),4);
        uint8_t worldFlags=0;std::memcpy(&worldFlags,reinterpret_cast<const void*>(rt.main.Addr(0x22cf662)),1);
        const auto hpFlags=heap.Read<uint32_t>(victim+0x4b0);
        const bool protectedPair=LocalHpProtected(rt,heap,victim,nullptr,hpFlags,targetFlags,worldFlags);
        const int32_t after=observed;
        const bool nativePairLoss=observed>=0&&observed<before;
        if(!protectedPair&&!(mode&1u)&&!nativePairLoss){
            if(damage.candidates==1&&damage.candidateDamage>0&&damage.candidateImpact>0&&!damage.impactSuppressed){
                pairedFeedback.calculatedImpact=damage.candidateImpact;
                pairedFeedback.stabilityBefore=stabilityBefore;
                pairedFeedback.stabilityAfter=heap.Read<int32_t>(victim+0x398);
                pairedFeedback.hpRecovered=false;
                uint8_t stabilityGate=0;std::memcpy(&stabilityGate,reinterpret_cast<const void*>(rt.main.Addr(0x22cf65a)),1);
                const auto cap=heap.Read<int32_t>(victim+0x39c);
                const bool suppress=stabilityGate||cap!=stabilityCapBefore||after<=0;
                const auto expected=impact::MissingStability(true,suppress,stabilityBefore,pairedFeedback.stabilityAfter,
                    cap,pairedFeedback.calculatedImpact);
                if(expected!=pairedFeedback.stabilityAfter){
                    Write<int32_t>(victim+0x398,expected);
                    pairedFeedback.stabilityAfter=heap.Read<int32_t>(victim+0x398);
                    pairedFeedback.stabilityRecovered=pairedFeedback.stabilityAfter==expected;
                }
            }
            if(pairedFeedback.HasPresentationEvidence()){
                const auto current=ReadLivePlayerTable(rt,heap);
                if(current&&current.local==victim&&current.manager==b.manager&&current.profile==live.profile&&verifiedParameter>=0){
                    using namespace animation::pair_clip;
                    if(missingVisual.Valid()){
                        const auto track=ExactTrack(heap,attacker,missingVisual.source,missingVisual.slot);
                        const auto slots=InspectEntrySlots(heap,animation::Component(heap,victim),missingVisual.recipient);
                        if(!missingVisual.Matches(track.id,track.slot,track.token)||!std::isfinite(track.time)||track.time<0.f||track.time>.70f||
                           slots.pending||slots.occupied||slots.matching)missingVisual={};
                    }
                    RecordLocalImpact(b,victim,current.profile,{before,after,hp},impact::Route::Paired,
                        verifiedParameter,missingVisual,pairedFeedback,0,0,PvpPairPhase(verifiedEvidence));
                }
            }
        }
        return result;
    }
    const int after=damage.logicalZero?0:observed;
    if(FreshBinding(b))
        PublishConfirmedPairLoss(b,victim,attacker,before,after,verifiedEvidence,damage);
    return result;
}
inline void ObserveHp(uintptr_t victim,int32_t value){
    const auto& rt=GetRuntime();
    bool suppress=false;
    for(auto* p=PairDamageScope::current;p;p=p->previous)
        if(p->victim==victim&&p->localIncoming){
            p->setterCalled=true;
            if(p->suppressNativeIncoming){
                Heap heap;
                if(heap.Contains(victim,0x390)&&value<heap.Read<int32_t>(victim+0x388))suppress=true;
            }
        }
    for(auto* scope=currentHit;scope;scope=scope->parent)if(scope->victim==victim){
        scope->setterCalled=true;++setterCalls;
        if(scope->suppressNativeIncoming){
            Heap heap;
            if(heap.Contains(victim,0x390)&&value<heap.Read<int32_t>(victim+0x388))suppress=true;
        }
        if(value<=0&&scope->deferReplica){
            Heap heap;
            if(StageTerminal(heap,scope->replica)){
                scope->logicalZero=true;
                value=1;
            }
        }
    }
    if(suppress)return;
    Call(rt,kSetHp,victim,value);
}
template<uint64_t Offset,impact::Stage Stage>
inline void Present(uintptr_t victim,uintptr_t attacker,uintptr_t payload,uintptr_t arg4,
                    uintptr_t arg5,uintptr_t arg6,uintptr_t arg7,uintptr_t arg8){
    const auto& rt=GetRuntime();
    dsr_guest_call8(reinterpret_cast<const void*>(rt.main.Addr(Offset)),victim,attacker,payload,arg4,arg5,arg6,arg7,arg8);
    NativeContactScope::Presented(victim,attacker,payload,Stage);
}
inline bool DeferredVisualOnly(uintptr_t victim,uintptr_t attacker,uintptr_t payload){
    return NativeContactScope::VisualOnlyMatches(victim,attacker,payload);
}
inline void PresentDeferredReaction(uintptr_t victim,uintptr_t attacker,uintptr_t payload,
    uintptr_t arg4,uintptr_t arg5,uintptr_t arg6,uintptr_t arg7,uintptr_t arg8){
    const auto& rt=GetRuntime();
    const auto reactionMode=OfflineDeferredReactionMode(arg5,
        DeferredVisualOnly(victim,attacker,payload));
    dsr_guest_call8(reinterpret_cast<const void*>(rt.main.Addr(kHitReaction)),
        victim,attacker,payload,arg4,reactionMode,arg6,arg7,arg8);
    NativeContactScope::Presented(victim,attacker,payload,impact::Stage::Reaction);
}
inline void SuppressVisualOnlyEquilibrium(uintptr_t actor,uintptr_t attacker,
    int32_t amount,uint32_t nativeGate,uint32_t stateGate){
    const auto& rt=GetRuntime();
    const bool visualOnly=NativeContactScope::VisualOnlyEquilibriumMatches(actor,attacker);
    const auto forwardedAmount=VisualOnlyEquilibriumAmount(amount,visualOnly);
    const auto forwardedPartner=VisualOnlyEquilibriumPartner(attacker,visualOnly);
    if(visualOnly){
        if(NativeContactScope::OfflineForwardActorsMatch(actor,attacker))++offlineNpcEquilibriumGated;
        else ++onlineNpcEquilibriumGated;
    }
    dsr_guest_call8(reinterpret_cast<const void*>(rt.main.Addr(kHitEquilibrium)),
        actor,forwardedPartner,static_cast<uint32_t>(forwardedAmount),nativeGate,stateGate,0,0,0);
}
inline bool Patch(Runtime& rt,uint64_t site,uint64_t target,const void* hook,bool tail=false){
    if(!site||!TextTarget(rt,rt.main.Addr(target)))return false;
    const uint32_t expected=(tail?0x14000000u:0x94000000u)|(uint32_t((int64_t(target)-int64_t(site))/4)&0x03ffffffu);
    std::string error;
    const bool ok=rt.main.HookCall(site,expected,hook,&error,tail);
    if(!ok)LOGW("MimicCombat","authority hook at %llx: %s",static_cast<unsigned long long>(site),error.c_str());
    return ok;
}
inline void Install(Runtime& rt){
    // Ghidra Switch 1.0.0: the native faction check is called once in
    // 02d5eec..02d601f, before the Process/Apply pipeline. Match the
    // pristine BL and require a unique site, leaving every other caller
    // of 0378884 and every other native collision gate untouched.
    uint64_t factionSite=0;unsigned factionCandidates=0;
    for(uint64_t pc=kHitEligibility;pc<kHitEligibilityEnd;pc+=4){
        if(!TextTarget(rt,rt.main.Addr(pc))||pc+4>rt.main_nso.image.size())break;
        uint32_t op=0,pristine=0;
        std::memcpy(&op,reinterpret_cast<const void*>(rt.main.Addr(pc)),4);
        std::memcpy(&pristine,rt.main_nso.image.data()+pc,4);
        const uint32_t expected=0x94000000u|(uint32_t((int64_t(kNativeFactionAllows)-int64_t(pc))/4)&0x03ffffffu);
        if(op==expected&&pristine==expected){factionSite=pc;++factionCandidates;}
    }
    if(factionCandidates==1&&Patch(rt,factionSite,kNativeFactionAllows,reinterpret_cast<const void*>(&FactionAllows)))++factionHooks;
    LOGI("MimicCombat","native faction gate candidates=%u hooks=%u",factionCandidates,factionHooks.load());
    // Locate exact direct BL callers of the two verified native hit
    // functions throughout the executable text. Player-target dispatch can
    // originate outside the original NPC-focused caller window.
    // Preserve the same ABI and arguments; Eligible still restricts every
    // change to validated actors. The sole exception is the exact verified
    // Process wrapper range below, where a tail B preserves the original LR.
    const uint64_t textBegin=rt.main_nso.text.mem_offset;
    const uint64_t textEnd=textBegin+rt.main_nso.text.size;
    for(uint64_t pc=textBegin;pc+4<=textEnd;pc+=4){
        if(!TextTarget(rt,rt.main.Addr(pc)))break;
        uint32_t op=0;std::memcpy(&op,reinterpret_cast<const void*>(rt.main.Addr(pc)),4);
        const auto opcode=op&0xfc000000u;
        const bool tail=opcode==0x14000000u;
        if(opcode!=0x94000000u&&!(tail&&pc>=0x2d6aac&&pc<kHitProcess))continue;
        const auto branch=static_cast<int32_t>(op<<6)>>6;
        const int64_t target=int64_t(pc)+int64_t(branch)*4;
        if(target==int64_t(kHitProcess)){
            if(tail)++processTailCandidates;else ++processDirectCandidates;
            // No arbitrary B, indirect call, function-entry overwrite, or
            // change to arguments. Match the original image instruction too.
            if(pc+4>rt.main_nso.image.size())continue;
            uint32_t pristine=0;std::memcpy(&pristine,rt.main_nso.image.data()+pc,4);
            if(pristine!=op)continue;
            if(Patch(rt,pc,kHitProcess,reinterpret_cast<const void*>(&Process),tail)){
                processHook=true;++processSites;if(tail)++processTailSites;
            }
        }else if(!tail&&target==int64_t(kHitApply)&&Patch(rt,pc,kHitApply,reinterpret_cast<const void*>(&Apply))){
            applyHook=true;++applySites;
            // Exact function range verified in the 1.0.0 XML export.
            if(pc>=kHitProcess&&pc<0x2d6ea0)pairProcessApplyHook=true;
        }
    }
    // Observe the original Process continuation only. All three native
    // routines receive the original descriptor/arguments and run once at
    // their original call sites; never dispatch a second effect or reaction.
    if(rt.main_nso.build_id_hex==player_reader::kSwitch100BuildId){
        for(uint64_t pc=kHitProcess;pc<0x2d6ea0;pc+=4){
            if(!TextTarget(rt,rt.main.Addr(pc))||pc+4>rt.main_nso.image.size())break;
            uint32_t op=0,pristine=0;
            std::memcpy(&op,reinterpret_cast<const void*>(rt.main.Addr(pc)),4);
            std::memcpy(&pristine,rt.main_nso.image.data()+pc,4);
            if(op!=pristine||(op&0xfc000000u)!=0x94000000u)continue;
            const auto target=int64_t(pc)+int64_t(static_cast<int32_t>(op<<6)>>6)*4;
            const void* observer=nullptr;
            if(target==int64_t(kHitEffects))observer=reinterpret_cast<const void*>(&Present<kHitEffects,impact::Stage::Effects>);
            else if(target==int64_t(kHitImpulse))observer=reinterpret_cast<const void*>(&Present<kHitImpulse,impact::Stage::Impulse>);
            else if(target==int64_t(kHitReaction))observer=reinterpret_cast<const void*>(&Present<kHitReaction,impact::Stage::Reaction>);
            if(observer&&Patch(rt,pc,uint64_t(target),observer))++presentationHooks;
        }
    }
    // Deferred path from FUN_71002D96B4: keep HitEffects' actor-state
    // argument untouched, while restoring visual-only mode to HitReaction.
    if(rt.main_nso.build_id_hex==player_reader::kSwitch100BuildId){
        for(uint64_t pc=kHitDeferredReaction;pc<kHitDeferredReactionEnd;pc+=4){
            if(!TextTarget(rt,rt.main.Addr(pc))||pc+4>rt.main_nso.image.size())break;
            uint32_t op=0,pristine=0;
            std::memcpy(&op,reinterpret_cast<const void*>(rt.main.Addr(pc)),4);
            std::memcpy(&pristine,rt.main_nso.image.data()+pc,4);
            if(op!=pristine||(op&0xfc000000u)!=0x94000000u)continue;
            const auto target=int64_t(pc)+int64_t(static_cast<int32_t>(op<<6)>>6)*4;
            const void* observer=nullptr;
            if(target==int64_t(kHitEffects))observer=reinterpret_cast<const void*>(&Present<kHitEffects,impact::Stage::Effects>);
            else if(target==int64_t(kHitReaction))observer=reinterpret_cast<const void*>(&PresentDeferredReaction);
            if(observer&&Patch(rt,pc,uint64_t(target),observer))++deferredPresentationHooks;
        }
    }
    // HitReaction calls FUN_71002D9A68 once. Its final argument is a separate
    // equilibrium gate derived from actor state, not HitReaction's mode bit.
    // Only this exact call site is wrapped for an active local forward.
    if(rt.main_nso.build_id_hex==player_reader::kSwitch100BuildId){
        uint64_t site=0;unsigned candidates=0;
        for(uint64_t pc=kHitReaction;pc<kHitDeferredReaction;pc+=4){
            if(!TextTarget(rt,rt.main.Addr(pc))||pc+4>rt.main_nso.image.size())break;
            uint32_t op=0,pristine=0;
            std::memcpy(&op,reinterpret_cast<const void*>(rt.main.Addr(pc)),4);
            std::memcpy(&pristine,rt.main_nso.image.data()+pc,4);
            if(op!=pristine||(op&0xfc000000u)!=0x94000000u)continue;
            const auto target=int64_t(pc)+int64_t(static_cast<int32_t>(op<<6)>>6)*4;
            if(target==int64_t(kHitEquilibrium)){site=pc;++candidates;}
        }
        if(candidates==1)
            equilibriumGateHook=Patch(rt,site,kHitEquilibrium,
                reinterpret_cast<const void*>(&SuppressVisualOnlyEquilibrium));
        if(candidates!=1||!equilibriumGateHook.load())
            LOGW("MimicCombat","native equilibrium gate hook unavailable candidates=%u",candidates);
    }
    // Observe both native HP-setter call sites inside application, not globally.
    for(uint64_t pc=0x2d7adc;pc<0x2d807c;pc+=4){
        if(!TextTarget(rt,rt.main.Addr(pc)))break;
        uint32_t op=0;std::memcpy(&op,reinterpret_cast<const void*>(rt.main.Addr(pc)),4);
        const uint32_t expected=0x94000000u|(uint32_t((int64_t(kSetHp)-int64_t(pc))/4)&0x03ffffffu);
        if(op==expected&&Patch(rt,pc,kSetHp,reinterpret_cast<const void*>(&ObserveHp)))++hpHooks;
    }
    // The exact caller/function range is present in the supplied 1.0.0
    // export. Confirm both loaded and pristine BL and require uniqueness.
    if(rt.main_nso.build_id_hex==player_reader::kSwitch100BuildId&&processHook.load()&&applyHook.load()&&hpHooks.load()==2){
        uint64_t site=0;unsigned candidates=0;
        for(uint64_t pc=kPairContactCaller;pc<kPairContactCallerEnd;pc+=4){
            if(!TextTarget(rt,rt.main.Addr(pc))||pc+4>rt.main_nso.image.size())break;
            uint32_t op=0,pristine=0;
            std::memcpy(&op,reinterpret_cast<const void*>(rt.main.Addr(pc)),4);
            std::memcpy(&pristine,rt.main_nso.image.data()+pc,4);
            const uint32_t expected=0x94000000u|(uint32_t((int64_t(kPairContact)-int64_t(pc))/4)&0x03ffffffu);
            if(op==expected&&pristine==expected){site=pc;++candidates;}
        }
        if(candidates==1)pairContactHook=Patch(rt,site,kPairContact,reinterpret_cast<const void*>(&PairContact));
    }
    LOGI("MimicCombat","native authority process=%d apply=%d hp observers=%u pair contact=%d",int(processHook.load()),int(applyHook.load()),hpHooks.load(),int(pairContactHook.load()));
}
inline std::string StatusLine(){
    return "Hit offline · processamento "+std::string(processHook.load()?"ON":"OFF")+
        " ("+std::to_string(processSites.load())+") · aplicação "+std::string(applyHook.load()?"ON":"OFF")+
        " ("+std::to_string(applySites.load())+")"+
        " · entradas "+std::to_string(processHits.load())+" · hits "+std::to_string(applyHits.load())+
        " · modo visual "+std::to_string(visualHits.load())+
        " · setters "+std::to_string(setterCalls.load())+" (hooks "+std::to_string(hpHooks.load())+"/2)"+
        " · presentation hooks "+std::to_string(presentationHooks.load())+
        " · deferred hooks "+std::to_string(deferredPresentationHooks.load())+"/2"+
        " · HP reduzido "+std::to_string(hpChanged.load())+" · HP inalterado "+std::to_string(hpUnchanged.load())+
        "\nOffline NPC → player nativo · candidatos "+std::to_string(offlineNpcReactionCandidates.load())+
        " · encaminhados "+std::to_string(offlineNpcReactionForwarded.load())+
        " · reações "+std::to_string(offlineNpcReactionStages.load())+
        " · tracks locais "+std::to_string(offlineNpcReactionTracks.load())+
        " · sem track imediato "+std::to_string(offlineNpcReactionNoTrack.load())+
        " · pares/ações preservados "+std::to_string(offlineNpcReactionPairBlocked.load())+
        " · contatos detectados "+std::to_string(offlineNpcReactionObserved.load())+
        " · preflight recusado "+std::to_string(offlineNpcReactionPreflightRejected.load())+
        " · sem impacto final "+std::to_string(offlineNpcReactionNoImpact.load())+
        " · modo visual já ativo "+std::to_string(offlineNpcReactionModeBlocked.load())+
        " · identidade recusada "+std::to_string(offlineNpcReactionIdentityBlocked.load())+
        " · revalidação recusada "+std::to_string(offlineNpcReactionPostRejected.load())+
        " · contexto nativo ausente "+std::to_string(offlineNpcReactionStoredContextMissing.load())+
        " · deferred pedidos "+std::to_string(offlineNpcDeferredRequested.load())+
        " · despachados "+std::to_string(offlineNpcDeferredDispatched.load())+
        " · recusados "+std::to_string(offlineNpcDeferredRejected.load())+
        " · contexto liberado "+std::to_string(offlineNpcDeferredContextCleared.load())+
         " · bloqueios de equilíbrio "+std::to_string(offlineNpcEquilibriumGated.load())+
         " · gate indisponível "+std::to_string(offlineNpcEquilibriumGateUnavailable.load())+
        " · side effects HP/equilíbrio "+std::to_string(offlineNpcReactionSideEffects.load())+
        "\nNPC → Mimic online · candidatos "+std::to_string(onlineNpcReactionCandidates.load())+
        " · deferred nativo "+std::to_string(onlineNpcReactionDispatched.load())+
        " · recusados "+std::to_string(onlineNpcReactionRejected.load())+
        " · sem track "+std::to_string(onlineNpcReactionNoTrack.load())+
        " · side effects HP/equilíbrio "+std::to_string(onlineNpcReactionSideEffects.load())+
        " · gate equilíbrio "+std::to_string(onlineNpcEquilibriumGated.load())+
        " · gate indisponível "+std::to_string(onlineNpcEquilibriumGateUnavailable.load())+
        "\nHit online · autoridade "+std::string(netEnabled.load()?(netHosting.load()?"host":"cliente local"):"sem sessão")+
        " · entradas "+std::to_string(hostProcessHits.load())+" · hits "+std::to_string(hostApplyHits.load())+
        " · HP reduzido "+std::to_string(hostHpChanged.load())+" · HP inalterado "+std::to_string(hostHpUnchanged.load())+
        "\nHit cliente · entradas "+std::to_string(clientProcessHits.load())+
        " · hits "+std::to_string(clientApplyHits.load())+
        " · HP reduzido "+std::to_string(clientHpChanged.load())+
        " · HP inalterado "+std::to_string(clientHpUnchanged.load())+
        " · Mimic sem vínculo "+std::to_string(unboundHits.load())+
        "\nInvasion combat · bloqueios "+std::to_string(invasionBlocked.load())+" · PvP "+std::to_string(pvpHits.load())+" · HP reduzido "+std::to_string(pvpHpChanged.load())+
        "\nInvasion NPC · bloqueios local "+std::to_string(npcInvaderLocalBlocked.load())+
        " · réplicas "+std::to_string(npcInvaderReplicaBlocked.load())+
        "\nPvP · processamento "+std::to_string(pvpProcessed.load())+
        " · recebido "+std::to_string(pvpIncoming.load())+" / HP reduzido "+std::to_string(pvpIncomingReduced.load())+
        " · causado "+std::to_string(pvpOutgoing.load())+" / HP reduzido "+std::to_string(pvpOutgoingReduced.load())+
        "\nMimic HP lógico · fatais diferidos "+std::to_string(deferredFatal.load())+
        "\nBot contatos brutos · atacante "+std::to_string(botRawIncoming.load())+
        " · alvo "+std::to_string(botRawOutgoing.load())+
        "\nPvP facção · hook "+std::to_string(factionHooks.load())+"/1 · autorizados "+std::to_string(factionAllowed.load())+
        " · rejeições nativas corrigidas "+std::to_string(factionNativeRejected.load())+
        " · bloqueados "+std::to_string(factionBlocked.load())+
        "\nParry diagnóstico · contatos "+std::to_string(parryProcessProbes.load())+
        " · elegibilidade "+std::to_string(parryEligibilityProbes.load())+
        " · candidatos "+std::to_string(parryCandidates.load())+
        " · duplas invertidas "+std::to_string(reversedPairEntries.load())+
        " · mudanças de estado nativo "+std::to_string(parryNativeStateChanges.load())+
        "\nPvP diagnóstico · contatos "+std::to_string(pvpNativeEntries.load())+
        " · aplicação nativa "+std::to_string(pvpNativeApply.load())+
        " · política nativa "+std::to_string(pvpPolicyNative.load())+
        " · HP nativo suprimido "+std::to_string(pvpNativeSuppressed.load())+
        " · dano calculado "+std::to_string(pvpCalculated.load())+
        " · HP nativo confirmado "+std::to_string(pvpConfirmedFallback.load())+
        " · eventos produzidos "+std::to_string(pvpProduced.load())+
        " · produção rejeitada "+std::to_string(pvpProducerRejected.load())+
        " · recuperados "+std::to_string(pvpRecovery.load())+
        " · recuperação local online "+std::to_string(pvpLocalRecovery.load())+
        " · sem HP "+std::to_string(pvpNoHp.load())+
        " (recebido "+std::to_string(pvpIncomingNoHp.load())+" / causado "+std::to_string(pvpOutgoingNoHp.load())+")"+
        " · autorização em cadeia "+std::to_string(pvpScopedAdmission.load())+
        " · autorização par nativo "+std::to_string(pvpPairAdmission.load())+
        "\nProcess bridge · BL candidates "+std::to_string(processDirectCandidates.load())+
        " · B candidates "+std::to_string(processTailCandidates.load())+
        " · tail hooks "+std::to_string(processTailSites.load())+
        "\nNative incoming pair · apply hook "+std::string(pairProcessApplyHook.load()?"ON":"OFF")+
        " · attempts "+std::to_string(pairAdmissions.load())+" · admitted "+std::to_string(pairAdmitted.load())+
        " · visual apply "+std::to_string(pairApplyVisual.load())+
        " · marked "+std::to_string(pairMarkerSeen.load())+" · ordinary "+std::to_string(pairMarkerMissing.load())+
        " · native unobserved "+std::to_string(pairNativeUnobserved.load())+
        " · rejects [hooks/binding/payload/id/manager/isolation/hp/local/remote] "+[](){
            std::string counts;for(const auto& value:pairRejects){if(!counts.empty())counts+="/";counts+=std::to_string(value.load());}return counts;
        }()+
        "\nNative pair damage · hook "+std::string(pairContactHook.load()?"ON":"OFF")+
        " · calls "+std::to_string(pairContactCalls.load())+" · validated "+std::to_string(pairContactValidated.load())+
        " · outgoing "+std::to_string(pairContactOutgoing.load())+" · incoming "+std::to_string(pairContactIncoming.load())+
        " · residual receipts "+std::to_string(pairContactResiduals.load())+
        " · unexpected incoming HP "+std::to_string(pairContactIncomingHp.load())+
        " · skipped synthetic recovery "+std::to_string(pairNativeRecoverySkipped.load())+
        "\nMimic guard · verificações liberadas "+std::to_string(guardCounts[size_t(guard::Verdict::Allow)].load())+
        " · identidade "+std::to_string(guardUnbound.load())+
        " · sem ação "+std::to_string(guardCounts[size_t(guard::Verdict::NoAction)].load())+
        " · rede expirada "+std::to_string(guardCounts[size_t(guard::Verdict::NetworkExpired)].load())+
        " · relógio parado "+std::to_string(guardCounts[size_t(guard::Verdict::Stalled)].load())+
        " · aguardando evidência "+std::to_string(guardCounts[size_t(guard::Verdict::AwaitingEvidence)].load())+
        " · track incompatível "+std::to_string(guardCounts[size_t(guard::Verdict::TrackMismatch)].load())+
        " · replay "+std::to_string(guardCounts[size_t(guard::Verdict::Replay)].load())+
        "\nPvP rede · fila "+std::to_string(pvpQueued.load())+" · aplicados "+std::to_string(pvpApplied.load())+
        " · descartados "+std::to_string(pvpDiscarded.load())+" · duplicados "+std::to_string(pvpDuplicates.load())+
        "\nÚltimo dano · "+std::to_string(lastDamage.load())+" · bits "+std::to_string(lastDamageBits.load())+
        " · HP "+std::to_string(lastBefore.load())+" → "+std::to_string(lastAfter.load())+
        " · modo "+std::to_string(lastMode.load())+
        " · flags HP "+std::to_string(lastProtect.load())+" · proteção "+std::to_string(lastTargetFlags.load())+
        " · proteção global "+std::to_string(lastWorldProtect.load())+
        " · classe "+std::to_string(lastTargetClass.load())+
        " · classes não elegíveis "+std::to_string(otherTargets.load())+
        " · identidade recusada "+std::to_string(identityRejected.load());
}
}
