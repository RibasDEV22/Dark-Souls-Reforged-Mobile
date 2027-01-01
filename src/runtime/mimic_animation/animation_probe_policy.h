#pragma once
#include <cstdint>

namespace dsr::player_mimic::animation::probe_policy {

enum class HandleBinding : uint8_t {
    Unknown, Unbound, Empty, InvalidSlot, NoRequest, RequestMismatch,
    Pending, Active, MissingTrack
};

constexpr HandleBinding ClassifyHandleBinding(bool controllerBound,uint64_t handle,
                                               int requestId,bool pending,bool trackActive){
    if(!controllerBound)return HandleBinding::Unbound;
    if(handle==0)return HandleBinding::Empty;
    const uint32_t slot=uint32_t(handle>>32);
    if(slot>28)return HandleBinding::InvalidSlot;
    const int32_t id=int32_t(uint32_t(handle));
    if(id<0)return HandleBinding::Empty;
    if(requestId<0)return HandleBinding::NoRequest;
    if(requestId!=id)return HandleBinding::RequestMismatch;
    if(trackActive)return HandleBinding::Active;
    if(pending)return HandleBinding::Pending;
    return HandleBinding::MissingTrack;
}

constexpr const char* HandleBindingName(HandleBinding state){
    switch(state){
        case HandleBinding::Unknown:return "unknown";
        case HandleBinding::Unbound:return "unbound";
        case HandleBinding::Empty:return "empty";
        case HandleBinding::InvalidSlot:return "invalid-slot";
        case HandleBinding::NoRequest:return "no-request";
        case HandleBinding::RequestMismatch:return "request-mismatch";
        case HandleBinding::Pending:return "pending";
        case HandleBinding::Active:return "active";
        case HandleBinding::MissingTrack:return "missing-track";
    }
    return "unknown";
}

enum class TrackClockStatus : uint8_t { Unknown, Advancing, Stalled, Rewound };

struct TrackClockSample {
    int id=-1,token=-1,slot=-1,state=-1;
    int timeMs=-1,durationMs=-1;
    bool loop=false;
};

struct TrackClockObservation {
    TrackClockStatus status=TrackClockStatus::Unknown;
    int deltaMs=-1,windowMs=-1;
};

// Diagnostic only: compare the same resolved native track across bounded
// wall-clock samples. A loop wrap is accepted only at the actual duration edge.
constexpr TrackClockObservation ObserveTrackClock(const TrackClockSample& previous,
                                                   const TrackClockSample& current,
                                                   int elapsedMs){
    const bool validWindow=elapsedMs>=16&&elapsedMs<=1000;
    if(!validWindow)return {};
    if(previous.id<0||previous.token<0||previous.slot<0||
       current.id<0||current.token<0||current.slot<0||
       previous.id!=current.id||previous.token!=current.token||
       previous.slot!=current.slot||previous.loop!=current.loop||
       previous.state<1||previous.state>=3||current.state<1||current.state>=3||
       previous.timeMs<0||current.timeMs<0||
       previous.durationMs<=0||current.durationMs<=0||
       previous.durationMs>current.durationMs+5||
       current.durationMs>previous.durationMs+5||
       previous.timeMs>previous.durationMs+250||
       current.timeMs>current.durationMs+250)
        return {TrackClockStatus::Unknown,-1,elapsedMs};

    int delta=current.timeMs-previous.timeMs;
    if(delta<0){
        const int duration=current.durationMs;
        const bool wrapped=current.loop&&
            previous.timeMs>=duration*3/4&&current.timeMs<=duration/4;
        if(!wrapped)return {TrackClockStatus::Rewound,delta,elapsedMs};
        delta=duration-previous.timeMs+current.timeMs;
        if(delta<0)return {TrackClockStatus::Rewound,-1,elapsedMs};
    }
    return {delta<=1?TrackClockStatus::Stalled:TrackClockStatus::Advancing,
            delta,elapsedMs};
}

constexpr const char* TrackClockStatusName(TrackClockStatus state){
    switch(state){
        case TrackClockStatus::Unknown:return "unknown";
        case TrackClockStatus::Advancing:return "advancing";
        case TrackClockStatus::Stalled:return "stalled";
        case TrackClockStatus::Rewound:return "rewound";
    }
    return "unknown";
}

// Selection ownership is deliberately separate from graph execution:
// passive presentation yields request selection to the native engine, while
// a live ordinary lease assigns selection to the network writer.
enum class SelectionOwner : uint8_t {
    Unavailable, NativePassive, NetworkWriter, NativeController
};

constexpr SelectionOwner ClassifySelectionOwner(bool graphValid,bool passive,
                                                  bool ordinaryLeaseHeld,bool leaseValid){
    if(!graphValid)return SelectionOwner::Unavailable;
    if(passive)return SelectionOwner::NativePassive;
    if(ordinaryLeaseHeld&&leaseValid)return SelectionOwner::NetworkWriter;
    return SelectionOwner::NativeController;
}

constexpr const char* SelectionOwnerName(SelectionOwner owner){
    switch(owner){
        case SelectionOwner::Unavailable:return "unavailable";
        case SelectionOwner::NativePassive:return "native-passive";
        case SelectionOwner::NetworkWriter:return "network-writer";
        case SelectionOwner::NativeController:return "native-controller";
    }
    return "unknown";
}

// Read-only diagnosis of the last verified boundary. "consumer-advanced"
// means the slot consumer returned; it is not proof of skeleton application.
enum class PosePipelineStatus : uint8_t {
    Unavailable, ConsumerIdle, ControllerUnbound, TimelineUnknown,
    TimelineStalled, TimelineRewound, ConsumerAndTimelineAdvancing
};

constexpr PosePipelineStatus ClassifyPosePipeline(bool graphValid,bool consumerAdvanced,
                                                    bool controllerBound,TrackClockStatus clock){
    if(!graphValid)return PosePipelineStatus::Unavailable;
    if(!consumerAdvanced)return PosePipelineStatus::ConsumerIdle;
    if(!controllerBound)return PosePipelineStatus::ControllerUnbound;
    switch(clock){
        case TrackClockStatus::Advancing:return PosePipelineStatus::ConsumerAndTimelineAdvancing;
        case TrackClockStatus::Stalled:return PosePipelineStatus::TimelineStalled;
        case TrackClockStatus::Rewound:return PosePipelineStatus::TimelineRewound;
        case TrackClockStatus::Unknown:return PosePipelineStatus::TimelineUnknown;
    }
    return PosePipelineStatus::TimelineUnknown;
}

constexpr const char* PosePipelineStatusName(PosePipelineStatus status){
    switch(status){
        case PosePipelineStatus::Unavailable:return "unavailable";
        case PosePipelineStatus::ConsumerIdle:return "consumer-idle";
        case PosePipelineStatus::ControllerUnbound:return "controller-unbound";
        case PosePipelineStatus::TimelineUnknown:return "timeline-unknown";
        case PosePipelineStatus::TimelineStalled:return "timeline-stalled";
        case PosePipelineStatus::TimelineRewound:return "timeline-rewound";
        case PosePipelineStatus::ConsumerAndTimelineAdvancing:return "consumer+timeline-advancing";
    }
    return "unknown";
}

} // namespace dsr::player_mimic::animation::probe_policy
