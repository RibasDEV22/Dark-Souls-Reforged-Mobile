package com.dsrnative.app;

/** Simulation pause policy; input capture and Android lifecycle pause are separate. */
final class MenuPausePolicy {
    private MenuPausePolicy() {}
    static boolean sessionActive(boolean inRoom,int nativeStage) {
        return inRoom||nativeStage==3||nativeStage==4;
    }
    static boolean live(boolean menu,boolean updater,boolean multiplayerTab,
                        boolean session,boolean admission,boolean experimental) {
        return experimental&&menu&&!updater&&hold(menu,updater,multiplayerTab,session,admission);
    }
    static boolean hold(boolean menu,boolean updater,boolean multiplayerTab,
                        boolean session,boolean admission) {
        return !session&&!admission&&(updater||(menu&&!multiplayerTab));
    }
}
