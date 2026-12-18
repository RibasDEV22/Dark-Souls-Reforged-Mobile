#pragma once
#include <cstdint>
namespace dsr::player_mimic::hybrid_animation {
// Shared playback policy: the network ledger owns action instances, not clip
// IDs. A distinct accepted action must never adopt the preceding instance.
constexpr bool ReuseNativeRequest(bool loop,bool newAction){return loop||!newAction;}
constexpr bool CanAdoptAction(bool previouslyConsumed,bool sameLayerId){
    return !previouslyConsumed||!sameLayerId;
}
// Single bounded opportunity for the already-running native controller to
// request the exact confirmed source loop. Failure returns to manual fallback;
// the same desired ID cannot continuously re-arm the opportunity.
struct NativeLoopWindow {
    int id=-1;
    int64_t until=0;
    constexpr void Cancel(){id=-1;until=0;}
    constexpr void Finish(){until=0;}
    constexpr bool Wait(int desired,int64_t now){
        if(desired<0||desired>0xffffff||now<0||now>=((int64_t(1)<<39)-45)){Cancel();return false;}
        if(id!=desired){id=desired;until=now+45;}
        return until>now;
    }
};
constexpr uint64_t LoopGrant(int id,int64_t until){
    return id>=0&&id<=0xffffff&&until>0&&uint64_t(until)<(uint64_t(1)<<39)?
        (uint64_t(until)<<25)|uint64_t(id+1):0;
}
constexpr bool GrantMatches(uint64_t grant,int id,int flag,int64_t now){
    return grant&&id>=0&&id<=0xffffff&&flag==1&&now>=0&&
        (grant&0x1ffffffu)==uint64_t(id+1)&&uint64_t(now)<(grant>>25);
}
// Never replace an unresolved or running one-shot, and never re-issue an
// identical pending or live loop. Only an observed terminal/continuous slot
// or an empty slot can admit the controller's next matching loop.
constexpr bool NativeLoopMayReplace(bool claimed,bool pending,bool empty,bool known,bool loop,bool ended){
    return !claimed&&!pending&&(empty||(known&&(loop||ended)));
}
// A clear rewind to the beginning of a one-shot is evidence of a new
// instance even when the native allocation key is recycled. Require a
// discontinuity larger than normal clock jitter. Never apply to loops.
constexpr bool ActionRestart(bool active,bool ended,bool newAllocation,bool leftAction,
                             float previous,float current){
    return active&&current>=0.f&&current<=.20f&&
        ((previous-current>=.05f&&(ended||newAllocation||leftAction))||
         previous-current>=.15f);
}
// A finished upper one-shot must not prevent restoring a confirmed paired
// continuous pose until its old wall-clock deadline.
constexpr bool UpperActionBlocksPair(bool tracked,bool requestMatches,bool pending,
                                     bool resolved,bool finished,bool repeating,bool beforeDeadline){
    // Pending requests can refer to a newer native instance: preserve them
    // during their bounded lease, even when the previous track has ended.
    if(!tracked||!requestMatches)return false;
    if(pending)return beforeDeadline;
    if(!resolved)return beforeDeadline;
    return !finished&&(!repeating||beforeDeadline);
}
constexpr bool UpperAvailableForPair(bool independent,bool splitAction,bool sourcePair,
                                     bool continuous,bool upperObsolete){
    return continuous&&!independent&&!splitAction&&(sourcePair||upperObsolete);
}
// Native blend must never lose the last base pose. A completed lower
// handle is replaced by the normal body writer; a retired upper/auxiliary
// pose may be stopped only when a different base track is actually live.
constexpr bool CanReleasePose(bool boundLower,bool boundUpper,bool upperOwned,
                              bool replacementLive,bool oldPartnerActive){
    return !boundLower&&!(boundUpper&&upperOwned)&&replacementLive&&!oldPartnerActive;
}
}
