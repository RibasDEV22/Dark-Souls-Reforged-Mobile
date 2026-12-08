package com.dsrnative.app;

final class RoomAdmissionPolicy {
    private RoomAdmissionPolicy(){}
    // Stage 1 captures the origin, stage 2 is safe for gameplay. Both may
    // belong to a server-admitted room; return/reload states cannot.
    static boolean acceptGuestStage(int stage){return stage==1||stage==2;}
}
