package com.dsrnative.app;
public final class RoomAdmissionPolicyTest {
    public static void main(String[] args){
        for(int stage=-1;stage<=6;stage++){
            boolean expected=stage==1||stage==2;
            if(RoomAdmissionPolicy.acceptGuestStage(stage)!=expected)
                throw new AssertionError("admission stage "+stage);
        }
    }
}
