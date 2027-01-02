#pragma once
#include "runtime/mimic_animation/critical_actions.h"
#include <array>
namespace dsr::player_mimic::animation::pair_clip {
struct ClipPlan {
    int initiator=-1,recipient=-1;
    constexpr bool Valid()const{
        return initiator>=0&&initiator<=0xffffff&&recipient>=0&&recipient<=0xffffff;
    }
};
// 318a28: state 3 uses the resolved initiator base + 2, state 4
// uses ThrowParam recipient base + 3. Escape has a different resolver;
// it is not a missing-entry playback candidate.
constexpr ClipPlan PhasePlan(ClipPlan base,int phase){
    if(!base.Valid()||phase<0||phase>1)return {};
    if(phase==0)return base;
    if(base.initiator>0xffffff-2||base.recipient>0xffffff-3)return {};
    return {base.initiator+2,base.recipient+3};
}
constexpr bool SpecialSlot(int slot){return slot==12||slot==28;}
constexpr bool EntryFromInitiator(PairEvidence pair){
    return pair.Valid()&&pair.Local()==1&&pair.Remote()==2;
}
// Native 316b80 transitions reciprocal 1/2 to 3/4 without ending the
// interaction. 5/6 is escape and must never start a missing entry.
constexpr bool ActiveInitiatorState(unsigned state){return state==1||state==3;}
constexpr bool ActiveFromInitiator(PairEvidence pair){
    return pair.Valid()&&ActiveInitiatorState(pair.Local());
}
constexpr bool ActiveFromRecipient(PairEvidence pair){
    return ActiveFromInitiator({pair.param,int32_t(pair.Remote()|(pair.Local()<<8))});
}
// The native initiator resolver can change the weapon category and add
// 1000 for the alternate grip; neither rule identifies a pair alone.
constexpr bool InitiatorVariant(int source,int base){
    if(source<0||source>0xffffff||base<0||base>0xffffff)return false;
    return source%10000==base%10000||
           source%10000==(base+1000)%10000;
}
// A state transition can be observed before the new timeline resolves.
// Prefer the continuation only when its actual clip is present.
constexpr bool PhaseAllowed(unsigned state,int phase){
    return state>=1&&state<=4&&(phase==0||(phase==1&&state>=3));
}
constexpr bool PhaseMatches(ClipPlan base,unsigned state,int phase,int id){
    const auto p=PhasePlan(base,phase);
    if(!p.Valid()||!PhaseAllowed(state,phase))return false;
    return (state&1u)?InitiatorVariant(id,p.initiator):id==p.recipient;
}
constexpr int ActualPhase(ClipPlan base,unsigned state,int id){
    return PhaseMatches(base,state,1,id)?1:PhaseMatches(base,state,0,id)?0:-1;
}
constexpr bool SourceFrame(ClipPlan plan,int id,int slot,int elapsed,int duration,int state,int token){
    return plan.Valid()&&SpecialSlot(slot)&&InitiatorVariant(id,plan.initiator)&&
           token>0&&elapsed>=0&&elapsed<=900&&duration>0&&duration<=120000&&
           elapsed<=duration-100&&(state==2||state==4);
}
constexpr bool Corroborates(ClipPlan plan,PairEvidence pair,int reaction,int slot){
    return plan.Valid()&&ActiveFromInitiator(pair)&&reaction==plan.recipient&&
           SpecialSlot(slot);
}
// A pair-only entry receipt can precede or lack the replica recipient track.
// The caller still requires a fresh initiator timeline and consumes a
// registered local contact or independently applied, correlated PvP damage.
constexpr bool EntryEvidence(ClipPlan plan,PairEvidence pair,int reaction,int slot,bool freshReaction){
    return plan.Valid()&&ActiveFromInitiator(pair)&&
        (reaction<0||(freshReaction&&Corroborates(plan,pair,reaction,slot)));
}
constexpr bool Fresh(int64_t age,int64_t limit){return age>=0&&age<=limit;}
// The fallback must be a newly applied hit carrying an exact special-slot
// reaction, not a recent native pair that already played or escaped.
constexpr bool ReactionOnlyWindow(int64_t now,int64_t captured,int64_t lastEvidence,int64_t lastNative){
    return captured>=0&&Fresh(now-captured,900)&&
        (lastEvidence<0||(now-lastEvidence>1500&&captured-lastEvidence>1000))&&
        (lastNative<0||(now-lastNative>1500&&captured-lastNative>1000));
}
// Both the receipt and source clock are mapped into the receiving
// device's monotonic time. Bound their relative event age without assuming
// synchronized clocks or exact arrival order.
constexpr bool ReactionFitsSource(int64_t captured,int64_t sampled,int elapsed){
    if(captured<0||sampled<0||elapsed<0||elapsed>900)return false;
    const auto relative=captured-sampled+elapsed;
    return relative>=-250&&relative<=1000;
}
constexpr bool SameVisualSource(int id,int token,int replicaToken,int oldId,int oldToken,int oldReplicaToken){
    return id>=0&&id==oldId&&((token>=0&&token==oldToken)||(replicaToken>=0&&replicaToken==oldReplicaToken));
}
// Separate critical observation and confirmed damage may arrive in either
// order. Require tightly correlated sender sequence and capture time.
constexpr bool DetachedReactionCorrelates(int damageSequence,int reactionSequence,int64_t damageAt,int64_t reactionAt){
    const int64_t order=int64_t(reactionSequence)-damageSequence;
    const int64_t delta=reactionAt-damageAt;
    return damageSequence>0&&reactionSequence>0&&damageAt>=0&&reactionAt>=0&&
           order!=0&&order>=-2&&order<=2&&delta>=-150&&delta<=350;
}
// Damage receipts and pair observations are separate streams of events in
// the same per-sender sequence; only consume a fresh, actually applied
// damage witness close to this occurrence. An explicit mismatching
// reaction cannot authorize the planned recipient clip.
constexpr bool PairDamageCorroborates(int occurrence,int sequence,int64_t entryAt,int64_t damageAt,
                                     int64_t now,int reaction,int recipient,int alternate=-1){
    if(occurrence<=0||sequence<=0||entryAt<0||damageAt<0||recipient<0||
       !Fresh(now-entryAt,1200)||!Fresh(now-damageAt,1200))return false;
    const auto relative=damageAt-entryAt;
    const auto order=int64_t(sequence)-occurrence;
    return relative>=-250&&relative<=950&&order>=-8&&order<=8&&
           (reaction==-1||reaction==recipient||(alternate>=0&&reaction==alternate));
}
// Correlate a single sender-side native interaction. A late entry or
// reaction must never reopen an occurrence after escape, expiration or
// verified native playback. Continuation is still an active interaction.
// Sequence numbers are scoped to
// the current peer generation; no damage is carried by these observations.
struct PairInbox {
    int32_t instance=0, reaction=-1, reactionSlot=-1, reactionSequence=0;
    int64_t entryAt=-1,reactionAt=-1,continuationAt=-1,lastEvidenceAt=-1;
    PairEvidence entry{},continuation{};
    int32_t continuationReaction=-1,continuationReactionSlot=-1,continuationReactionSequence=0;
    int64_t continuationReactionAt=-1;
    bool closed=false,matched=false;
    constexpr int64_t FirstAt()const{
        return entryAt<0?continuationAt:continuationAt<0?entryAt:
            (entryAt<continuationAt?entryAt:continuationAt);
    }
    constexpr int64_t PhaseAt(int phase)const{return phase==0?entryAt:phase==1?continuationAt:-1;}
    constexpr PairEvidence Evidence(int phase)const{
        return phase==0&&EntryFromInitiator(entry)?entry:phase==1?continuation:PairEvidence{};
    }
    constexpr int Reaction(int phase)const{return phase==0?reaction:continuationReaction;}
    constexpr int ReactionSlot(int phase)const{return phase==0?reactionSlot:continuationReactionSlot;}
    constexpr int ReactionSequence(int phase)const{return phase==0?reactionSequence:continuationReactionSequence;}
    constexpr int64_t ReactionAt(int phase)const{return phase==0?reactionAt:continuationReactionAt;}
    constexpr bool PhaseFresh(int phase,int64_t now,int64_t limit=1200)const{
        return !closed&&!matched&&Evidence(phase).Valid()&&PhaseAt(phase)>=0&&
            FirstAt()>=0&&Fresh(now-FirstAt(),3500)&&Fresh(now-PhaseAt(phase),limit)&&
            // Actual continuation playback retires the entry, even when
            // its earlier receipt or snapshot arrives later.
            (phase!=0||continuationReactionSequence==0);
    }
    constexpr bool PhaseEligible(ClipPlan plan,int phase,int64_t now)const{
        return PhaseFresh(phase,now)&&EntryEvidence(plan,Evidence(phase),Reaction(phase),ReactionSlot(phase),
            ReactionAt(phase)>=0&&Fresh(now-ReactionAt(phase),1200));
    }
    constexpr bool Accept(int32_t occurrence,int32_t sequence,PairEvidence evidence,
                          int id,int slot,int64_t captured){
        if(occurrence<=0||sequence<occurrence||captured<0||
           !PairFields(0,id,slot,evidence)||!evidence.Valid()||
           occurrence<instance)return false;
        if(occurrence>instance){*this={};instance=occurrence;}
        if(closed)return false;
        if(entry.Valid()&&entry.param!=evidence.param)return false;
        if(captured>lastEvidenceAt)lastEvidenceAt=captured;
        if(!ActiveFromInitiator(evidence)){
            Close();return true;
        }
        // The entry and continuation can arrive in one JNI batch or out
        // of order. Keep the actual entry when it exists; never renew age.
        if(!entry.Valid()||EntryFromInitiator(evidence))entry=evidence;
        if(EntryFromInitiator(evidence)){
            if(entryAt<0||captured<entryAt)entryAt=captured;
            if(id>=0&&sequence>reactionSequence){
                reaction=id;reactionSlot=slot;reactionSequence=sequence;reactionAt=captured;
            }
        }else{
            continuation=evidence;
            if(continuationAt<0||captured<continuationAt)continuationAt=captured;
            if(id>=0&&sequence>continuationReactionSequence){
                continuationReaction=id;continuationReactionSlot=slot;
                continuationReactionSequence=sequence;continuationReactionAt=captured;
            }
        }
        return true;
    }
    constexpr void Close(){closed=true;entry={};continuation={};}
    // Entry cannot be played after its own phase deadline, but keep a
    // bounded occurrence so a later independently observed continuation
    // can qualify. A closed escape/expired occurrence never reopens.
    constexpr void Expire(int64_t now){
        if(entry.Valid()&&(FirstAt()<0||!Fresh(now-FirstAt(),3500)))Close();
    }
    constexpr bool Match(PairEvidence observed){
        // The receiver may already be in continuation or escape when an
        // entry receipt arrives. Verified reciprocal ownership wins.
        if(matched||!ActiveFromInitiator(entry)||!ActiveFromRecipient(observed)||
           entry.param!=observed.param)return false;
        matched=true;return true;
    }
};
// A paired visual can exist without a contact collider on the replicated
// initiator. Only an authenticated, addressed entry AND its independently
// observed recipient clip qualify for the contact-free visual fallback.
// The caller must also validate actual local source playback, graph,
// roles, map, generation and distance; this never authorizes damage.
constexpr bool VisualPhaseProof(const PairInbox& inbox,ClipPlan plan,int phase,int64_t now,
                                int64_t sampled,int elapsed,int64_t lastVisual,
                                float localDistanceSquared,float sampledDistanceSquared){
    const auto at=inbox.PhaseAt(phase),reactionAt=inbox.ReactionAt(phase);
    return inbox.instance>0&&inbox.PhaseFresh(phase,now,900)&&
        inbox.ReactionSequence(phase)>=inbox.instance&&
        Corroborates(plan,inbox.Evidence(phase),inbox.Reaction(phase),inbox.ReactionSlot(phase))&&
        reactionAt>=0&&Fresh(now-reactionAt,650)&&
        reactionAt-at>=-100&&reactionAt-at<=700&&
        Fresh(now-sampled,250)&&elapsed>=0&&elapsed<=650&&
        ReactionFitsSource(at,sampled,elapsed)&&
        (lastVisual<0||now-lastVisual>=1200)&&
        localDistanceSquared>=0.f&&localDistanceSquared<=6.25f&&
        sampledDistanceSquared>=0.f&&sampledDistanceSquared<=6.25f;
}
constexpr bool VisualEntryProof(const PairInbox& inbox,ClipPlan plan,int64_t now,
                                int64_t sampled,int elapsed,int64_t lastVisual,
                                float localDistanceSquared,float sampledDistanceSquared){
    return VisualPhaseProof(inbox,plan,0,now,sampled,elapsed,lastVisual,localDistanceSquared,sampledDistanceSquared);
}
// Local contact must belong to the same recent event, not just the same
// character. The sender time is reconstructed, so allow bounded skew.
constexpr bool ContactFitsEntry(int64_t now,int64_t entry,int64_t contact){
    return entry>=0&&contact>=0&&Fresh(now-entry,1200)&&Fresh(now-contact,1200)&&
        contact-entry>=-400&&contact-entry<=1000;
}
// A replica can legitimately advance between the capture and arrival of
// the latest sample. Keep the existing phase tolerance around that bounded
// interval, without allowing an already completed entry to be replayed.
constexpr bool PhaseCompatible(float remoteTime,int elapsed,int64_t sampleAge){
    if(!(remoteTime>=0.f&&remoteTime<=.90f)||elapsed<0||elapsed>900||!Fresh(sampleAge,300))return false;
    const float base=elapsed/1000.f,end=base+sampleAge/1000.f;
    return remoteTime>=base-.40f&&remoteTime<=end+.40f;
}
// At the verified actor-level paired cleanup call, allow the native
// consumer only a short startup grace. Once playback is observed, the
// existing PlaybackWatch owns precisely that track until release.
inline constexpr int64_t kRecipientStartupMs=180;
constexpr bool RecipientStartupGrace(int64_t age,bool identity,bool sameHandles,bool pending,bool playing,bool conflicting){
    return identity&&sameHandles&&pending&&!playing&&!conflicting&&Fresh(age,kRecipientStartupMs);
}
constexpr bool KeepLiveOneShot(bool pending,bool resolved,int state,bool loop){
    return !loop&&(pending||(resolved&&state>=0&&state<3));
}
// Native movement and visual playback are separate. Allow at most one
// missing-entry repair per continuous verified native interaction.
struct VisualRepair {
    int param=-1;
    int64_t since=-1,last=-1;
    bool attempted=false,submitted=false,observed=false;
    int phase=0;
    constexpr bool ObservePhase(int id,int selected,int64_t now){
        if(selected<0||selected>1)return false;
        if(param!=id||last<0||now<last||now-last>500){
            *this={id,now,now,false,false,false,selected};
        }else if(selected<phase){
            // A stale entry may remain in the other slot for one frame.
            last=now;return false;
        }else if(selected>phase){
            *this={id,now,now,false,false,false,selected};
        }else last=now;
        return true;
    }
    constexpr void Observe(int id,int64_t now){ObservePhase(id,0,now);}
    constexpr bool Ready(int64_t now,float sourceTime,bool pending,bool occupied,bool matching)const{
        return param>=0&&!attempted&&!observed&&Fresh(now-last,120)&&
               now-since>=100&&now-since<=700&&sourceTime>=0.f&&sourceTime<=.70f&&
               !pending&&!occupied&&!matching;
    }
    constexpr bool MarkObserved(){if(observed)return false;observed=true;return true;}
};
// A reaction already presented by the reciprocal pair controller can return
// as a regular pose sample from the victim. Match the actual destination
// clip and occurrence, not the critical-family catalogue or a global cooldown.
struct RecipientEcho {
    int id=-1,slot28=-1,slot12=-1;
    int64_t observedAt=-1,started=-1,remoteStarted=-1;
    std::array<int,2> sourceTokens{-1,-1};
    constexpr bool SameTrack(int a,int b)const{
        return (slot28>=0&&(slot28==a||slot28==b))||
               (slot12>=0&&(slot12==a||slot12==b));
    }
    constexpr void Observe(int clip,int a,int b,int elapsed,int64_t now){
        if(clip<0||clip>0xffffff||(a<0&&b<0)||elapsed<0||elapsed>120000||now<elapsed)return;
        if(id==clip&&SameTrack(a,b)){
            // Two special slots may resolve separately during startup.
            // Do not adopt later unrelated allocations or renew the lease.
            if(Fresh(now-observedAt,kRecipientStartupMs)){
                if(slot28<0)slot28=a;
                if(slot12<0)slot12=b;
            }
            return;
        }
        *this={};id=clip;slot28=a;slot12=b;observedAt=now;started=now-elapsed;
    }
    constexpr bool Owns(int a,int b,int64_t now)const{
        return id>=0&&Fresh(now-observedAt,3500)&&SameTrack(a,b);
    }
    constexpr bool Consume(int layer,int clip,int slot,int token,int elapsed,int duration,
                           int flags,int64_t sampled,int64_t now){
        if(layer<0||layer>1||id<0||clip!=id||!SpecialSlot(slot)||token<0||
           elapsed<0||duration<=0||duration>120000||elapsed>duration||
           flags<0||(flags&1)||sampled<elapsed||!Fresh(now-sampled,300))return false;
        if(sourceTokens[layer]==token)return true;
        if(!Fresh(now-observedAt,6000))return false;
        const auto candidate=sampled-elapsed;
        // Clocks are receiver-relative; permit bounded transport/dispatch
        // skew for the first evidence, then correlate mirrored source
        // tokens to that same start instead of suppressing a later attack.
        if(remoteStarted<0){
            if(candidate<started-400||candidate>started+1500)return false;
            remoteStarted=candidate;
        }else if(candidate<remoteStarted-250||candidate>remoteStarted+250)return false;
        sourceTokens[layer]=token;return true;
    }
};
// Remove only the echoed timed one-shot from ordinary arbitration and
// report its source token to the existing per-layer replay watermark.
// Leave unrelated actions, new occurrences and persistent poses intact.
template<class Snapshot,class Retire>
constexpr unsigned FilterRecipientEchoes(std::array<RecipientEcho,2>& echoes,Snapshot& state,
                                          int64_t sampled,int64_t now,Retire retire){
    unsigned count=0;
    for(int layer=0;layer<2;++layer){
        const int iw=layer==0?108:111,base=layer==0?113:118;
        const int id=state[iw],slot=state[iw+1],token=state[base+4];
        for(auto& echo:echoes){
            if(!echo.Consume(layer,id,slot,token,state[base],state[base+1],
                             state[base+3],sampled,now))continue;
            retire(layer,id,token);
            for(int special:{12,28})if(state[8+special]==id)state[8+special]=-1;
            state[iw]=state[iw+1]=-1;
            for(int j=0;j<5;++j)state[base+j]=-1;
            ++count;break;
        }
    }
    return count;
}
enum class WatchResult { Waiting, Started, Playing, Finished, Failed };
// Accepted commands are not proof of playback. Require actual instance
// tokens and a recent observation; never extend a repeated action's cap.
struct PlaybackWatch {
    int localToken=-1,remoteToken=-1;
    int64_t start=-1,last=-1;
    bool confirmed=false;
    int mirroredToken=-1;
    bool mirrorLatched=false;
    constexpr bool Busy(int64_t now)const{return start>=0&&Fresh(now-start,3500);}
    constexpr bool Holds(int64_t now)const{return confirmed&&Busy(now)&&Fresh(now-last,120);}
    constexpr bool Owns(int64_t now)const{
        return Holds(now)||(!confirmed&&Busy(now)&&Fresh(now-start,300));
    }
    constexpr void Begin(int token,int64_t now){if(token<0||now<0){*this={};return;}*this={-1,token,now,-1,false};}
    constexpr WatchResult Update(int local,int remote,int64_t now){
        if(!Busy(now)||(last>=0&&now<last)||remote<0||remote!=remoteToken){*this={};return WatchResult::Failed;}
        if(!confirmed){
            if(!Fresh(now-start,300)){*this={};return WatchResult::Failed;}
            if(local<0)return WatchResult::Waiting;
            localToken=local;confirmed=true;last=now;return WatchResult::Started;
        }
        if(local!=localToken){*this={};return WatchResult::Finished;}
        last=now;return WatchResult::Playing;
    }
    // The engine can resolve both recipient slots as distinct allocations.
    // Corroborate the second only while the first is live during startup;
    // never adopt a later arbitrary token or renew the original deadline.
    constexpr WatchResult UpdateMirrored(int slot28,int slot12,int remote,int64_t now){
        if(!confirmed){
            const int selected=slot28>=0?slot28:slot12;
            const auto result=Update(selected,remote,now);
            if(result==WatchResult::Started&&slot28>=0&&slot12>=0&&slot28!=slot12){
                mirroredToken=slot12;mirrorLatched=true;
            }
            return result;
        }
        if(localToken==slot28||localToken==slot12){
            const int other=localToken==slot28?slot12:slot28;
            if(!mirrorLatched&&other>=0&&other!=localToken&&Fresh(now-start,kRecipientStartupMs)){
                mirroredToken=other;mirrorLatched=true;
            }
            return Update(localToken,remote,now);
        }
        if(mirroredToken>=0&&(mirroredToken==slot28||mirroredToken==slot12)){
            localToken=mirroredToken;mirroredToken=-1;mirrorLatched=true;
            return Update(localToken,remote,now);
        }
        return Update(-1,remote,now);
    }
};
// A matching actor handle may be published before both asynchronous
// component requests resolve. An inactive foreign slot isn't a conflict;
// a pending or live foreign request still immediately releases ownership.
constexpr bool ForeignRecipientSlot(bool matches,bool pending,bool active){
    return !matches&&(pending||active);
}
// The existing watch also governs the actor-update cleanup guard. It is
// independent of actor class: callers must validate identity, ownership,
// controller and exact tracks before supplying these observations.
// No lease can be renewed by replaying a request or by changing its token.
enum class PlaybackProtection { Release, Pending, Active };
constexpr PlaybackProtection ProtectOwnedPlayback(PlaybackWatch& watch,int64_t now,
                                                  int slot28,int slot12,int source,
                                                  bool pending,bool conflicting){
    if(conflicting||!watch.Busy(now)||source<0||source!=watch.remoteToken)
        return PlaybackProtection::Release;
    if(slot28<0&&slot12<0){
        return !watch.confirmed&&RecipientStartupGrace(now-watch.start,true,true,pending,false,false)
            ?PlaybackProtection::Pending:PlaybackProtection::Release;
    }
    const auto result=watch.UpdateMirrored(slot28,slot12,source,now);
    return result==WatchResult::Started||result==WatchResult::Playing
        ?PlaybackProtection::Active:PlaybackProtection::Release;
}
constexpr bool PairCaptureCandidate(ClipPlan plan,unsigned state,int request,int resolved,
                                    int slot,bool loop,bool pending,int trackState,float time,float duration){
    if(!plan.Valid()||!SpecialSlot(slot)||loop||pending||trackState<1||trackState>=3||
       !(duration>0.f&&duration<=120.f&&time>=0.f&&time<duration-.035f))return false;
    const auto phase=ActualPhase(plan,state,resolved);
    return phase>=0&&PhaseMatches(plan,state,phase,request);
}
}
