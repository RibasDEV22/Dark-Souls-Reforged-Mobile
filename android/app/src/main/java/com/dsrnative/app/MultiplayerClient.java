package com.dsrnative.app;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;
import org.webrtc.PeerConnection;

import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.ThreadLocalRandom;
import java.util.concurrent.TimeUnit;

import okhttp3.OkHttpClient;
import okhttp3.Request;
import okhttp3.Response;
import okhttp3.WebSocket;
import okhttp3.WebSocketListener;

/** Activity-scoped lobby client. Socket and peer events enter its state machine on the main looper. */
final class MultiplayerClient implements MultiplayerPeers.Events {
    enum Status { OFFLINE, CONNECTING, ONLINE, RECONNECTING, INCOMPATIBLE }

    static final class Room {
        final String id, name, difficulty, country, transport, lanAddress, server;
        final String relayRegions, build;
        boolean compatible(){return BuildConfig.VERSION_NAME.equals(build);}
        final int ping;
        final int count, limit;
        final boolean allowInvasion, invasionOpen, worldInvasion;
        final int worldLevel;

        Room(JSONObject value) throws JSONException {
            id = value.getString("id");
            name = value.getString("name");
            build = value.isNull("build") ? "" : value.optString("build", "");
            difficulty = value.getString("difficulty");
            country = value.optString("country", "");
            transport = value.optString("transport", "auto");
            lanAddress=value.optString("lanAddress","");
            server=RelayDirectory.regionLabel(value.optString("server", "Virginia-Server"));
            JSONArray regions=value.optJSONArray("relayRegions");StringBuilder names=new StringBuilder();
            if(regions!=null)for(int i=0;i<regions.length()&&i<6;i++){String n=regions.optString(i);if(!n.isEmpty()){if(names.length()>0)names.append(", ");names.append(RelayDirectory.regionLabel(n));}}
            relayRegions=names.toString();
            ping = value.optInt("ping", -1);
            count = value.getInt("count");
            limit = value.getInt("limit");
            allowInvasion = value.getBoolean("allowInvasion");
            invasionOpen = value.getBoolean("invasionOpen");
            worldInvasion=value.optBoolean("worldInvasion",false);
            worldLevel=value.optInt("worldLevel",0);
        }
    }

    static final class Member {
        final String id, role, name, link, transport;
        final int level;
        final boolean online;
        final boolean trickleIce, adaptiveRelay, nexusGame, nexusMultiPeer;

        Member(JSONObject value) throws JSONException {
            id = value.getString("id");
            role = value.getString("role");
            link = value.optString("link");
            transport = value.optString("transport", "");
            online = value.getBoolean("online");
            trickleIce=value.optBoolean("trickleIce",false);
            adaptiveRelay=value.optInt("adaptiveRelay",0)==1;
            nexusGame=value.optInt("nexusGame",0)==1;
            nexusMultiPeer=value.optInt("nexusMultiPeer",0)==1;
            JSONObject character = value.getJSONObject("character");
            name = character.getString("name");
            level = character.getInt("level");
        }
    }

    private static final class Link {
        final String generation;
        MultiplayerPeers.State state = MultiplayerPeers.State.CONNECTING;
        String diagnostic="aguardando conexão";
        boolean adaptive, assigned, nexusGame, relayCapable;
        Link(String generation) { this.generation = generation; }
    }

    private static final int VERSION = 1;
    private final Context context;
    private final String installationId;
    private final java.util.Set<String> ownGlobalIds = new java.util.HashSet<>();
    private final GameActivity activity;
    final MultiplayerHistory history;
    final MultiplayerCommunication communication;
    private String restoreKey;
    private final NexusGameControl nexusControl;
    private boolean nexusGameEnabled,nexusMultiPeerEnabled,nexusEpochOverlapEnabled;
    private boolean nexusExclusive(){return BuildConfig.NEXUS_SDK_INCLUDED&&!lanMode;}
    private final Handler main = new Handler(Looper.getMainLooper());
    private final OkHttpClient http = new OkHttpClient.Builder()
            .connectTimeout(12, TimeUnit.SECONDS).pingInterval(20, TimeUnit.SECONDS)
            .retryOnConnectionFailure(false).build();
    private final RelayDirectory relayDirectory=new RelayDirectory(main);
    private final Map<String, Link> links = new HashMap<>();
    private final Map<Integer, String[]> pendingPeerSignals=new HashMap<>();
    private String iceReport="aguardando sessão";
    private static final long HP_TTL=3000;
    static final class Health {
        final int current,maximum; final long at;
        Health(int current,int maximum,long at){this.current=current;this.maximum=maximum;this.at=at;}
        static Health from(long raw){int hp=(int)raw,max=(int)(raw>>>32);return valid(hp,max)?new Health(hp,max,android.os.SystemClock.elapsedRealtime()):null;}
        static boolean valid(int hp,int max){return max>0 && max<=10000000 && hp>=0 && hp<=max;}
    }
    private final Map<String,Health> health=new HashMap<>();
    private String healthRoom;
    private static final int STATE_WORDS=123, STATE_SLOTS=5;
    private static final int STATE_WORDS_WITH_HINTS=STATE_WORDS+4;
    private static final int COMBAT_WORDS=64, STATE_WORDS_WITH_COMBAT=STATE_WORDS_WITH_HINTS+COMBAT_WORDS;
    private static final int ACTION_WORDS=36, ACTION_OFFSET=STATE_WORDS_WITH_COMBAT+2, STATE_EXTENDED=ACTION_OFFSET+ACTION_WORDS;
    private static final long STATE_TTL=1200;
    private final Map<String,PlayerState> playerStates=new HashMap<>();
    private final String[] nativeIds=new String[STATE_SLOTS];
    private final int[] nativeGenerations=new int[STATE_SLOTS];
    // JNI copies this synchronously before returning. Clear all slots on every tick
    // to retain the fresh-array semantics without allocating ~4 KB at 24 Hz.
    private final int[] nativeFrame=new int[STATE_SLOTS*(STATE_WORDS_WITH_COMBAT+3)+3+STATE_SLOTS+1+STATE_SLOTS*ACTION_WORDS];
    private int nextNativeGeneration=1, stateSeq;
    private long stateSent,stateReceived,stateInvalid,bridgeFrames;
    private String stateError="nenhum";
    private String stateRoom;
    private static final java.util.concurrent.atomic.AtomicInteger NEXT_JOIN_SPAWN=new java.util.concurrent.atomic.AtomicInteger(1);
    private String joinSpawnRoom;
    private int joinSpawnToken;
    private boolean gameplayForeground, networkNative;
    private boolean worldInvasionSupported, worldIdentityOptional, worldOfferSent, worldProfilePending;
    private int worldOfferRequest, compatibleWorlds, incompatibleWorlds;
    private long nextWorldCheck;
    private String worldOfferDiagnostic="waiting", worldOfferAck="none";
    private SaveReader.Profile worldProfile;
    private long nextWorldOffer, nextWorldProfile;
    private int worldProfileGeneration;
    boolean worldInvasionSupported(){return worldInvasionSupported&&!lanMode;}
    private void invalidateWorldProfile(){
        ++worldProfileGeneration;worldProfilePending=false;worldProfile=null;
        nextWorldProfile=0;withdrawWorldOffer();
    }
    private void refreshWorldProfile(long now){
        if(worldProfilePending||now<nextWorldProfile)return;
        worldProfilePending=true;nextWorldProfile=now+5000;
        final int generation=worldProfileGeneration;
        SettingsMenu.readActiveMultiplayerProfile(profile->{
            if(closed||generation!=worldProfileGeneration)return;
            worldProfilePending=false;
            if(!canUse(profile)||!validText(profile.characterName,48)){
                worldProfile=null;
                if(!worldIdentityOptional)withdrawWorldOffer();
                return;
            }
            worldProfile=profile;
            nextWorldOffer=0;
        });
    }
    private void withdrawWorldOffer(){
        if(worldOfferSent&&worldInvasionSupported()&&status==Status.ONLINE)
            send("world_availability",json("enabled",false));
        worldOfferSent=false;worldOfferRequest=0;nextWorldOffer=0;worldOfferAck="none";
    }
    private void blockWorldOffer(String reason){
        worldOfferDiagnostic=reason;
        if(worldOfferSent)withdrawWorldOffer();
    }
    private void publishWorldOffer(){
        if(!worldInvasionSupported()){blockWorldOffer("unsupported");return;}
        if(!gameplayForeground||!foreground){blockWorldOffer("background");return;}
        if(room!=null||request!=0||clientReturnArmed||!ready()){
            blockWorldOffer("session or lobby not ready");return;
        }
        if(!SettingsMenu.worldInvasionMayAdvertise()){blockWorldOffer("menu paused");return;}
        long now=android.os.SystemClock.elapsedRealtime();
        if(now<nextWorldCheck)return;
        nextWorldCheck=now+250;
        try{
            int slot=SettingsMenu.nativeObservedCharacterSlot();
            long[] hp=SettingsMenu.nativePlayerHealth();
            Health health=hp!=null&&hp.length==3?Health.from(hp[0]):null;
            if(health==null||health.current<=0){blockWorldOffer("no live health");return;}
            if(clientReturn(-1)!=0){blockWorldOffer("personal world return pending");return;}
            int activity=SettingsMenu.nativeWorldActivity();
            if(activity==1){blockWorldOffer("world transition");return;}
            if(worldProfile!=null&&slot!=worldProfile.slot)invalidateWorldProfile();
            if(slot>=1)refreshWorldProfile(now);
            boolean identified=canUse(worldProfile)&&slot==worldProfile.slot&&validText(worldProfile.characterName,48);
            // Slot detection depends on an unambiguous save checksum change.
            // Before that, advertise only a confirmed loaded native gameplay world,
            // without claiming the name/level of any other saved character.
            if(!identified&&(!worldIdentityOptional||activity!=2)){
                blockWorldOffer(slot<1?"save slot not observed":"profile or native gameplay pending");
                return;
            }
            worldOfferDiagnostic=identified?"ready (verified profile)":"ready (profile pending)";
            if(now<nextWorldOffer)return;
            JSONObject payload=identified?json("enabled",true,"character",identity(worldProfile)):
                json("enabled",true,"profilePending",true);
            worldOfferRequest=send("world_availability",payload);
            worldOfferSent=worldOfferRequest!=0;
            worldOfferAck=worldOfferSent?"awaiting ack":"send failed";
            nextWorldOffer=now+3000;
        }catch(RuntimeException|UnsatisfiedLinkError unavailable){
            blockWorldOffer("native/profile unavailable");nextWorldOffer=now+3000;
        }
    }
    // This is a gameplay gate, not a lobby departure. Keep room, roster and ICE links.
    private String hostGateRoom;
    private boolean hostGameplaySuspended;
    private long hostReadySince=-1, hostInvalidSince=-1, nextHostGateNotice;
    private static final long HOST_READY_STABILITY_MS=750, HOST_GATE_HEARTBEAT_MS=500;
    // This belongs to the lobby admission, not the temporary P2P bridge.
    private boolean clientReturnArmed,clientReturnAdmitted;
    private String requestedGuestRole="";
    private int admissionGeneration;
    private boolean admissionRequestSent;
    private int admissionProgress=-1;
    private boolean guestPreparing(){
        return room!=null&&clientReturnArmed&&clientReturn(-1)!=2;
    }
    String gameplayLinkStatus(){
        if(room==null)return "";
        if(guestPreparing())return admissionStatus();
        boolean connected=false,received=false,sameMap=false;
        long now=android.os.SystemClock.elapsedRealtime();
        PlayerState own=playerStates.get(self);
        for(Member m:members)if(!m.id.equals(self)&&m.online){
            connected|=linkState(m)==MultiplayerPeers.State.CONNECTED;
            PlayerState remote=playerStates.get(m.id);
            if(remote!=null&&now-remote.at<=STATE_TTL){
                received=true;sameMap|=own!=null&&own.data[0]==remote.data[0];
            }
        }
        String result=!connected?Strings.t("mp_sync_transport"):
            own==null||now-own.at>STATE_TTL?Strings.t("mp_sync_local"):
            !received?Strings.t("mp_sync_peer"):Strings.t(sameMap?"mp_sync_same_map":"mp_sync_other_map");
        try{
            String nativeReport=new String(SettingsMenu.nativeNetworkReport(),java.nio.charset.StandardCharsets.UTF_8);
            String[] lines=nativeReport.split("\\n");
            if(own==null||now-own.at>STATE_TTL){
                result+="\n"+localCaptureStatus;
                for(String line:lines)if(line.startsWith("P2P aquisição: ")){
                    result+="\n"+line;break;
                }
            }
            // Put the admission status ahead of potentially lengthy actor reports.
            if(!host())for(String line:lines)if(line.startsWith("Spawn inicial")||
                    line.startsWith("Warp inicial")||line.startsWith("Warp v2"))
                result+="\n"+line;
            for(String line:lines)if(line.startsWith("P2P spawn: ")){
                result+="\n"+line;break;
            }
        }catch(RuntimeException|UnsatisfiedLinkError ignored){}
        return result;
    }
    private String localCaptureStatus="aguardando JNI";
    private String lastGameplayLinkStatus="";
    private long nextGameplayLinkStatus;
    String admissionStatus(){
        if(!clientReturnArmed||clientReturnAdmitted&&!guestPreparing())return "";
        if(room==null)return Strings.t("mp_admission_server");
        return Strings.t("mp_admission_preparing")+" · "+Strings.t(admissionErrorKey(clientReturn(-2)));
    }
    private final UiResearchLab gameplayNotices;
    private String noticeRoom;
    private final java.util.Set<String> announcedMembers = new java.util.HashSet<>();
    private void resetWorldNotices(){noticeRoom=null;announcedMembers.clear();}
    private void announceWorldMembers(int[] own,long now){
        if(gameplayNotices==null||room==null||!validState(own)||own[1]<=0)return;
        if(!room.id.equals(noticeRoom)){resetWorldNotices();noticeRoom=room.id;}
        Member me=member(self);if(me==null)return;
        for(Member m:members){
            if(m.id.equals(self)||!m.online||announcedMembers.contains(m.id)||linkState(m)!=MultiplayerPeers.State.CONNECTED)continue;
            PlayerState remote=playerStates.get(m.id);
            if(remote==null||now-remote.at>STATE_TTL||remote.data[0]!=own[0]||remote.data[1]<=0)continue;
            boolean localInvader="invader".equals(me.role), remoteInvader="invader".equals(m.role);
            String key;int palette,glyph;
            if("host".equals(m.role)){key="mp_notice_world_joined";palette=2;glyph=3;}
            else if(remoteInvader&&!localInvader){key="mp_notice_invader_joined";palette=1;glyph=1;}
            else if(remoteInvader){key="mp_notice_invader_ally";palette=1;glyph=1;}
            else if(localInvader){key="mp_notice_defender_joined";palette=2;glyph=3;}
            else {key="mp_notice_ally_joined";palette=3;glyph=3;}
            announcedMembers.add(m.id);
            gameplayNotices.gameplayNotice(0,Strings.t(key,m.name),palette,glyph);
        }
    }
    private String invasionRound, lastInvasionResultRound;
    // The server settles a round only after all clients advertise the native
    // bridge. Keep the round token alive after the invader's room detaches.
    private static final java.util.concurrent.atomic.AtomicInteger rewardTokens=new java.util.concurrent.atomic.AtomicInteger();
    private String rewardRound,rewardRoom,rewardAction;
    private int rewardToken;
    private boolean rewardSettled;
    private long rewardDeadline;
    private final Runnable rewardPoll=this::pollInvasionReward;
    private int[] nativeReward(int action,int souls,int humanity,int resin){
        try{
            int[] state=SettingsMenu.nativeInvasionReward(action,rewardToken,souls,humanity,resin);
            if(state!=null&&state.length==4)return state;
        }catch(UnsatisfiedLinkError unavailable){}
        return new int[]{-1,0,0,0};
    }
    private void beginRewardRound(){
        if(room==null||invasionRound==null||rewardAction!=null||invasionRound.equals(rewardRound))return;
        rewardRound=invasionRound;rewardRoom=room.id;rewardSettled=false;
        rewardToken=rewardTokens.updateAndGet(n->n==Integer.MAX_VALUE?1:n+1);
        nativeReward(1,0,0,0);
    }
    private boolean invasionRewardReady(){
        beginRewardRound();
        return invasionRound!=null&&invasionRound.equals(rewardRound)&&!rewardSettled&&rewardAction==null&&nativeReward(0,0,0,0)[0]==1;
    }
    private void receiveInvasionReward(JSONObject value){
        String round=value.optString("round"),action=value.optString("action");
        if(rewardRound==null||!rewardRound.equals(round)||!rewardRoom.equals(value.optString("room")))return;
        if("done".equals(action)||"cancel".equals(action)){
            if("cancel".equals(action))nativeReward(4,0,0,0);
            rewardSettled=true;rewardAction=null;main.removeCallbacks(rewardPoll);return;
        }
        if(rewardSettled)return;
        if("wait".equals(action)){
            if(rewardAction==null){rewardAction="wait";rewardDeadline=android.os.SystemClock.elapsedRealtime()+600000;nativeReward(5,0,0,0);}
            main.removeCallbacks(rewardPoll);main.post(rewardPoll);return;
        }
        if("loss".equals(action)){
            if(rewardAction!=null&&!"loss".equals(rewardAction))return;
            if(!"loss".equals(rewardAction))rewardDeadline=android.os.SystemClock.elapsedRealtime()+600000;
            rewardAction="loss";nativeReward(2,0,0,0);
        }else if("grant".equals(action)){
            if(rewardAction!=null&&!"wait".equals(rewardAction)&&!"grant".equals(rewardAction))return;
            int souls=value.optInt("souls",-1),humanity=value.optInt("humanity",-1),resin=value.optInt("resin",-1);
            if(souls<0||souls>999999999||humanity<1||humanity>3||resin<0||resin>1)return;
            if(!"grant".equals(rewardAction))rewardDeadline=android.os.SystemClock.elapsedRealtime()+600000;
            rewardAction="grant";nativeReward(3,souls,humanity,resin);
        }else return;
        main.removeCallbacks(rewardPoll);main.post(rewardPoll);
    }
    private void pollInvasionReward(){
        if(closed||rewardAction==null)return;
        if(android.os.SystemClock.elapsedRealtime()>=rewardDeadline){nativeReward(4,0,0,0);rewardAction=null;rewardSettled=true;return;}
        if("wait".equals(rewardAction)){main.postDelayed(rewardPoll,1000);return;}
        int[] state=nativeReward(0,0,0,0);
        boolean loss="loss".equals(rewardAction),done=state[0]==(loss?4:5);
        if(done||state[0]<0){
            send("invasion_reward_receipt",json("room",rewardRoom,"round",rewardRound,"action",rewardAction,
                "ok",done,"souls",done?state[1]:0,"humanity",done?state[2]:0,"resin",done?state[3]:0));
        }
        main.postDelayed(rewardPoll,500);
    }
    private long nextInvasionHealth;
    private boolean invasionSeenAlive, invasionDead,lastInvasionReturnReady;
    private int lastInvasionHp=-1,invasionMax;
    String invasionResultKey;
    private void setInvasionRound(String round){
        if(java.util.Objects.equals(invasionRound,round))return;
        invasionRound=round;nextInvasionHealth=0;lastInvasionHp=-1;
        invasionSeenAlive=false;invasionDead=false;lastInvasionReturnReady=false;invasionMax=0;
        if(round!=null){invasionResultKey=null;beginRewardRound();}
    }
    private void reportInvasionHealth(int[] own,long now){
        if(invasionRound==null||room==null)return;
        // A lobby roster is not a loaded opponent. Arm health only after
        // receiving valid gameplay frames through the current transport.
        if(!invasionSeenAlive){
            if(!validState(own)||own[1]<=0)return;
            boolean found=false;
            for(Member m:members){
                if(m.id.equals(self)||m.link.isEmpty())continue;
                PlayerState remote=playerStates.get(m.id);
                if(!m.online||linkState(m)!=MultiplayerPeers.State.CONNECTED||remote==null||
                        now-remote.at>STATE_TTL||!validState(remote.data))return;
                found=true;
            }
            if(!found)return;
        }
        if(validState(own)){
            if(own[1]>0&&!invasionDead)invasionSeenAlive=true;
            if(own[1]==0&&invasionSeenAlive&&!invasionDead){
                invasionDead=true;
                // Arm native death presentation before a terminal HP report
                // can cause the server to detach the local invader.
                if(clientReturnAdmitted&&"invader".equals(requestedGuestRole))clientReturn(4);
            }
            invasionMax=own[2];
        }
        if(!invasionSeenAlive||invasionMax<=0)return;
        // Preserve terminal HP across respawn and reconnect, scoped to this round.
        if(!invasionDead&&!validState(own))return;
        int hp=invasionDead?0:own[1];
        boolean returnReady=!invasionDead||!"invader".equals(requestedGuestRole)||clientReturn(-3)==2;
        if(now<nextInvasionHealth&&!(hp==0&&lastInvasionHp!=0)&&returnReady==lastInvasionReturnReady)return;
        if(send("invasion_health",json("room",room.id,"round",invasionRound,"hp",hp,"max",invasionMax,
                "rewardReady",invasionRewardReady(),"returnReady",returnReady))!=0){
            lastInvasionHp=hp;lastInvasionReturnReady=returnReady;nextInvasionHealth=now+750;
        }
    }
    private void receiveInvasionResult(JSONObject value){
        String round=value.optString("round"),result=value.optString("result"),team=value.optString("team");
        if(room==null||!room.id.equals(value.optString("room"))||!round.equals(invasionRound)||
            round.equals(lastInvasionResultRound)||(!"win".equals(result)&&!"loss".equals(result)&&!"draw".equals(result)))return;
        Member me=member(self);
        if(me==null||!(("invader".equals(me.role)?"invaders":"defenders").equals(team)))return;
        lastInvasionResultRound=round;
        syncNexusRoom();
        invasionResultKey="mp_invasion_"+team+"_"+result;
        final String key=invasionResultKey;
        final int palette="win".equals(result)?2:"loss".equals(result)?1:6;
        // Native banners are victory-specific: the losing team retains its defeat notice.
        int ticket=-1;
        if(gameplayForeground&&"win".equals(result)){
            try{ticket=SettingsMenu.nativeVictoryBanner("invaders".equals(team)?5:7);}
            catch(UnsatisfiedLinkError unavailable){ticket=-1;}
        }
        if(ticket>0)awaitVictoryBanner(ticket,key,palette,android.os.SystemClock.elapsedRealtime()+3000);
        else showInvasionFallback(key,palette);
        notifyMenu();
    }
    private void showInvasionFallback(String key,int palette){
        if(closed)return;
        if(gameplayForeground&&gameplayNotices!=null)
            gameplayNotices.gameplayNotice(1,Strings.t(key),palette,2);
        else android.widget.Toast.makeText(context,Strings.t(key),android.widget.Toast.LENGTH_LONG).show();
    }
    private void awaitVictoryBanner(int ticket,String key,int palette,long deadline){
        if(closed)return;
        int status=-1;
        try{status=SettingsMenu.nativeVictoryBanner(-ticket);}
        catch(UnsatisfiedLinkError unavailable){status=-1;}
        if(status==1)return;
        if(status<0||android.os.SystemClock.elapsedRealtime()>=deadline){showInvasionFallback(key,palette);return;}
        main.postDelayed(()->awaitVictoryBanner(ticket,key,palette,deadline),100);
    }
    private static int clientReturn(int action){
        try{return SettingsMenu.nativeClientReturn(action);}
        catch(UnsatisfiedLinkError unavailable){return 0;}
    }
    private void syncMenuSimulation(){
        int stage=room==null?clientReturn(-1):0;
        SettingsMenu.multiplayerSession(MenuPausePolicy.sessionActive(room!=null,stage));
    }
    private void finishClientReturn(){
        ++admissionGeneration;
        admissionRequestSent=false;admissionProgress=-1;
        if(!clientReturnArmed){
            syncMenuSimulation();
            SettingsMenu.roomAdmissionFrames(false);
            return;
        }
        boolean admitted=clientReturnAdmitted;
        clientReturn(admitted?2:0);
        clientReturnArmed=false;clientReturnAdmitted=false;
        syncMenuSimulation();
        SettingsMenu.roomAdmissionFrames(false);
        if(admitted||clientReturn(-1)==5)awaitPersonalReloadNotice(android.os.SystemClock.elapsedRealtime()+90000);
    }
    private void awaitPersonalReloadNotice(long deadline){
        if(closed)return;
        int stage=clientReturn(-1);
        syncMenuSimulation();
        if(stage==5){
            if(activity!=null&&activity.reloadPersonalSave())return;
            if(android.os.SystemClock.elapsedRealtime()<deadline)
                main.postDelayed(()->awaitPersonalReloadNotice(deadline),500);
            else android.widget.Toast.makeText(context,Strings.t("mp_save_restart"),android.widget.Toast.LENGTH_LONG).show();
        }else if((stage==3||stage==4)&&android.os.SystemClock.elapsedRealtime()<deadline){
            main.postDelayed(()->awaitPersonalReloadNotice(deadline),500);
        }
    }
    private static String admissionErrorKey(int reason){
        switch(reason){
            case 1:return "mp_join_map";
            case 2:return "mp_join_checkpoint";
            case 4:return "mp_join_world";
            case 5:return "mp_join_lobby";
            case 6:return "mp_join_build";
            case 7:return "mp_join_frames";
            case 8:return "mp_join_table";
            case 9:return "mp_join_map_read";
            case 10:return "mp_join_rebuild";
            case 11:return "mp_join_actor";
            case 12:return "mp_join_dead";
            case 13:return "mp_join_pose";
            case 14:return "mp_join_world";
            default:return "mp_save_failed";
        }
    }
    // Lobby admission is independent of local world capture. Keep native
    // preparation asynchronous; membership must never wait on a bonfire,
    // transform, or streaming state. Gameplay packets remain gated.
    private void monitorClientPreparation(int generation){
        if(closed||generation!=admissionGeneration||!clientReturnArmed)return;
        int stage=clientReturn(-1);
        int reason=clientReturn(-2);
        int progress=stage==2?0:reason;
        if(progress!=admissionProgress){
            admissionProgress=progress;
            android.util.Log.i("DSRM-Multiplayer","join preparation stage="+stage+" reason="+reason+
                    " admitted="+clientReturnAdmitted);
            notifyMenu();
        }
        if(stage==2)return;
        if(stage!=1){
            SettingsMenu.roomAdmissionFrames(false);
            if(room==null){finishClientReturn();report("join_prepare_failed");}
            else report("join_prepare_failed");
            return;
        }
        main.postDelayed(()->monitorClientPreparation(generation),250);
    }
    private final WorldSync worldSync=new WorldSync();
    private final CombatReceipts combatReceipts=new CombatReceipts();
    private final EnemyHealthSync enemyHealth=new EnemyHealthSync();
    private String pvpRoom,pvpEpoch;
    private long nextPvpPoll;
    private int pvpSent,pvpReceived,pvpFirstSent,pvpRetries;
    // New receipts are eligible on the next state tick. Retransmit each row
    // independently; do not serialize the entire recent native ring at 24 Hz.
    private static final class PvpSendStamp {
        final int seq,map,generation;
        final String victim,dest,link;
        final long at;
        PvpSendStamp(int seq,int map,int generation,String victim,String dest,String link,long at){
            this.seq=seq;this.map=map;this.generation=generation;this.victim=victim;this.dest=dest;this.link=link;this.at=at;
        }
        boolean stillDue(int map,int generation,String victim,String dest,String link,long now,long retry){
            return this.map!=map||this.generation!=generation||!this.victim.equals(victim)||
                !this.dest.equals(dest)||!java.util.Objects.equals(this.link,link)||now<at||now-at>=retry;
        }
    }
    private static final class PvpSendBatch {
        final JSONArray rows=new JSONArray();
        final java.util.ArrayList<PvpSendStamp> stamps=new java.util.ArrayList<>();
    }
    private final Map<Integer,PvpSendStamp> pvpSendStamps=new java.util.LinkedHashMap<>();
    // A direct route can overtake a relayed batch. A bounded sequence
    // window deduplicates retransmissions without losing legitimate earlier
    // receipts merely because a newer one arrived first.
    private static final class PvpWindow {
        int high;long bits;
        boolean seen(int seq){
            if(seq<=0)return true;
            if(seq>high)return false;
            int delta=high-seq;
            return delta>=64||(bits&(1L<<delta))!=0;
        }
        void mark(int seq){
            if(seq>high){int delta=seq-high;bits=delta>=64?1L:(bits<<delta)|1L;high=seq;}
            else if(high-seq<64)bits|=1L<<(high-seq);
        }
    }
    private final Map<String,PvpWindow> pvpSeen=new java.util.LinkedHashMap<>();
    private void enterPvp(){
        if(room.id.equals(pvpRoom))return;
        pvpRoom=room.id;pvpEpoch=java.util.UUID.randomUUID().toString();
        pvpSeen.clear();pvpSendStamps.clear();nextPvpPoll=0;pvpSent=pvpReceived=pvpFirstSent=pvpRetries=0;
    }
    private boolean pvpOpponents(Member a,Member b){
        if(a==null||b==null||!a.online||!b.online||a.id.equals(b.id))return false;
        return ("invader".equals(a.role)&&("host".equals(b.role)||"ally".equals(b.role)))||
               ("invader".equals(b.role)&&("host".equals(a.role)||"ally".equals(a.role)));
    }
    private boolean pvpMap(String id,int map,long now){
        PlayerState s=playerStates.get(id);
        return s!=null&&now-s.at<=STATE_TTL&&validState(s.data)&&s.data[0]==map&&s.data[1]>0;
    }
    private void sendPvp(Map<String,String> targets,int map,long now)throws JSONException{
        enterPvp();
        if(now<nextPvpPoll)return;
        // The 24 Hz state tick already provides a low-latency wakeup.
        // Only new rows (or rows whose individual retry deadline elapsed)
        // are serialized; the old 150 ms gate delayed even first delivery.
        // At 24 Hz a 50 ms gate accidentally skipped every other tick.
        // Keep the per-receipt retry budget, but expose new evidence promptly.
        nextPvpPoll=now+40;
        int[] raw=SettingsMenu.nativePvpAlignmentReceipts();
        if(raw==null||raw.length==0||raw.length%23!=0||raw.length>1472)return;
        Map<String,PvpSendBatch> batches=new HashMap<>();
        String relay=null;
        if(!host())for(Member m:members)if("host".equals(m.role)&&targets.containsKey(m.id)){relay=m.id;break;}
        for(int i=0;i<raw.length;i+=23){
            int slot=raw[i+2],gen=raw[i+3],damage=raw[i+4],after=raw[i+5],age=raw[i+6];
            int reaction=raw[i+7],reactionSlot=raw[i+8],pairParam=raw[i+9],pairStates=raw[i+10],pairInstance=raw[i+11];
            int impact=raw[i+12],stabilityBefore=raw[i+13],stabilityAfter=raw[i+14],reactionToken=raw[i+15];
            int presentationStages=raw[i+16],alignmentFrame=raw[i+22];
            if(raw[i]<=0||raw[i+1]!=map||slot<0||slot>=STATE_SLOTS||nativeIds[slot]==null||
               nativeGenerations[slot]!=gen||damage<0||damage>10000000||after!=0||age<0||age>1500||
               impact<0||impact>10000000||!validPvpStability(stabilityBefore,stabilityAfter)||
               reactionToken<-1||presentationStages<0||presentationStages>7||
               alignmentFrame<0||alignmentFrame>60||
               (alignmentFrame>0&&(pairParam<0||damage!=0||raw[i+17]!=1||
                   ((pairStates&255)!=1&&(pairStates&255)!=3)||
                   (((pairStates>>>8)&255)!=2&&((pairStates>>>8)&255)!=4)))||
               (reactionToken>=0&&reaction<0)||
               !validPvpEvidence(damage,reaction,reactionSlot,pairParam,pairStates,impact)||
               (pairParam>=0?(age>1500||pairInstance<=0||pairInstance>raw[i]):pairInstance!=0))continue;
            String victim=nativeIds[slot];
            if(!pvpOpponents(member(self),member(victim))||!pvpMap(victim,map,now))continue;
            // Prefer the authenticated opponent link when available; relay
            // through the authenticated host only when the direct link is absent.
            String dest=targets.containsKey(victim)?victim:host()?null:relay;
            if(dest==null||!targets.containsKey(dest))continue;
            final String link=targets.get(dest);
            if(link==null)continue;
            final PvpSendStamp previous=pvpSendStamps.get(raw[i]);
            // A young pair entry/reaction may need one earlier retry; later
            // retransmissions and ordinary damage keep the previous cadence.
            final long retry=pairParam>=0&&age<=350?100:150;
            if(previous!=null&&!previous.stillDue(map,gen,victim,dest,link,now,retry))continue;
            PvpSendBatch batch=batches.computeIfAbsent(dest,k->new PvpSendBatch());
            if(batch.rows.length()>=32)continue;
            batch.rows.put(json("seq",raw[i],"victim",victim,"damage",damage,"impact",impact,
                          "stabilityBefore",stabilityBefore,"stabilityAfter",stabilityAfter,"age",age,
                          "reaction",reaction,"reactionSlot",reactionSlot,"reactionToken",reactionToken,
                          "presentationStages",presentationStages,
                          "pairParam",pairParam,"pairStates",pairStates,"pairInstance",pairInstance,
                    "poseValid",raw[i+17],"poseX",raw[i+18],"poseY",raw[i+19],"poseZ",raw[i+20],
                     "poseYaw",raw[i+21],"alignmentFrame",alignmentFrame));
            batch.stamps.add(new PvpSendStamp(raw[i],map,gen,victim,dest,link,now));
        }
        for(Map.Entry<String,PvpSendBatch> e:batches.entrySet()){
            PvpSendBatch batch=e.getValue();
            JSONObject msg=json("pvpv",2,"room",room.id,"attacker",self,"epoch",pvpEpoch,"map",map,"hits",batch.rows);
            peers.sendText(java.util.Collections.singletonMap(e.getKey(),targets.get(e.getKey())),msg.toString(),n->{});
            for(PvpSendStamp stamp:batch.stamps){
                if(!pvpSendStamps.containsKey(stamp.seq)){
                    if(pvpSendStamps.size()>=64)pvpSendStamps.remove(pvpSendStamps.keySet().iterator().next());
                    pvpFirstSent++;
                }else pvpRetries++;
                pvpSendStamps.put(stamp.seq,stamp);
            }
            pvpSent+=batch.rows.length();
        }
    }
    private static boolean validPvpReaction(int damage,int id,int slot){
        if(damage<0||damage>10000000)return false;
        if(id==-1&&slot==-1)return damage>0;
        if(id<0||id>0xffffff||slot<0||slot>=29)return false;
        int suffix=id%10000,hand=suffix/1000,action=suffix%1000;
        return (suffix>=9000&&suffix<=9469)||(hand>=3&&hand<=5&&
            ((action>=201&&action<=203)||(action>=206&&action<=208)||
             (action>=400&&action<=408)||action==980||action==985));
    }
    private static boolean validPvpStability(int before,int after){
        return before==Integer.MIN_VALUE&&after==Integer.MIN_VALUE||
               before>=-50&&before<=10000000&&after>=-50&&after<=10000000;
    }
    private static boolean validPvpEvidence(int damage,int reaction,int slot,int pairParam,int states,int impact){
        if(pairParam==-1&&states==0)return validPvpReaction(damage,reaction,slot)||
            (damage==0&&reaction==-1&&slot==-1&&impact>0);
        if(pairParam<0||states<=0||states>0xffff||damage<0||damage>10000000)return false;
        int a=states&255,b=(states>>>8)&255;
        boolean phases=(a==1&&b==2)||(a==2&&b==1)||(a==3&&b==4)||(a==4&&b==3)||(a==5&&b==6)||(a==6&&b==5);
        return phases&&((reaction==-1&&slot==-1)||(((a==1&&b==2)||(a==3&&b==4))&&(slot==12||slot==28)&&reaction>=0&&reaction<=0xffffff));
    }
    private void receivePvp(Member sender,JSONObject msg,long now)throws JSONException{
        enterPvp();
        String attacker=msg.optString("attacker",""),epoch=msg.optString("epoch","");
        int map=msg.optInt("map",0);
        JSONArray rows=msg.optJSONArray("hits");
        if(epoch.length()!=36||map<=0||rows==null||rows.length()==0||rows.length()>32||
           (!sender.id.equals(attacker)&&!"host".equals(sender.role))||
           (host()&&!sender.id.equals(attacker))||!pvpMap(attacker,map,now))return;
        Map<String,JSONArray> forward=new HashMap<>();
        for(int i=0;i<rows.length();i++){
            JSONObject row=rows.optJSONObject(i);if(row==null)continue;
            String victim=row.optString("victim","");
            int seq=row.optInt("seq",0),damage=row.optInt("damage",0),age=row.optInt("age",-1);
            int reaction=row.optInt("reaction",-1),reactionSlot=row.optInt("reactionSlot",-1);
            int pairParam=row.optInt("pairParam",-1),pairStates=row.optInt("pairStates",0),pairInstance=row.optInt("pairInstance",0);
            int impact=row.optInt("impact",-1),stabilityBefore=row.optInt("stabilityBefore",Integer.MIN_VALUE);
            int stabilityAfter=row.optInt("stabilityAfter",Integer.MIN_VALUE),reactionToken=row.optInt("reactionToken",-1);
            int presentationStages=row.optInt("presentationStages",-1);
            int alignmentFrame=row.optInt("alignmentFrame",0);
            if(seq<=0||!validPvpEvidence(damage,reaction,reactionSlot,pairParam,pairStates,impact)||age<0||age>1500||
               impact<0||impact>10000000||!validPvpStability(stabilityBefore,stabilityAfter)||
               reactionToken<-1||presentationStages<0||presentationStages>7||
               alignmentFrame<0||alignmentFrame>60||
               (alignmentFrame>0&&(pairParam<0||damage!=0||row.optInt("poseValid",0)!=1||
                   ((pairStates&255)!=1&&(pairStates&255)!=3)||
                   (((pairStates>>>8)&255)!=2&&((pairStates>>>8)&255)!=4)))||
               (reactionToken>=0&&reaction<0)||
               (pairParam>=0?(age>1500||pairInstance<=0||pairInstance>seq):pairInstance!=0)||
               !pvpOpponents(member(attacker),member(victim))||!pvpMap(victim,map,now))continue;
            if(self.equals(victim)){
                String key=attacker+":"+epoch;
                PvpWindow window=pvpSeen.get(key);
                if(window!=null&&window.seen(seq))continue;
                for(int slot=0;slot<STATE_SLOTS;slot++)if(attacker.equals(nativeIds[slot])){
                    if(SettingsMenu.nativePvpAlignmentSubmit(slot,nativeGenerations[slot],map,damage,reaction,reactionSlot,
                           pairParam,pairStates,age,seq,pairInstance,impact,stabilityBefore,stabilityAfter,
                           reactionToken,presentationStages,attacker,epoch,
                    row.optInt("poseValid",0),row.optInt("poseX",0),row.optInt("poseY",0),row.optInt("poseZ",0),
                     row.optInt("poseYaw",0),alignmentFrame)){
                        if(window==null){
                            if(pvpSeen.size()>=64)pvpSeen.remove(pvpSeen.keySet().iterator().next());
                            window=new PvpWindow();pvpSeen.put(key,window);
                        }
                        window.mark(seq);pvpReceived++;
                    }
                    break;
                }
            }else if(host()&&sender.id.equals(attacker)){
                Member dest=member(victim);
                if(dest!=null&&linkState(dest)==MultiplayerPeers.State.CONNECTED)
                    forward.computeIfAbsent(victim,k->new JSONArray()).put(row);
            }
        }
        if(host()&&peers!=null)for(Map.Entry<String,JSONArray> e:forward.entrySet()){
            Member dest=member(e.getKey());
            if(dest!=null)peers.sendText(java.util.Collections.singletonMap(dest.id,dest.link),
                json("pvpv",2,"room",room.id,"attacker",attacker,"epoch",epoch,"map",map,"hits",e.getValue()).toString(),n->{});
        }
    }
    private final GroundItemSync groundItems=new GroundItemSync();
    private final WorldReset worldReset=new WorldReset();
    private final WorldEvents worldEvents=new WorldEvents();
    private final WorldRegistrySync worldRegistry=new WorldRegistrySync();
    private long nextWorldProbe;
    private final Map<String,Long> worldRequests=new HashMap<>();
    private long nextStateAt;
    private long lastSnapshotSend;
    private long activeSnapshotUntil;
    private int[] previousSnapshotState;
    private long nextStateErrorLogAt;
    // Per-window timings only: no per-tick allocations or file writes on the UI thread.
    private long statePerfWindowAt, statePerfTotalNs, statePerfBridgeNs, statePerfPrepareNs, statePerfWorldNs;
    private long statePerfMaxNs, statePerfLateMs;
    private int statePerfTicks;
    private final long[] stateTickHistogram=new long[101];
    private long stateTickCount;
    private final long[][] stageHistogram=new long[5][1201];
    private final long[] stageCount=new long[5];
    private void recordStage(int stage,long ns){
        if(ns<0)return;
        if(stageCount[stage]>=10000){java.util.Arrays.fill(stageHistogram[stage],0);stageCount[stage]=0;}
        stageHistogram[stage][(int)Math.min(stageHistogram[stage].length-1,(ns+999999)/1000000)]++;
        stageCount[stage]++;
    }
    private int stagePercentile(int stage,int percentile){
        if(stageCount[stage]==0)return -1;
        long rank=(stageCount[stage]*percentile+99)/100,sum=0;
        for(int i=0;i<stageHistogram[stage].length;i++){sum+=stageHistogram[stage][i];if(sum>=rank)return i;}
        return stageHistogram[stage].length-1;
    }

    private int tickPercentile(int percentile){
        if(stateTickCount==0)return -1;
        long rank=(stateTickCount*percentile+99)/100, sum=0;
        for(int i=0;i<stateTickHistogram.length;i++){
            sum+=stateTickHistogram[i];if(sum>=rank)return i;
        }
        return 100;
    }
    private static final int STATE_HZ=24;
    private int stateFraction;
    private static boolean markActionToken(int[] seen,int layer,int token){
        if(layer<0||layer>1||token<=0)return false;
        long delta=((long)token-seen[layer]+2147483647L)%2147483647L;
        if(seen[layer]!=0&&(delta==0||delta>1073741823L))return false;
        seen[layer]=token;
        return true;
    }
    private static boolean observeFreshActionTokens(int[] data,int[] seen,long sampleAge){
        boolean fresh=false;
        for(int i=0;i<3;i++){
            int b=ACTION_OFFSET+i*12,age=data[b+7];
            if(age>=0&&age<=100-sampleAge)fresh|=markActionToken(seen,data[b],data[b+1]);
        }
        // Timed one-shots (including rolls) can be absent from the attack
        // journal. Expedite their existing snapshot, never invent an event.
        for(int layer=0;layer<2;layer++){
            int b=113+layer*5,iw=108+layer*3,slot=data[iw+1];
            int elapsed=data[b],duration=data[b+1],rate=data[b+2],flags=data[b+3];
            if(data[iw]<0||slot<0||slot>28||flags<0||(flags&1)!=0||flags/2>=3||
               elapsed<0||duration<=35||duration>120000)continue;
            int mask=data[STATE_WORDS];
            if(mask>=0&&(mask&(1<<slot))!=0)continue;
            int boundedRate=rate>=0&&rate<=4000?Math.min(rate,1000):1000;
            if((long)elapsed+sampleAge*boundedRate/1000>=duration-35)continue;
            fresh|=markActionToken(seen,layer,data[b+4]);
        }
        return fresh;
    }
    private final Runnable statePoll=this::pollPlayerState;
    private long lastPriorityPoll;
    private final java.util.HashMap<String,int[]> priorityTokens=new java.util.HashMap<>();
    private void prioritizeActionState(String id,int[] data,long now,long sampleAge){
        if(data.length!=STATE_EXTENDED||now-lastPriorityPoll<25||!gameplayForeground||closed||
           sampleAge<0||sampleAge>100)return;
        int[] seen=priorityTokens.get(id);
        if(seen==null){
            if(priorityTokens.size()>=STATE_SLOTS+1)return;
            seen=new int[2];priorityTokens.put(id,seen);
        }
        if(!observeFreshActionTokens(data,seen,sampleAge))return;
        lastPriorityPoll=now;
        main.removeCallbacks(statePoll);
        nextStateAt=now;
        stateFraction=0;
        main.post(statePoll);
    }
    private final java.util.HashMap<String,int[]> fastActionTokens=new java.util.HashMap<>();
    private long lastFastActionSend;
    private boolean hasNewFastAction(String id,PlayerState state,long now){
        if(state==null||state.data.length!=STATE_EXTENDED||now<state.at||now-state.at>100)return false;
        int[] seen=fastActionTokens.get(id);
        if(seen==null){
            if(fastActionTokens.size()>=STATE_SLOTS+1)return false;
            seen=new int[2];fastActionTokens.put(id,seen);
        }
        return observeFreshActionTokens(state.data,seen,now-state.at);
    }
    private static final class PeerClock {
        long sent=-1,lastProbe=-1,rtt=-1,offset=0,bestRtt=Long.MAX_VALUE;
    }
    private final Map<String,PeerClock> peerClocks=new HashMap<>();
    private void probePeerClocks(Map<String,String> targets,long now){
        peerClocks.keySet().retainAll(targets.keySet());
        for(Map.Entry<String,String> e:targets.entrySet()){
            PeerClock clock=peerClocks.get(e.getKey());
            if(clock==null){clock=new PeerClock();peerClocks.put(e.getKey(),clock);}
            if(clock.lastProbe>=0&&now-clock.lastProbe<2000)continue;
            clock.lastProbe=clock.sent=now;
            peers.sendText(java.util.Collections.singletonMap(e.getKey(),e.getValue()),
                json("clockv",1,"room",room.id,"t0",now).toString(),n->{});
        }
    }
    private void receivePeerClock(Member sender,JSONObject o,long now){
        if(!stateActive()||!room.id.equals(o.optString("room"))||peers==null)return;
        long t0=o.optLong("t0",-1);
        if(t0<0||t0>(1L<<55))return;
        if(o.optInt("clockv")==1){
            long t2=android.os.SystemClock.elapsedRealtime();
            peers.sendText(java.util.Collections.singletonMap(sender.id,sender.link),
                json("clockv",2,"room",room.id,"t0",t0,"t1",now,"t2",t2).toString(),n->{});
        }else if(o.optInt("clockv")==2){
            PeerClock clock=peerClocks.get(sender.id);
            if(clock==null||clock.sent!=t0||now<t0||now-t0>2000)return;
            long t1=o.optLong("t1",-1),t2=o.optLong("t2",-1);
            if(t1<0||t2<t1||t2>(1L<<55)||t2-t1>now-t0)return;
            clock.sent=-1;
            long rtt=now-t0-(t2-t1),offset=((t1-t0)+(t2-now))/2;
            clock.rtt=rtt;
            if(rtt<=clock.bestRtt){clock.bestRtt=rtt;clock.offset=offset;}
            else if(rtt<=clock.bestRtt+30)clock.offset+=Math.max(-2,Math.min(2,offset-clock.offset));
        }
    }
    private int actionPacketSequence;
    private final Map<String,java.util.LinkedHashMap<Integer,Long>> actionPending=new HashMap<>();
    private long actionPacketAcks;
    private void sendFastActionSnapshot(Map<String,String> targets,JSONObject packet,long now){
        if(packet==null)return;
        lastFastActionSend=now;
        if(actionPacketSequence==Integer.MAX_VALUE){actionPacketSequence=0;actionPending.clear();}
        int sequence=++actionPacketSequence;
        try{packet.put("apseq",sequence);}catch(JSONException failure){return;}
        actionPending.keySet().retainAll(targets.keySet());
        for(String id:targets.keySet()){
            java.util.LinkedHashMap<Integer,Long> pending=actionPending.get(id);
            if(pending==null){pending=new java.util.LinkedHashMap<>();actionPending.put(id,pending);}
            pending.entrySet().removeIf(e->now-e.getValue()>300);
            while(pending.size()>=16)pending.remove(pending.keySet().iterator().next());
            pending.put(sequence,now);
        }
        peers.sendActionSnapshot(targets,packet);
    }
    private void acknowledgeActionPacket(Member sender,JSONObject packet,long now){
        int sequence=packet.optInt("apack",0);
        if(sequence<=0||!room.id.equals(packet.optString("room")))return;
        java.util.LinkedHashMap<Integer,Long> pending=actionPending.get(sender.id);
        if(pending==null)return;
        Long sent=pending.remove(sequence);
        if(sent!=null&&now>=sent&&now-sent<=300){actionPacketAcks++;recordStage(3,(now-sent)*1000000L);}
    }
    private void replyActionPacket(Member sender,JSONObject packet){
        int sequence=packet.optInt("apseq",0);
        if(sequence>0&&peers!=null)
            peers.sendCombat(sender.id,sender.link,json("apack",sequence,"room",room.id).toString());
    }
    private static final class PlayerState {
        final int seq;final int[] data;final long at;
        // The validated snapshot is never mutated; forwarding it can reuse
        // its encoded payload while each envelope still carries its own age.
        private volatile String encodedState,encodedAttack,encodedActions;
        PlayerState(int seq,int[] data,long at){this.seq=seq;this.data=data;this.at=at;}
        private String encodeWords(int offset,int count){
            byte[] bytes=new byte[count*4];
            for(int i=0,p=0;i<count;i++,p+=4){
                int v=data[offset+i];bytes[p]=(byte)v;bytes[p+1]=(byte)(v>>>8);
                bytes[p+2]=(byte)(v>>>16);bytes[p+3]=(byte)(v>>>24);
            }
            return android.util.Base64.encodeToString(bytes,android.util.Base64.NO_WRAP);
        }
        String statePayload(){if(encodedState==null)encodedState=encodeWords(0,STATE_WORDS);return encodedState;}
        String attackPayload(){if(encodedAttack==null)encodedAttack=encodeWords(STATE_WORDS_WITH_HINTS,COMBAT_WORDS);return encodedAttack;}
        String actionPayload(){
            if(data.length!=STATE_EXTENDED)return null;
            if(data[ACTION_OFFSET+1]<=0&&data[ACTION_OFFSET+13]<=0&&data[ACTION_OFFSET+25]<=0)return null;
            if(encodedActions==null)encodedActions=encodeWords(ACTION_OFFSET,ACTION_WORDS);
            return encodedActions;
        }
    }
    private static boolean sameCapture(int[] a,int[] b){
        for(int i=0;i<a.length;i++)
            if(i!=STATE_WORDS_WITH_COMBAT+1&&a[i]!=b[i])return false;
        return true;
    }
    private static JSONObject encodeState(JSONObject envelope,PlayerState state,boolean hostLanding){
        int[] data=state.data;
        put(envelope,"s",state.statePayload());
        if(data.length>=STATE_WORDS_WITH_HINTS){
            if(data[STATE_WORDS]>=0)put(envelope,"loopMask",data[STATE_WORDS]);
            if(hostLanding&&data[STATE_WORDS+1]!=Integer.MIN_VALUE)
                put(envelope,"landing",new JSONArray().put(data[STATE_WORDS+1]).put(data[STATE_WORDS+2]).put(data[STATE_WORDS+3]));
        }
        if(hostLanding&&data.length>STATE_WORDS_WITH_COMBAT&&validCheckpoint(data[STATE_WORDS_WITH_COMBAT]))
            put(envelope,"checkpoint",data[STATE_WORDS_WITH_COMBAT]);
        if(data.length>=STATE_WORDS_WITH_COMBAT){
            put(envelope,"attack",state.attackPayload());
        }
        String actions=state.actionPayload();if(actions!=null)put(envelope,"actions",actions);
        return envelope;
    }
    private static final class StateRow {
        final String id;final PlayerState state;final long age;final boolean hostLanding;
        StateRow(String id,PlayerState state,long age,boolean hostLanding){
            this.id=id;this.state=state;this.age=age;this.hostLanding=hostLanding;
        }
    }
    private static JSONObject encodeStatePacket(String room,PlayerState local,List<StateRow> rows){
        final long now=android.os.SystemClock.elapsedRealtime();
        if(rows==null){
            long age=Math.max(0,now-local.at);
            return age>STATE_TTL?null:encodeState(json("psv",3,"room",room,"seq",local.seq,"sampleAge",age),local,false);
        }
        JSONArray payload=new JSONArray();
        for(StateRow row:rows){
            long age=Math.max(row.age,now-row.state.at);
            if(age>STATE_TTL)continue;
            payload.put(encodeState(json("id",row.id,"seq",row.state.seq,"age",age),
                row.state,row.hostLanding));
        }
        return json("psv",3,"room",room,"states",payload);
    }
    private static int[] decodeState(JSONObject envelope,boolean hostLanding){
        String encoded=envelope.optString("s");
        if(encoded.length()!=((STATE_WORDS*4+2)/3)*4)return null;
        try{
            byte[] bytes=android.util.Base64.decode(encoded,android.util.Base64.NO_WRAP);
            if(bytes.length!=STATE_WORDS*4)return null;
            java.nio.ByteBuffer b=java.nio.ByteBuffer.wrap(bytes).order(java.nio.ByteOrder.LITTLE_ENDIAN);
            int[] v=new int[STATE_EXTENDED];
            int checkpoint=hostLanding?envelope.optInt("checkpoint",Integer.MIN_VALUE):Integer.MIN_VALUE;
            v[STATE_WORDS_WITH_COMBAT]=validCheckpoint(checkpoint)?checkpoint:Integer.MIN_VALUE;
            for(int i=0;i<STATE_WORDS;i++)v[i]=b.getInt();
            int loops=envelope.optInt("loopMask",-1);
            v[STATE_WORDS]=loops>=0&&loops<=0x1fffffff?loops:-1;
            java.util.Arrays.fill(v,STATE_WORDS+1,STATE_WORDS_WITH_HINTS,Integer.MIN_VALUE);

            JSONArray landing=hostLanding?envelope.optJSONArray("landing"):null;
            if(landing!=null&&landing.length()==3)
                for(int i=0;i<3;i++)v[STATE_WORDS+1+i]=landing.optInt(i,Integer.MIN_VALUE);
            String attack=envelope.optString("attack","");
            if(attack.length()==((COMBAT_WORDS*4+2)/3)*4){
                try{
                    byte[] raw=android.util.Base64.decode(attack,android.util.Base64.NO_WRAP);
                    if(raw.length==COMBAT_WORDS*4){
                        java.nio.ByteBuffer ab=java.nio.ByteBuffer.wrap(raw).order(java.nio.ByteOrder.LITTLE_ENDIAN);
                        for(int i=0;i<COMBAT_WORDS;i++)v[STATE_WORDS_WITH_HINTS+i]=ab.getInt();
                        sanitizeAttack(v);
                    }
                }catch(IllegalArgumentException ignored){}
            }
            String actions=envelope.optString("actions","");
            if(actions.length()==((ACTION_WORDS*4+2)/3)*4){
                try{
                    byte[] raw=android.util.Base64.decode(actions,android.util.Base64.NO_WRAP);
                    if(raw.length==ACTION_WORDS*4){
                        java.nio.ByteBuffer ab=java.nio.ByteBuffer.wrap(raw).order(java.nio.ByteOrder.LITTLE_ENDIAN);
                        for(int i=0;i<ACTION_WORDS;i++)v[ACTION_OFFSET+i]=ab.getInt();
                    }
                }catch(IllegalArgumentException ignored){}
            }
            return validState(v)?v:null;
        }catch(IllegalArgumentException e){return null;}
    }
    private static boolean validCheckpoint(int id){return id==-1||(id>=1000000&&id<2000000);}
    private static void sanitizeAttack(int[] v){
        for(int at=STATE_WORDS_WITH_HINTS;at<STATE_WORDS_WITH_COMBAT;at+=8){
            boolean valid=v[at]>0&&v[at+1]>0&&v[at+2]>=0&&v[at+2]<=1500;
            for(int i=3;i<8;i++){float x=Float.intBitsToFloat(v[at+i]);valid&=Float.isFinite(x)&&x>=0f&&x<=100000f;}
            if(!valid)java.util.Arrays.fill(v,at,at+8,0);
        }
    }
    private static boolean validState(int[] v){
        if(v==null||(v.length!=STATE_WORDS_WITH_COMBAT&&v.length!=STATE_WORDS_WITH_COMBAT+1&&v.length!=STATE_EXTENDED)||v[0]<=0||!Health.valid(v[1],v[2])||v[2]>1000000||
           (v[3]!=0&&v[3]!=8)||v[7]<-6400||v[7]>6400)return false;
        for(int i=4;i<7;i++)if(v[i]<-20000000||v[i]>20000000)return false;
        for(int i=8;i<37;i++)if(v[i]<-1||v[i]>0xffffff)return false;
        for(int i=37;i<57;i++)if(v[i]<-2)return false;
        if(v[68]<-1||v[68]>0xffffff||v[108]<-1||v[108]>0xffffff||v[109]<-1||v[109]>28||(v[108]<0)!=(v[109]<0))return false;
        if(v[69]!=-1){
            if(v[69]<0||v[69]>0xffff||(v[69]&255)>1)return false;
            for(int i=70;i<83;i++){float f=Float.intBitsToFloat(v[i]);if(!Float.isFinite(f)||f< -4f||f>4f)return false;}
        }
        if(v[110]!=-1&&(v[110]<0||v[110]>65535||(v[110]&255)>19||((v[110]>>8)>7&&(v[110]>>8)!=255)))return false;
        if(v[111]<-1||v[111]>0xffffff||v[112]<-1||v[112]>28||(v[111]<0)!=(v[112]<0))return false;
        for(int base=113;base<=118;base+=5){
            if(v[base]==-1){for(int k=1;k<5;k++)if(v[base+k]!=-1)return false;continue;}
            if(v[base]<0||v[base+1]<1||v[base+1]>120000||v[base]>v[base+1]+250||v[base+2]<-1||v[base+2]>4000||v[base+3]<2||v[base+3]>9||v[base+4]<0||v[base==113?108:111]<0)return false;
        }
        return (v[57]==-1&&v[58]==-1&&v[59]==-1)||
            (v[57]>=0&&v[57]<=3&&v[58]>=0&&v[58]<=1&&v[59]>=0&&v[59]<=1);
    }
    void gameplayForeground(boolean visible){
        gameplayForeground=visible;main.removeCallbacks(statePoll);
        if(!visible)withdrawWorldOffer();
        if(!visible&&gameplayNotices!=null)gameplayNotices.clearGameplayNotices();
        if(visible){nextStateAt=0;stateFraction=0;main.post(statePoll);}else resetPlayerState();
    }
    private void resetPlayerState(){
        java.util.Arrays.fill(stateTickHistogram,0);stateTickCount=0;
        for(long[] h:stageHistogram)java.util.Arrays.fill(h,0);
        java.util.Arrays.fill(stageCount,0);
        lastPriorityPoll=0;priorityTokens.clear();fastActionTokens.clear();lastFastActionSend=0;
        lastSnapshotSend=0;activeSnapshotUntil=0;previousSnapshotState=null;actionPending.clear();peerClocks.clear();actionPacketAcks=0;
        if(activity!=null)activity.clearAndroidMultiplayer();
        if(room==null)groundItems.leave();
        hostReadySince=-1;
        playerStates.clear();stateRoom=null;worldReset.suspend();worldEvents.suspend();worldRegistry.suspend();worldSync.reset();combatReceipts.suspend();enemyHealth.suspend();worldRequests.clear();nextWorldProbe=0;
        java.util.Arrays.fill(nativeIds,null);java.util.Arrays.fill(nativeGenerations,0);
        if(networkNative){networkNative=false;try{SettingsMenu.nativeNetworkEnabled(false);}catch(UnsatisfiedLinkError ignored){}}
    }
    private boolean restBlocked(){
        if(room==null||closed||wantLeave)return false;
        // Include roster members during signaling reconnect grace, even if
        // their gameplay snapshot is missing or they are on another map.
        for(Member m:members)if("invader".equals(m.role))return true;
        return false;
    }
    private boolean invasionRestPublished;
    private void publishInvasionRoster(){
        boolean blocked=restBlocked();
        if(blocked||invasionRestPublished){
            worldReset.cancelPending();
            // Sample the reset counter before unlocking. A cycle observed
            // during an invasion must not become a fresh rest broadcast.
            if(!blocked&&room!=null&&!closed&&!wantLeave){
                try{worldReset.observeBlocked(SettingsMenu.nativeWorldResetStatus());}
                catch(UnsatisfiedLinkError ignored){}
            }
        }
        try{
            SettingsMenu.nativeInvasionRoster(blocked);
            invasionRestPublished=blocked;
        }catch(UnsatisfiedLinkError ignored){}
    }
    private boolean stateActive(){return gameplayForeground&&healthActive()&&!hostGameplaySuspended&&!guestPreparing();}
    private void scopeHostGate(){
        String id=room==null?null:room.id;
        if(java.util.Objects.equals(hostGateRoom,id))return;
        hostGateRoom=id;hostGameplaySuspended=id!=null&&host();
        hostReadySince=-1;hostInvalidSince=-1;nextHostGateNotice=0;
    }
    private void setHostGameplaySuspended(boolean suspended){
        if(hostGameplaySuspended==suspended)return;
        hostGameplaySuspended=suspended;nextHostGateNotice=0;
        if(suspended){
            // Drop native replicas, pending world operations and stale HP, not membership.
            // The room/authority epoch must survive a temporary host pause.
            // The native gameplay gate suspends materialization, not the ledger.
            resetPlayerState();health.clear();healthRoom=null;nextHealthSend=0;
        }
        notifyMenu();
    }
    private void broadcastHostGate(long now){
        if(!host()||room==null||peers==null||now<nextHostGateNotice)return;
        nextHostGateNotice=now+HOST_GATE_HEARTBEAT_MS;
        Map<String,String> targets=new HashMap<>();
        for(Member m:members)if(m.online&&!m.id.equals(self)&&linkState(m)==MultiplayerPeers.State.CONNECTED)targets.put(m.id,m.link);
        if(!targets.isEmpty())peers.sendText(targets,json("hgv",1,"room",room.id,"paused",hostGameplaySuspended).toString(),n->{});
    }
    private boolean hostGameplayReady(int[] own,long now){
        // HP zero is a valid loaded character (death is not the title menu).
        if(!validState(own)){
            hostReadySince=-1;
            if(hostInvalidSince<0)hostInvalidSince=now;
            // One missing native sample is normal during streaming. Keep
            // room membership and transport intact; never publish stale state.
            if(hostGameplaySuspended||now-hostInvalidSince>=1500)setHostGameplaySuspended(true);
            broadcastHostGate(now);return false;
        }
        hostInvalidSince=-1;
        // A validated fresh snapshot is sufficient to reopen the bridge.
        // Native spawn checks independently protect streaming transitions.
        if(hostGameplaySuspended)setHostGameplaySuspended(false);
        broadcastHostGate(now);return !hostGameplaySuspended;
    }
    private boolean groundNear(String id,int map,int[] data,float range){
        PlayerState p=playerStates.get(id);
        if(p==null||p.data[0]!=map||p.data[1]<=0||android.os.SystemClock.elapsedRealtime()-p.at>1500)return false;
        double distance=0;for(int i=0;i<3;i++){double delta=p.data[4+i]/1000.0-Float.intBitsToFloat(data[i]);distance+=delta*delta;}
        return Double.isFinite(distance)&&distance<=range*range;
    }
    private void pollPlayerState(){
        if(!gameplayForeground||closed)return;
        long now=android.os.SystemClock.elapsedRealtime();
        final long tickStartNs=android.os.SystemClock.elapsedRealtimeNanos();
        long bridgeNs=0,prepareNs=0,worldNs=0;
        if(nextStateAt>0)statePerfLateMs=Math.max(statePerfLateMs,Math.max(0,now-nextStateAt));
        boolean bridgeSubmitted=false, androidOnlineVerified=false;
        try{
            publishWorldOffer();
            if(!gameplayForeground||!healthActive()){if(networkNative||stateRoom!=null)resetPlayerState();return;}
            // Terminal readiness must survive a host pause and absent local snapshot.
            if(invasionDead)reportInvasionHealth(null,now);
            // A respawn in the old room must not revive an already defeated invader.
            if(invasionDead&&"invader".equals(requestedGuestRole)&&clientReturn(-3)==2){
                if(networkNative||stateRoom!=null)resetPlayerState();
                return;
            }
            scopeHostGate();
            if(!host()&&hostGameplaySuspended){if(networkNative||stateRoom!=null)resetPlayerState();return;}
            if(!room.id.equals(stateRoom)){resetPlayerState();stateRoom=room.id;}
            if(guestPreparing())return;
            if(!networkNative){SettingsMenu.nativeNetworkEnabled(true);networkNative=true;}
            int[] own=SettingsMenu.nativeNetworkLocal();
            bridgeNs=android.os.SystemClock.elapsedRealtimeNanos()-tickStartNs;
            final boolean ownValid=validState(own);
            localCaptureStatus=own==null||own.length==0?"JNI: sem amostra local":
                ownValid?"JNI: amostra válida":"JNI: amostra rejeitada ("+own.length+" campos)";
            // While the host waits, enable only the empty native sampling bridge;
            // never submit peer frames, report combat or run Java world sync.
            if(host()&&!hostGameplayReady(own,now))return;
            if(ownValid){
                long captureAt=now-(own.length==STATE_EXTENDED?Math.max(0,Math.min(500,own[STATE_WORDS_WITH_COMBAT+1])):0);
                PlayerState previous=playerStates.get(self);
                // Urgent polls can read the same JNI capture twice. Preserve
                // its sequence and age despite millisecond rounding.
                if(previous==null||own.length!=STATE_EXTENDED||previous.data.length!=STATE_EXTENDED||
                   Math.abs(captureAt-previous.at)>2||!sameCapture(own,previous.data))
                    playerStates.put(self,new PlayerState(++stateSeq,own,captureAt));
            }else playerStates.remove(self);
            playerStates.entrySet().removeIf(e->{
                if(now-e.getValue().at>STATE_TTL)return true;
                Member m=member(e.getKey());
                return m==null||!m.online;
            });
            priorityTokens.keySet().retainAll(playerStates.keySet());
            fastActionTokens.keySet().retainAll(playerStates.keySet());
            Map<String,String> targets=new HashMap<>();
            for(Member m:members)if(m.online&&!m.id.equals(self)&&linkState(m)==MultiplayerPeers.State.CONNECTED)targets.put(m.id,m.link);
            androidOnlineVerified=ownValid&&peers!=null&&!targets.isEmpty();
            // Keep capture/JNI cadence unchanged. Adapt only outgoing snapshots.
            boolean changed=ownValid&&previousSnapshotState==null;
            if(ownValid&&previousSnapshotState!=null)
                for(int k=0;k<STATE_WORDS_WITH_COMBAT&&!changed;k++)changed=own[k]!=previousSnapshotState[k];
            if(ownValid&&own.length==STATE_EXTENDED)
                for(int k=0;k<3;k++){
                    int b=ACTION_OFFSET+k*12;
                    if(own[b+1]>0&&own[b+7]>=0&&own[b+7]<=100)changed=true;
                }
            if(ownValid){
                if(previousSnapshotState==null)previousSnapshotState=new int[STATE_WORDS_WITH_COMBAT];
                System.arraycopy(own,0,previousSnapshotState,0,STATE_WORDS_WITH_COMBAT);
            }else previousSnapshotState=null;
            if(changed)activeSnapshotUntil=now+350;
            if(peers!=null)probePeerClocks(targets,now);
            final boolean snapshotDue=host()||now<activeSnapshotUntil||now-lastSnapshotSend>=125||lastSnapshotSend==0;
            if(peers!=null&&!targets.isEmpty()&&(host()||ownValid)){
                final String stateRoomId=room.id;
                if(host()){
                    List<StateRow> rows=new ArrayList<>(members.size()+1);
                    // The host is a gameplay participant, not just a relay.
                    PlayerState hostState=playerStates.get(self);
                    if(hostState!=null)rows.add(new StateRow(self,hostState,now-hostState.at,true));
                    for(Member m:members){
                        if(m.id.equals(self))continue;
                        PlayerState v=playerStates.get(m.id);
                        if(m.online&&v!=null)rows.add(new StateRow(m.id,v,now-v.at,false));
                    }
                    if(now-lastFastActionSend>=25){
                        boolean urgent=false;
                        for(String id:playerStates.keySet())urgent|=hasNewFastAction(id,playerStates.get(id),now);
                        if(urgent)sendFastActionSnapshot(targets,encodeStatePacket(stateRoomId,null,rows),now);
                    }
                    if(snapshotDue){
                        lastSnapshotSend=now;
                        peers.sendState(targets,()->encodeStatePacket(stateRoomId,null,rows));stateSent++;
                    }
                }else if(ownValid){
                    PlayerState v=playerStates.get(self);
                    if(now-lastFastActionSend>=25&&hasNewFastAction(self,v,now))
                        sendFastActionSnapshot(targets,encodeStatePacket(stateRoomId,v,null),now);
                    if(snapshotDue){
                        lastSnapshotSend=now;
                        peers.sendState(targets,()->encodeStatePacket(stateRoomId,v,null));stateSent++;
                    }
                }
            }
            prepareNs=android.os.SystemClock.elapsedRealtimeNanos()-tickStartNs-bridgeNs;
            final int trailer=STATE_SLOTS*(STATE_WORDS_WITH_COMBAT+3);
            int[] frame=nativeFrame;
            java.util.Arrays.fill(frame,0);
            frame[trailer+3+STATE_SLOTS]=Integer.MIN_VALUE;
            for(int i=0;i<STATE_SLOTS;i++)if(nativeIds[i]!=null&&!playerStates.containsKey(nativeIds[i]))nativeIds[i]=null;
            // Reserve logical slot zero for the host on clients, even before
            // its first state arrives. Guests can never crowd out the host.
            Member sessionHost=null;
            for(Member m:members)if("host".equals(m.role)&&!m.id.equals(self)){sessionHost=m;break;}
            if(sessionHost!=null&&!sessionHost.id.equals(nativeIds[0])){
                for(int i=1;i<STATE_SLOTS;i++)if(sessionHost.id.equals(nativeIds[i]))nativeIds[i]=null;
                nativeIds[0]=sessionHost.id;
                if(nextNativeGeneration==Integer.MAX_VALUE)nextNativeGeneration=1;
                nativeGenerations[0]=nextNativeGeneration++;
            }
            for(Member m:members){
                if(m.id.equals(self)||!m.online||!playerStates.containsKey(m.id))continue;
                int slot=-1;
                for(int i=0;i<STATE_SLOTS;i++)if(m.id.equals(nativeIds[i])){slot=i;break;}
                if(slot<0)for(int i=sessionHost==null?0:1;i<STATE_SLOTS;i++)if(nativeIds[i]==null){
                    slot=i;nativeIds[i]=m.id;
                    if(nextNativeGeneration==Integer.MAX_VALUE)nextNativeGeneration=1;
                    nativeGenerations[i]=nextNativeGeneration++;break;
                }
                if(slot<0)continue;
                PlayerState v=playerStates.get(m.id);
                int at=slot*(STATE_WORDS_WITH_COMBAT+3);frame[at]=nativeGenerations[slot];frame[at+1]=v.seq;
                frame[at+2]=(int)Math.max(0,now-v.at);
                System.arraycopy(v.data,0,frame,at+3,STATE_WORDS_WITH_COMBAT);
                if(v.data.length==STATE_EXTENDED)System.arraycopy(v.data,ACTION_OFFSET,frame,trailer+3+STATE_SLOTS+1+slot*ACTION_WORDS,ACTION_WORDS);
                frame[trailer+3+slot]=nativeRole(m);
                if(slot==0&&sessionHost!=null&&m.id.equals(sessionHost.id)&&v.data.length>STATE_WORDS_WITH_COMBAT)
                    frame[trailer+3+STATE_SLOTS]=v.data[STATE_WORDS_WITH_COMBAT];
            }
            Member localMember=member(self);
            if(!room.id.equals(joinSpawnRoom)){
                joinSpawnRoom=room.id;
                joinSpawnToken=NEXT_JOIN_SPAWN.getAndIncrement();
            }
            // Invaders also need a validated cross-map landing. Keep the
            // same one-shot token across transient transport interruptions.
            PlayerState admissionHost=sessionHost==null?null:playerStates.get(sessionHost.id);
            // Membership and a fresh, validated host sample authorize the one-shot
            // admission; a transient transport state is not an admission reset.
            if(localMember!=null&&("ally".equals(localMember.role)||"invader".equals(localMember.role))&&sessionHost!=null&&
               sessionHost.online&&admissionHost!=null&&validState(admissionHost.data)&&
               admissionHost.data[1]>0&&now>=admissionHost.at&&now-admissionHost.at<=STATE_TTL)
                frame[trailer]=joinSpawnToken;
            // The roster defines authority; a brief ICE/transport transition must
            // not clear native combat bindings while a valid snapshot is fresh.
            frame[trailer+1]=host()?1:0;
            frame[trailer+2]=nativeRole(localMember);
            SettingsMenu.nativeNetworkSubmit(frame);bridgeFrames++;
            bridgeSubmitted=true;
            final long worldStartNs=android.os.SystemClock.elapsedRealtimeNanos();
            // The state snapshot and native binding submission are already
            // queued. Send the paired animation evidence before optional
            // registry/world synchronization can postpone this frame.
            if(ownValid&&peers!=null&&!targets.isEmpty())sendPvp(targets,own[0],now);
            groundItems.enter(room.id,self);
            reportInvasionHealth(own,now);
            worldSync.enter(room.id);worldReset.enter(room.id);worldEvents.enter(room.id);worldRegistry.enter(room.id);combatReceipts.enter(room.id);
            if(now>=nextWorldProbe){
                nextWorldProbe=now+500;
                int[] probe=SettingsMenu.nativeWorldProbe();
                worldSync.sample(probe);
                int map=ownValid?own[0]:WorldSync.valid(probe)?probe[0]:0;
                int[] resetStatus=SettingsMenu.nativeWorldResetStatus();
                if(restBlocked())worldReset.observeBlocked(resetStatus);
                else worldReset.observe(self,host(),now,map,resetStatus);
            }
            if(!host()&&peers!=null){
                JSONObject req=worldSync.request(now);
                if(req!=null)for(Member m:members)if("host".equals(m.role)&&m.online&&linkState(m)==MultiplayerPeers.State.CONNECTED){
                    peers.sendText(java.util.Collections.singletonMap(m.id,m.link),req.toString(),n->{});break;
                }
            }
            String groundHost=null;
            for(Member m:members)if("host".equals(m.role)){groundHost=m.id;break;}
            Map<String,String> worldAllies=new HashMap<>();
            if(host())for(Member m:members)if("ally".equals(m.role)&&targets.containsKey(m.id))worldAllies.put(m.id,m.link);
            if(host())worldRegistry.prepareRecipients(worldAllies);
            else{
                String connectedHost=null;
                for(Member m:members)if("host".equals(m.role)&&targets.containsKey(m.id)){connectedHost=m.link;break;}
                worldRegistry.maintainHostLink(connectedHost);
                enemyHealth.maintainHostLink(connectedHost);
            }
            // Acquire/report the local world even when hosting an empty
            // room. Transmit only to authenticated connected allies.
            if(targets.isEmpty()&&enemyHealth.due(now))enemyHealth.sample(host(),room.id,ownValid?own[0]:0,SettingsMenu.nativeEnemyHealthSample(),developer.remoteActive());
            if(targets.isEmpty()&&worldRegistry.due(now)){
                worldRegistry.tick(host(),SettingsMenu.nativeWorldRegistrySample(),now);
            }
            if(peers!=null&&!targets.isEmpty()){
                if(worldRegistry.due(now)){
                    int[] sample=SettingsMenu.nativeWorldRegistrySample();
                    worldRegistry.tick(host(),sample,now);
                    if(host())for(Map.Entry<String,String> ally:worldAllies.entrySet()){
                        JSONObject snapshot=worldRegistry.next(ally.getKey(),ally.getValue(),now);
                        if(snapshot!=null){
                            final String id=ally.getKey(),link=ally.getValue();
                            final long rev=snapshot.optLong("revision");final int part=snapshot.optInt("part");
                            peers.sendWorld(id,link,snapshot.toString(),n->main.post(()->worldRegistry.sent(id,link,rev,part,n!=0)));
                        }
                    }else for(Member m:members)if("host".equals(m.role)&&targets.containsKey(m.id)){
                        JSONObject ack=worldRegistry.pendingAck(m.link,now);
                        if(ack!=null)peers.sendWorld(m.id,m.link,ack.toString(),n->{});
                        break;
                    }
                }
                final int[] eventStatus=SettingsMenu.nativeWorldGateStatus();
                if(host()){
                    JSONObject change=worldEvents.hostTick(eventStatus,now);
                    if(change!=null)peers.sendText(targets,change.toString(),n->{});
                }else{
                    for(Member m:members)if("host".equals(m.role)&&targets.containsKey(m.id)){
                        JSONObject update=worldEvents.clientTick(m.link,eventStatus,now);
                        if(update!=null)peers.sendText(java.util.Collections.singletonMap(m.id,m.link),update.toString(),n->{});
                        break;
                    }
                }
                JSONObject reset=restBlocked()?null:worldReset.outgoing(host(),now);
                if(reset!=null){
                    if(host()){
                        Map<String,String> remaining=worldReset.unacknowledged(targets);
                        if(!remaining.isEmpty())peers.sendText(remaining,reset.toString(),n->{});
                    }
                    else for(Member m:members)if("host".equals(m.role)&&targets.containsKey(m.id)){
                        peers.sendText(java.util.Collections.singletonMap(m.id,m.link),reset.toString(),n->{});break;
                    }
                }
                // Optional world-health diagnostics remain after state and
                // time-sensitive PvP animation evidence.
                if(enemyHealth.due(now)){
                    JSONObject enemy=enemyHealth.sample(host(),room.id,ownValid?own[0]:0,
                        SettingsMenu.nativeEnemyHealthSample(),developer.remoteActive());
                    if(enemy!=null&&!worldAllies.isEmpty())peers.sendText(worldAllies,enemy.toString(),n->{});
                }
                if(host()&&ownValid&&combatReceipts.due(now)){
                    Map<String,JSONObject> receipts=combatReceipts.outgoing(room.id,own[0],now,
                        SettingsMenu.nativeCombatReceipts(),nativeIds,nativeGenerations,targets);
                    for(Map.Entry<String,JSONObject> e:receipts.entrySet())
                        peers.sendCombat(e.getKey(),targets.get(e.getKey()),e.getValue().toString());
                }
            }
            groundItems.tick(host(),groundHost,targets,peers,now,this::groundNear);
            announceWorldMembers(own,now);
            worldNs=android.os.SystemClock.elapsedRealtimeNanos()-worldStartNs;
        }catch(JSONException|RuntimeException|UnsatisfiedLinkError failure){
            stateError=failure.getClass().getSimpleName();
            long errorNow=android.os.SystemClock.elapsedRealtime();
            if(errorNow>=nextStateErrorLogAt){
                nextStateErrorLogAt=errorNow+2000;
                android.util.Log.w("DSR-P2P",bridgeSubmitted?"optional world sync failure":"state bridge failure",failure);
            }
            if(!bridgeSubmitted)resetPlayerState();
        }
        finally{
            if(activity!=null)activity.reportAndroidMultiplayer(androidOnlineVerified&&bridgeSubmitted);
            final long totalNs=android.os.SystemClock.elapsedRealtimeNanos()-tickStartNs;
            if(bridgeSubmitted){
                recordStage(0,bridgeNs);recordStage(1,prepareNs);
                if(worldNs>0)recordStage(2,worldNs);
                if(stateTickCount>=10000){java.util.Arrays.fill(stateTickHistogram,0);stateTickCount=0;}
                stateTickHistogram[(int)Math.min(100,Math.max(0,(totalNs+999999)/1000000))]++;stateTickCount++;
            }
            if(statePerfWindowAt==0)statePerfWindowAt=now;
            statePerfTotalNs+=totalNs;statePerfBridgeNs+=bridgeNs;
            statePerfPrepareNs+=prepareNs;statePerfWorldNs+=worldNs;
            statePerfMaxNs=Math.max(statePerfMaxNs,totalNs);statePerfTicks++;
            if(now-statePerfWindowAt>=10000){
                if(statePerfMaxNs>=10_000_000L){
                    android.util.Log.i("DSR-P2P","10s state tick: n="+statePerfTicks+
                        " avg="+(statePerfTotalNs/statePerfTicks/1000)+"us max="+(statePerfMaxNs/1000)+
                        "us sample="+(statePerfBridgeNs/statePerfTicks/1000)+
                        "us prepare="+(statePerfPrepareNs/statePerfTicks/1000)+
                        "us world="+(statePerfWorldNs/statePerfTicks/1000)+
                        "us scheduleLateMax="+statePerfLateMs+"ms");
                }
                statePerfWindowAt=now;statePerfTicks=0;statePerfTotalNs=0;statePerfMaxNs=0;
                statePerfBridgeNs=0;statePerfPrepareNs=0;statePerfWorldNs=0;statePerfLateMs=0;
            }
            if(gameplayForeground&&!closed){
                long t=android.os.SystemClock.elapsedRealtime();
                if(room!=null&&listener!=null&&t>=nextGameplayLinkStatus){
                    nextGameplayLinkStatus=t+1000;
                    String next=gameplayLinkStatus();
                    if(!next.equals(lastGameplayLinkStatus)){lastGameplayLinkStatus=next;notifyMenu();}
                }
                if(nextStateAt==0){nextStateAt=t;stateFraction=0;}
                // Fractional 24 Hz cadence with no catch-up bursts on a saturated UI thread.
                nextStateAt+=1000/STATE_HZ;stateFraction+=1000%STATE_HZ;
                if(stateFraction>=STATE_HZ){++nextStateAt;stateFraction-=STATE_HZ;}
                if(nextStateAt<=t){nextStateAt=t+1000/STATE_HZ;stateFraction=1000%STATE_HZ;}
                main.removeCallbacks(statePoll);
                main.postDelayed(statePoll,nextStateAt-t);
            }
        }
    }
    private void receiveState(Member sender,JSONObject o,long now)throws JSONException{
        if(!gameplayForeground||!healthActive()||!room.id.equals(o.optString("room")))return;
        // A fresh authenticated host sample can recover from a delayed gate
        // heartbeat. Never let a stale paused flag discard the recovery packet.
        if(hostGameplaySuspended&&!host()&&"host".equals(sender.role)){
            JSONArray rows=o.optJSONArray("states");
            if(rows!=null&&rows.length()<=6)for(int i=0;i<rows.length();i++){
                JSONObject row=rows.optJSONObject(i);
                if(row!=null&&sender.id.equals(row.optString("id"))&&row.optInt("seq")>0&&
                   row.optLong("age",-1)>=0&&row.optLong("age",-1)<=STATE_TTL&&decodeState(row,true)!=null){
                    setHostGameplaySuspended(false);break;
                }
            }
        }
        if(hostGameplaySuspended)return;
        if(!room.id.equals(stateRoom)){resetPlayerState();stateRoom=room.id;}
        if(host()){
            int seq=o.getInt("seq");int[] v=decodeState(o,false);
            PlayerState old=playerStates.get(sender.id);
            if(seq<=0||v==null){stateInvalid++;return;}
            replyActionPacket(sender,o);
            if(old==null||seq>old.seq){recordStage(4,Math.max(0,Math.min(STATE_TTL,o.optLong("sampleAge",0)))*1000000L);playerStates.put(sender.id,new PlayerState(seq,v,now-Math.max(0,Math.min(STATE_TTL,o.optLong("sampleAge",0)))));stateReceived++;prioritizeActionState(sender.id,v,now,o.optLong("sampleAge",0));}
        }else if("host".equals(sender.role)){
            JSONArray rows=o.getJSONArray("states");if(rows.length()>6)return;
            boolean acceptedActionRow=false;
            for(int i=0;i<rows.length();i++){
                JSONObject row=rows.getJSONObject(i);String id=row.getString("id");Member member=member(id);
                int seq=row.getInt("seq");long age=row.getLong("age");int[] v=decodeState(row,id.equals(sender.id));
                if(id.equals(self))continue;
                if(member==null||!member.online||seq<=0||age<0||age>STATE_TTL||v==null){stateInvalid++;continue;}
                PlayerState old=playerStates.get(id);
                acceptedActionRow=true;
                if(old==null||seq>old.seq){recordStage(4,age*1000000L);playerStates.put(id,new PlayerState(seq,v,now-age));stateReceived++;prioritizeActionState(id,v,now,age);}
            }
            if(acceptedActionRow)replyActionPacket(sender,o);
        }
    }
    String playerStateReport(){
        long now=android.os.SystemClock.elapsedRealtime();
        StringBuilder b=new StringBuilder("P2P transporte: ").append(stateActive()?"ativo":"inativo")
            .append(" · papel ").append(host()?"host":"cliente")
            .append(" · TX ").append(stateSent).append(" · RX ").append(stateReceived)
            .append(" · action packet ACK ").append(actionPacketAcks)
            .append(" · inválidos ").append(stateInvalid).append(" · JNI ").append(bridgeFrames)
            .append(" · erro ").append(stateError);
        if(stateTickCount>0)b.append("\nState tick (ms, 100=100+) · P50 ").append(tickPercentile(50))
            .append(" · P95 ").append(tickPercentile(95)).append(" · P99 ").append(tickPercentile(99))
            .append(" · amostras ").append(stateTickCount);
        String[] stageNames={"Captura JNI","Preparação","World sync","ACK pacote prioritário (ida e volta)","Idade declarada do snapshot recebido"};
        for(int i=0;i<stageNames.length;i++)if(stageCount[i]>0)b.append("\n").append(stageNames[i])
            .append(" (ms, 1200=1200+) · P50 ").append(stagePercentile(i,50)).append(" · P95 ").append(stagePercentile(i,95))
            .append(" · P99 ").append(stagePercentile(i,99)).append(" · amostras ").append(stageCount[i]);
        for(Map.Entry<String,PeerClock> e:peerClocks.entrySet())if(e.getValue().rtt>=0)
            b.append("\nClock ").append(e.getKey()).append(" · RTT ").append(e.getValue().rtt)
                .append(" ms · offset remoto-local ").append(e.getValue().offset).append(" ms");
        b.append("\nSinalização: ").append(status).append(" · ").append(iceReport);
        b.append("\nNexus: ").append(nexusControl==null?"SDK indisponível":nexusControl.enrollmentStatus())
            .append(nexusExclusive()?" · exclusivo (sem fallback)":" · transporte legado permitido");
        b.append("\nMatchmaking global: ").append(worldOfferDiagnostic).append(" · ACK ").append(worldOfferAck)
            .append(" · mundos compatíveis ").append(compatibleWorlds).append(" · outras builds ").append(incompatibleWorlds);
        if(room!=null)b.append("\nMundo do host: ").append(hostGameplaySuspended?"suspenso · aguardando personagem":"disponível");
        for(Member m:members){
            PlayerState v=playerStates.get(m.id);
            b.append("\nP2P ").append(m.id.equals(self)?"local":m.name).append(" · ")
                .append(m.id.equals(self)?"local":linkState(m)).append(" · ");
            Link peer=links.get(m.id);if(peer!=null)b.append(peer.diagnostic).append(" · ");
            NetworkSample route=localNetwork.get(m.id);
            if(route!=null&&route.fresh())b.append("rota=").append(route.route).append(" · ").append(route.ping).append(" ms · ");
            if(v==null)b.append("sem estado");
            else b.append("mapa ").append(v.data[0]).append(" · seq ").append(v.seq)
                .append(" · idade ").append(Math.max(0,now-v.at)).append(" ms");
        }
        b.append("\nEntrada v2 · token Java ").append(joinSpawnToken).append(" · função ").append(member(self)==null?"indefinida":member(self).role);
        try { b.append("\n").append(new String(SettingsMenu.nativeNetworkReport(),java.nio.charset.StandardCharsets.UTF_8)); }
        catch (RuntimeException|UnsatisfiedLinkError failure) { b.append("\nWarp v2 · diagnóstico JNI indisponível: ").append(failure.getClass().getSimpleName()); }
        return b.append(groundItems.report()).append("\n").append(SettingsMenu.nativeGroundStatus()).append(worldSync.report(now,host())).append(worldReset.report()).append(worldEvents.report()).append(worldRegistry.report(android.os.SystemClock.elapsedRealtime(),host())).append(combatReceipts.report(host())).append(enemyHealth.report(host(),now)).append("\nPvP rede · enviados ").append(pvpSent).append(" · novos ").append(pvpFirstSent).append(" · retransmissões ").append(pvpRetries).append(" · aceitos ").append(pvpReceived).toString();
    }
    private JSONObject fallbackState(long now){
        if(!stateActive())return null;
        if(host()){
            JSONArray rows=new JSONArray();
            for(Member m:members){
                PlayerState v=playerStates.get(m.id);
                if(m.online&&v!=null&&now-v.at<=STATE_TTL)
                    rows.put(encodeState(json("id",m.id,"seq",v.seq,"age",Math.max(0,now-v.at)),v,m.id.equals(self)));
            }
            return json("psv",3,"room",room.id,"states",rows);
        }
        PlayerState own=playerStates.get(self);
        return own==null||now-own.at>STATE_TTL?null:
            encodeState(json("psv",3,"room",room.id,"seq",own.seq),own,false);
    }
    private long nextHealthSend;
    private static int nativeRole(Member member){
        if(member==null)return 0;
        switch(member.role){case "host":return 1;case "ally":return 2;case "invader":return 3;default:return 0;}
    }
    private Member member(String id){for(Member m:members)if(m.id.equals(id))return m;return null;}
    private boolean host(){Member m=member(self);return m!=null && "host".equals(m.role);}
    // A UI/signaling request must not stop an already admitted gameplay bridge.
    private boolean healthActive(){return !closed&&foreground&&!wantLeave&&status==Status.ONLINE&&roomSnapshot&&room!=null;}
    Health healthFor(String id){
        PlayerState v=playerStates.get(id);
        if(v!=null&&android.os.SystemClock.elapsedRealtime()-v.at<=STATE_TTL)
            return new Health(v.data[1],v.data[2],v.at);
        Health hp=health.get(id);
        return hp!=null && android.os.SystemClock.elapsedRealtime()-hp.at<=HP_TTL?hp:null;
    }
    void publishHealth(long raw){
        if(!healthActive()||hostGameplaySuspended||guestPreparing()){health.clear();healthRoom=null;return;}
        if(!room.id.equals(healthRoom)){health.clear();healthRoom=room.id;nextHealthSend=0;}
        Health own=Health.from(raw);
        if(own!=null)health.put(self,own);else health.remove(self);
        long now=android.os.SystemClock.elapsedRealtime();
        if(now<nextHealthSend || peers==null)return;
        nextHealthSend=now+500;
        Map<String,String> targets=new HashMap<>();
        for(Member m:members)if(m.online && !m.id.equals(self) && linkState(m)==MultiplayerPeers.State.CONNECTED)targets.put(m.id,m.link);
        if(targets.isEmpty())return;
        if(host()){
            JSONArray rows=new JSONArray();
            for(Member m:members){Health hp=healthFor(m.id);if(m.online && hp!=null)rows.put(json("id",m.id,"hp",hp.current,"max",hp.maximum,"age",now-hp.at));}
            JSONObject message=json("hpv",1,"room",room.id,"roster",rows);
            JSONObject fallback=fallbackState(now);
            if(fallback!=null)put(message,"playerState",fallback);
            peers.sendText(targets,message.toString(),n->{});
        } else if(own!=null){
            JSONObject message=json("hpv",1,"room",room.id,"hp",own.current,"max",own.maximum);
            JSONObject fallback=fallbackState(now);
            if(fallback!=null)put(message,"playerState",fallback);
            peers.sendText(targets,message.toString(),n->{});
        }
    }
    @Override public void message(String id,String link,String text){
        main.post(()->{
            if(!healthActive() || !match(id,link) || text.length()>8192)return;
            Member sender=member(id);
            if(sender==null || !sender.online || linkState(sender)!=MultiplayerPeers.State.CONNECTED)return;
            try {
                JSONObject o=new JSONObject(text);
                // Only the authenticated host on this room's current peer link may open the gate.
                if(o.optInt("hgv")==1){
                    if(!host()&&"host".equals(sender.role)&&room.id.equals(o.optString("room"))&&o.opt("paused") instanceof Boolean){
                        scopeHostGate();
                        boolean paused=o.getBoolean("paused");
                        PlayerState latest=playerStates.get(sender.id);
                        long now=android.os.SystemClock.elapsedRealtime();
                        if(!paused||latest==null||now-latest.at>STATE_TTL)setHostGameplaySuspended(paused);
                    }
                    return;
                }
                if(o.has("clockv")){receivePeerClock(sender,o,android.os.SystemClock.elapsedRealtime());return;}
                if(o.has("apack")){if(stateActive())acknowledgeActionPacket(sender,o,android.os.SystemClock.elapsedRealtime());return;}
                if(o.optInt("psv")==3){receiveState(sender,o,android.os.SystemClock.elapsedRealtime());return;}
                if(hostGameplaySuspended)return;
                if(o.optInt("giv")==GroundItemSync.VERSION){
                    if(stateActive()&&room.id.equals(o.optString("room"))){
                        groundItems.enter(room.id,self);
                        groundItems.receive(host(),"host".equals(sender.role),sender.id,o,this::groundNear);
                    }
                    return;
                }
                if(o.optInt("pvpv")==2){
                    if(stateActive()&&room.id.equals(o.optString("room")))receivePvp(sender,o,android.os.SystemClock.elapsedRealtime());
                    return;
                }
                if(o.optInt("ehv")==1){
                    if(stateActive()&&!host()&&"host".equals(sender.role)&&member(self)!=null&&
                       "ally".equals(member(self).role)&&room.id.equals(o.optString("room"))){
                        PlayerState own=playerStates.get(self);
                        if(own!=null)enemyHealth.accept(sender.link,own.data[0],o,android.os.SystemClock.elapsedRealtime(),developer.remoteActive());
                    }
                    return;
                }
                if(o.optInt("hcv")==CombatReceipts.VERSION){
                    if(!stateActive()||!room.id.equals(o.optString("room")))return;
                    combatReceipts.enter(room.id);
                    if(host())combatReceipts.acknowledge(sender.id,o);
                    else if("host".equals(sender.role)){
                        PlayerState own=playerStates.get(self);
                        if(own!=null){
                            JSONObject ack=combatReceipts.accept(room.id,sender.id,own.data[0],self,o);
                            if(ack!=null&&peers!=null)peers.sendCombat(sender.id,sender.link,ack.toString());
                        }
                    }
                    return;
                }
                if(o.optInt("wrsv")==WorldRegistrySync.VERSION){
                    if(stateActive()&&room.id.equals(o.optString("room"))){
                        worldRegistry.enter(room.id);
                        if(host()&&"ally".equals(sender.role))worldRegistry.acknowledge(sender.id,sender.link,o);
                        else if(!host()&&member(self)!=null&&"ally".equals(member(self).role)&&"host".equals(sender.role)){
                            long now=android.os.SystemClock.elapsedRealtime();
                            worldRegistry.accept(sender.link,o,now);
                            JSONObject ack=worldRegistry.pendingAck(sender.link,now);
                            if(ack!=null&&peers!=null)peers.sendWorld(sender.id,sender.link,ack.toString(),n->{});
                        }
                    }
                    return;
                }
                if(o.optInt("wev")==WorldEvents.VERSION){
                    if(!stateActive()||!room.id.equals(o.optString("room")))return;
                    worldEvents.enter(room.id);
                    long now=android.os.SystemClock.elapsedRealtime();
                    if(host()){
                        JSONObject reply=worldEvents.fromClient(sender.id,o,now);
                        if(reply!=null&&peers!=null)peers.sendText(java.util.Collections.singletonMap(sender.id,sender.link),reply.toString(),n->{});
                    }else if("host".equals(sender.role))worldEvents.fromHost(sender.link,o,now);
                    return;
                }
                if(o.optInt("wrv")==1){
                    if(!stateActive()||!room.id.equals(o.optString("room")))return;
                    worldReset.enter(room.id);
                    if(restBlocked())return;
                    if(host()&&"request".equals(o.optString("kind"))&&"ally".equals(sender.role)){
                        PlayerState own=playerStates.get(self);
                        JSONObject ack=worldReset.request(sender.id,o,own==null?0:own.data[0],android.os.SystemClock.elapsedRealtime());
                        if(ack!=null&&peers!=null)peers.sendText(java.util.Collections.singletonMap(sender.id,sender.link),ack.toString(),n->{});
                    }else if(host()&&"delivered".equals(o.optString("kind")))worldReset.delivered(sender.id,sender.link,o);
                    else if(!host()&&"host".equals(sender.role)){
                        JSONObject ack=worldReset.accept(self,o);
                        if(ack!=null&&peers!=null)peers.sendText(java.util.Collections.singletonMap(sender.id,sender.link),ack.toString(),n->{});
                    }
                    return;
                }
                if(o.optInt("wsv")==WorldSync.VERSION){
                    if(!room.id.equals(o.optString("room"))||!stateActive())return;
                    worldSync.enter(room.id);
                    long now=android.os.SystemClock.elapsedRealtime();
                    if(host()&&"probe_request".equals(o.optString("kind"))){
                        if(now-worldRequests.getOrDefault(sender.id,-10000L)<750)return;
                        worldRequests.put(sender.id,now);
                        PlayerState own=playerStates.get(self);
                        JSONObject reply=own!=null&&now-own.at<500?worldSync.reply(o,own.data):null;
                        if(reply!=null&&peers!=null)peers.sendText(java.util.Collections.singletonMap(sender.id,sender.link),reply.toString(),n->{});
                    }else if(!host()&&"host".equals(sender.role)&&"probe_snapshot".equals(o.optString("kind")))worldSync.accept(o,now);
                    return;
                }
                if(o.optInt("hpv")!=1 || !room.id.equals(o.optString("room")))return;
                JSONObject fallback=o.optJSONObject("playerState");
                if(fallback!=null&&fallback.optInt("psv")==3)
                    try{receiveState(sender,fallback,android.os.SystemClock.elapsedRealtime());}
                    catch(JSONException invalid){stateInvalid++;}
                if(!room.id.equals(healthRoom)){health.clear();healthRoom=room.id;nextHealthSend=0;}
                long now=android.os.SystemClock.elapsedRealtime();
                if(host()){
                    int hp=o.getInt("hp"),max=o.getInt("max");
                    if(Health.valid(hp,max)) health.put(id,new Health(hp,max,now));
                } else if("host".equals(sender.role)){
                    JSONArray rows=o.getJSONArray("roster");
                    if(rows.length()>16)return;
                    Map<String,Health> fresh=new HashMap<>();
                    for(int i=0;i<rows.length();i++){
                        JSONObject v=rows.getJSONObject(i);String who=v.getString("id");Member m=member(who);
                        int hp=v.getInt("hp"),max=v.getInt("max");long age=v.getLong("age");
                        if(m!=null && m.online && !who.equals(self) && age>=0 && age<=HP_TTL && Health.valid(hp,max))
                            fresh.put(who,new Health(hp,max,now-age));
                    }
                    Health own=health.get(self);health.clear();health.putAll(fresh);if(own!=null)health.put(self,own);
                }
            }catch(JSONException ignored){}
        });
    }
    private final Map<String, Integer> retries = new HashMap<>();
    private final Runnable reconnect = this::connect;
    private final Runnable handshakeTimeout = () -> {if(this.lanMode)stopLanSession("lan_connect");else disconnected(this.socket);};
    private final Runnable requestTimeout = () -> {if(this.lanMode)stopLanSession("lan_connect");else disconnected(this.socket);};
    private final Runnable heartbeat = this::keepalive;
    private final Runnable networkTick = this::publishNetworkStats;
    final DeveloperModeManager developer;
    private boolean developerResumeUnsupported;
    private final Map<String,NetworkSample> localNetwork = new HashMap<>(), roomNetwork = new HashMap<>();
    private Runnable roomEntered;
    void onRoomEntered(Runnable callback){roomEntered=callback;}
    private long networkAt;
    private int roomPing=-1;

    private Runnable listener;
    private WebSocket socket;
    private boolean lanMode,lanConnecting;
    private int lanAttempt;
    private LanLobby.Wire lanWire;
    private LanLobby.Server lanServer;
    private LanLobby.Scanner lanScanner;
    private Runnable lanPending;
    private String lanChallenge="";
    private String detectedCountry="";
    private boolean countryLookup;
    private MultiplayerPeers peers;
    boolean lanMode(){return lanMode;}
    boolean lanBusy(){return lanConnecting||lanWire!=null||room!=null;}
    String lanAddresses(){return LanLobby.addresses();}
    void lookupCountry(){
        if(lanMode||countryLookup||!detectedCountry.isEmpty())return;
        countryLookup=true;
        // Only country is requested. Do not send a location or IP in room metadata.
        Request request=new Request.Builder().url("https://ipapi.co/country/").build();
        http.newCall(request).enqueue(new okhttp3.Callback(){
            public void onFailure(okhttp3.Call c,java.io.IOException e){main.post(()->countryLookup=false);}
            public void onResponse(okhttp3.Call c,Response r){
                String code="";
                try(Response response=r){if(response.isSuccessful()&&response.body()!=null)code=response.body().string().trim().toUpperCase(java.util.Locale.ROOT);}catch(Exception ignored){}
                final String result=code;
                main.post(()->{countryLookup=false;if(LanLobby.country(result))detectedCountry=result;notifyMenu();});
            }
        });
    }
    String suggestedCountry(){if(!detectedCountry.isEmpty())return detectedCountry;String code=java.util.Locale.getDefault().getCountry();return LanLobby.country(code)?code:"";}
    boolean countryDetected(){return !detectedCountry.isEmpty();}
    void setLanMode(boolean enabled){
        if(closed||enabled==lanMode||room!=null||request!=0||lanConnecting)return;
        invalidateWorldProfile();worldInvasionSupported=false;worldIdentityOptional=false;
        main.removeCallbacks(reconnect);main.removeCallbacks(handshakeTimeout);main.removeCallbacks(requestTimeout);main.removeCallbacks(heartbeat);main.removeCallbacks(networkTick);
        WebSocket old=socket;socket=null;
        // Flush the queued world withdrawal before closing the global socket.
        if(old!=null&&!old.close(1000,null))old.cancel();
        nexusGameEnabled=false;
        // Keep the global resume token across LAN switches. Reclaiming a still-live
        // global connection prevents its world offer from appearing as another player.
        self=null;lastDirectory="";failures=0;clearPresence();developer.lockRemote();
        communication.resetRoom();clearLinks();rooms=Collections.emptyList();error=null;
        roomDirectory.reset();nextDirectoryResync=0;compatibleWorlds=0;incompatibleWorlds=0;
        relayDirectory.reset(null);
        lanMode=enabled;
        if(enabled){
            status=Status.ONLINE;roomSnapshot=true;
            lanScanner=new LanLobby.Scanner(context,values->main.post(()->{
                if(closed||!lanMode||room!=null)return;
                ArrayList<Room> next=new ArrayList<>();
                for(JSONObject value:values)try{next.add(new Room(value));}catch(JSONException ignored){}
                rooms=next;notifyMenu();
            }));
        }else{
            closeLanResources();roomSnapshot=false;status=Status.OFFLINE;ensureConnection();
        }
        notifyMenu();
    }
    void lanSearch(String ip){if(lanScanner!=null)lanScanner.manual(ip);}
    private void closeLanResources(){
        ++lanAttempt;lanConnecting=false;lanPending=null;lanChallenge="";
        LanLobby.Wire w=lanWire;lanWire=null;if(w!=null)w.close();
        LanLobby.Server s=lanServer;lanServer=null;if(s!=null)s.close();
        if(lanScanner!=null){lanScanner.close();lanScanner=null;}
    }
    private void stopLanSession(String reason){
        ++lanAttempt;lanConnecting=false;lanPending=null;lanChallenge="";
        LanLobby.Wire w=lanWire;lanWire=null;if(w!=null)w.close();
        LanLobby.Server s=lanServer;lanServer=null;if(s!=null)s.close();
        main.removeCallbacks(handshakeTimeout);main.removeCallbacks(requestTimeout);main.removeCallbacks(heartbeat);main.removeCallbacks(networkTick);
        history.end();room=null;members=Collections.emptyList();request=0;wantLeave=false;self=null;restoreKey=null;
        resetWorldNotices();
        setInvasionRound(null);communication.resetRoom();clearLinks();finishClientReturn();
        status=Status.ONLINE;roomSnapshot=true;if(reason!=null)error=reason;notifyMenu();
    }
    private void startLan(String address,boolean hosting,Runnable command){
        if(!lanMode||lanConnecting||lanWire!=null)return;
        int attempt=++lanAttempt;lanConnecting=true;lanPending=command;roomSnapshot=false;status=Status.CONNECTING;error=null;
        notifyMenu();main.postDelayed(handshakeTimeout,12000);
        new Thread(()->{
            LanLobby.Server server=null;
            if(hosting)try{server=new LanLobby.Server(context);}catch(java.io.IOException e){main.post(()->{if(attempt==lanAttempt)stopLanSession("lan_bind");});return;}
            final LanLobby.Server started=server;
            main.post(()->{
                if(closed||!lanMode||attempt!=lanAttempt){if(started!=null)started.close();return;}
                lanServer=started;
                LanLobby.connect(context,hosting?"127.0.0.1":address,w->main.post(()->{
                    if(closed||attempt!=lanAttempt){w.close();return;}
                    lanWire=w;
                    if(!w.send(json("type","hello","v",VERSION,"build",BuildConfig.VERSION_NAME,"communication",communication.hello(),"trickleIce",true,"commTrickle",true).toString()))stopLanSession("lan_connect");
                }),text->main.post(()->{if(attempt==lanAttempt&&lanWire!=null)receive(null,text);}),
                ()->main.post(()->{if(attempt==lanAttempt)stopLanSession("lan_connect");}));
            });
        },"DSR-LAN-start").start();
    }
    private String resume, lastDirectory = "";
    private int sequence, request, failures;
    private boolean foreground = true, roomSnapshot, wantLeave, closed;

    Status status = Status.OFFLINE;
    // Global lobby presence, independent of room and P2P state. -1 means unavailable.
    int onlinePlayers = -1, normalPlayers = -1, invaderPlayers = -1;
    String error, self;
    Room room;
    List<Room> rooms = Collections.emptyList();
    private final RoomDirectoryState<Room> roomDirectory = new RoomDirectoryState<>();
    private long nextDirectoryResync;
    private boolean directoryDelta;
    List<Member> members = Collections.emptyList();

    MultiplayerClient(Context context) {
        this.context = context.getApplicationContext();
        installationId = loadInstallationId(this.context);
        this.activity=context instanceof GameActivity?(GameActivity)context:null;
        gameplayNotices = context instanceof GameActivity ? new UiResearchLab((GameActivity)context,true) : null;
        developer = new DeveloperModeManager(this.context);
        history = new MultiplayerHistory(this.context);
        communication = new MultiplayerCommunication(this.context, this);
        nexusControl=NexusGameControl.create(this.context, main, frame ->
                !lanMode && status==Status.ONLINE && socket!=null && socket.send(frame.toString()));

    }

    // Random private identity, independent of sockets and LAN sessions.
    private static synchronized String loadInstallationId(Context context) {
        android.content.SharedPreferences prefs = context.getSharedPreferences("multiplayer_identity", Context.MODE_PRIVATE);
        String id = prefs.getString("installation_id", "");
        if (!id.matches("[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}")) {
            id = java.util.UUID.randomUUID().toString();
            prefs.edit().putString("installation_id", id).commit();
        }
        return id;
    }

    boolean isOwnWorld(Room target) {
        return target != null && target.id.startsWith("world:") &&
                (target.id.equals("world:"+self) || ownGlobalIds.contains(target.id.substring(6)));
    }

    void attach(Runnable listener) {
        this.listener = listener;
        ensureConnection();
        if(!lanMode&&!relayDirectory.fresh())probeRelays(false);
        notifyMenu();
    }

    void detach() {
        listener = null; // The view is gone, not the lobby connection.
    }

    void foreground(boolean visible) {
        foreground = visible;
        if(!visible)withdrawWorldOffer();
        if (visible) ensureConnection();
        // Keep signaling and heartbeat alive while the activity is in the background.
    }

    void shutdown() {
        developer.lock();
        gameplayForeground(false);
        // The activity is being destroyed, not an in-game room exit.
        ++admissionGeneration;
        SettingsMenu.roomAdmissionFrames(false);
        if(clientReturnArmed&&!clientReturnAdmitted)clientReturn(0);
        clientReturnArmed=false;clientReturnAdmitted=false;
        SettingsMenu.multiplayerSession(false);
        invalidateWorldProfile();
        try{SettingsMenu.nativeNetworkEnabled(false);SettingsMenu.nativeInvasionRoster(false);}
        catch(UnsatisfiedLinkError ignored){}
        communication.shutdown();
        history.end();
        closed = true;
        closeLanResources();
        publishInvasionRoster();
        listener = null;
        main.removeCallbacksAndMessages(null);
        WebSocket current = socket;
        if (current != null) {
            if (status == Status.ONLINE) {
                if (room != null || request != 0) send("leave", new JSONObject());
                current.close(1000, null);
            } else {
                current.cancel();
            }
            socket = null;
        }
        clearLinks();
        http.connectionPool().evictAll();
        http.dispatcher().executorService().shutdown();
    }

    boolean ready() { return status == Status.ONLINE && roomSnapshot && !wantLeave && request == 0; }

    boolean canUse(SaveReader.Profile profile) {
        return profile != null && profile.characterName != null && profile.level >= 1 && profile.level <= 999;
    }

    void create(SaveReader.Profile profile, String name, String password, int limit, String difficulty,
                boolean allowInvasion, String savedKey) {
        create(profile,name,password,limit,difficulty,allowInvasion,savedKey,"","auto");
    }

    void create(SaveReader.Profile profile, String name, String password, int limit, String difficulty,
                boolean allowInvasion, String savedKey,String country,String transport) {
        if (!canJoin(profile)) return;
        if (!validPassword(password) || !validText(name, 48)) { report("invalid_fields"); return; }
        if(lanMode&&lanWire==null){startLan("",true,()->create(profile,name,password,limit,difficulty,false,savedKey,country,"lan"));return;}
        invasionResultKey=null;
        restoreKey = savedKey;
        withdrawWorldOffer();
        JSONObject data=json("character", identity(profile), "name", name, "password", password,
                "limit", limit, "difficulty", difficulty, "allowInvasion", !lanMode,"country",country,"transport",lanMode?"lan":transport);
        if(lanMode){if(lanServer==null){report("invalid");return;}put(data,"lanOwner",lanServer.ownerToken);}
        if(!lanMode)probeRelays(false);
        command("create",data);
    }

    boolean checkBuild(Room target){
        if(target.compatible())return true;
        report("build_mismatch");
        android.widget.Toast.makeText(context,Strings.t("mp_build_mismatch_detail",BuildConfig.VERSION_NAME,
                target.build.isEmpty()?Strings.t("mp_build_unknown"):target.build),android.widget.Toast.LENGTH_LONG).show();
        return false;
    }

    void join(SaveReader.Profile profile, Room target, String password) {
        if(isOwnWorld(target)){report("invasion_unavailable");return;}
        if (!checkBuild(target) || !canJoin(profile)) return;
        if(target.worldInvasion&&(password!=null||!worldInvasionSupported())){report("invasion_unavailable");return;}
        if (password != null && !validPassword(password)) { report("password"); return; }
        if(lanMode&&lanWire==null){
            if(password==null||target.lanAddress.isEmpty()){report("invalid");return;}
            startLan(target.lanAddress,false,()->join(profile,target,password));return;
        }
        withdrawWorldOffer();
        restoreKey = null;
        JSONObject data = json("character", identity(profile), "room", target.id,
                "role", password == null ? "invader" : "ally");
        if(password!=null){if(lanMode)put(data,"proof",LanLobby.proof(target.id,password,lanChallenge));else put(data,"password",password);}
        invasionResultKey=null;
        requestedGuestRole=password==null?"invader":"ally";
        clientReturnArmed=clientReturn(password==null?3:1)==1;
        clientReturnAdmitted=false;
        if(!clientReturnArmed){
            android.widget.Toast.makeText(context,Strings.t(clientReturn(-2)==6?"mp_join_build":"mp_save_failed"),
                    android.widget.Toast.LENGTH_LONG).show();return;
        }
        int generation=++admissionGeneration;
        admissionRequestSent=true;admissionProgress=-1;
        SettingsMenu.roomAdmissionFrames(true);
        // Do not wait for stage 2. The server can admit a prepared or preparing
        // guest; native synchronization starts only after the origin capture.
        android.util.Log.i("DSRM-Multiplayer","sending join to lobby; local capture asynchronous");
        command("join",data);
        if(request==0){finishClientReturn();report("join_send_failed");return;}
        monitorClientPreparation(generation);
    }

    void leave() {
        if (room == null || wantLeave) return;
        history.end();
        restoreKey = null;
        wantLeave = true;
        setInvasionRound(null);
        error = null;
        room = null;
        members = Collections.emptyList();
        communication.resetRoom();
        clearLinks();
        finishClientReturn();
        if (readyForCommand() && request == 0) command("leave", new JSONObject());
        notifyMenu();
    }

    MultiplayerPeers.State linkState(Member member) {
        Link link = links.get(member.id);
        return link == null ? null : link.state;
    }

    void retry(Member member) {
        if (!ready() || linkState(member) != MultiplayerPeers.State.FAILED) return;
        Link l=links.get(member.id);
        if(l!=null&&l.adaptive)probeRelays(true);
        retries.put(member.id, 0);
        sendRetry(member.id, member.link);
    }

    private boolean canJoin(SaveReader.Profile profile) {
        if(!ready()||room!=null||!canUse(profile))return false;
        int saveStage=clientReturn(-1);
        if(!clientReturnArmed&&(saveStage==1||saveStage==2)){
            // Recover an abandoned local preparation, never a live session or
            // a protected temporary-save return.
            saveStage=clientReturn(0);
        }
        if(saveStage!=0){
            android.widget.Toast.makeText(context,saveStage==5?Strings.t("mp_save_restart"):Strings.t("mp_admission_busy"),android.widget.Toast.LENGTH_SHORT).show();
            return false;
        }
        return true;
    }

    private static JSONObject identity(SaveReader.Profile profile) {
        return json("name", profile.characterName, "level", profile.level);
    }

    private static boolean validPassword(String value) { return value.length() >= 4 && validText(value, 64); }

    private static boolean validText(String value, int max) {
        if (value.length() > max || value.trim().isEmpty()) return false;
        for (int i = 0; i < value.length();) {
            int code = value.codePointAt(i);
            int type = Character.getType(code);
            if (type == Character.CONTROL || type == Character.FORMAT || type == Character.SURROGATE) return false;
            i += Character.charCount(code);
        }
        return true;
    }

    private void command(String type, JSONObject data) {
        error = null;
        request = send(type, data);
        if (request != 0) main.postDelayed(requestTimeout, 12000);
        notifyMenu();
    }

    private boolean active() {
        // Signaling/presence belongs to the launcher lifetime, not the menu or gameplay visibility.
        // Android may suspend the process; the existing reconnect path handles a lost socket.
        return !closed;
    }

    String relayServers(){return relayDirectory.display();}
    String bestRelayServer(){return relayDirectory.best();}
    void refreshRelayServers(){probeRelays(true);}
    private void probeRelays(boolean force){
        if(nexusExclusive()||lanMode||status!=Status.ONLINE||!relayDirectory.available())return;
        if(!force&&relayDirectory.fresh()){send("relay_probe",json("probes",relayDirectory.results()));requestUnassigned();return;}
        relayDirectory.probe(rows->{
            if(lanMode||status!=Status.ONLINE)return;
            send("relay_probe",json("probes",rows));
            requestUnassigned();notifyMenu();
        });
        notifyMenu();
    }
    private void requestUnassigned(){
        for(Map.Entry<String,Link> e:links.entrySet()){
            Link l=e.getValue();if(l.relayCapable&&!l.nexusGame&&!l.assigned)requestRelay(e.getKey(),l.generation,null,false);
        }
    }
    private void requestRelay(String id,String link,String avoid,boolean renew){
        if(nexusExclusive()||lanMode||!readyForCommand()||!match(id,link)||!links.get(id).relayCapable)return;
        JSONObject data=json("to",id,"link",link);
        if(avoid!=null)put(data,"avoid",avoid);
        if(renew)put(data,"renew",true);
        send("relay_request",data);
    }
    @Override public void relayRequest(String id,String link,String avoid,boolean renew){
        main.post(()->{if(avoid!=null)probeRelays(false);requestRelay(id,link,avoid,renew);});
    }
    private void receiveRelay(JSONObject value){
        if(nexusExclusive())return;
        String id=value.optString("peer");Link l=links.get(id);
        if(l==null||!l.adaptive||room==null||!room.id.equals(value.optString("room"))||value.optInt("v")!=1)return;
        if(value.has("link")&&!l.generation.equals(value.optString("link")))return;
        l.assigned=true;
        if(peers!=null)peers.relayAssignment(id,l.generation,value);
        notifyMenu();
    }
    private void ensureConnection() {
        if (!lanMode && socket == null && active() && status != Status.INCOMPATIBLE && !main.hasCallbacks(reconnect)) connect();
    }

    private void connect() {
        if (lanMode || !active() || socket != null) return;
        status = failures == 0 ? Status.CONNECTING : Status.RECONNECTING;
        Request endpoint = new Request.Builder().url(BuildConfig.MULTIPLAYER_URL).build();
        socket = http.newWebSocket(endpoint, new WebSocketListener() {
            @Override public void onOpen(WebSocket ws, Response response) {
                main.post(() -> {
                    if (socket != ws) { ws.cancel(); return; }
                    JSONObject hello = json("type", "hello", "v", VERSION, "build", BuildConfig.VERSION_NAME, "communication", communication.hello(),"trickleIce",true,"commTrickle",true,"adaptiveRelay",nexusExclusive()?0:1,"directoryDelta",1);
                    if(nexusControl!=null){put(hello,"nexusGame",1);put(hello,"nexusMultiPeer",1);put(hello,"nexusEpochOverlap",1);}
                    if (resume != null) put(hello, "resume", resume);
                    put(hello,"installationId",installationId);
                    if (!ws.send(hello.toString())) disconnected(ws);
                });
            }
            @Override public void onMessage(WebSocket ws, String value) {
                main.post(() -> receive(ws, value));
            }
            @Override public void onClosing(WebSocket ws, int code, String reason) {
                ws.close(1000, null);
                main.post(() -> disconnected(ws));
            }
            @Override public void onFailure(WebSocket ws, Throwable failure, Response response) {
                main.post(() -> disconnected(ws));
            }
        });
        main.postDelayed(handshakeTimeout, 65000);
        notifyMenu();
    }

    private void disconnected(WebSocket ws) {
        if (socket != ws || ws == null) return;
        socket = null;
        nexusGameEnabled=false;
        if(nexusControl!=null)nexusControl.reset();
        relayDirectory.reset(null);
        developer.lockRemote();
        clearNetwork();
        main.removeCallbacks(networkTick);
        ws.cancel();
        main.removeCallbacks(handshakeTimeout);
        main.removeCallbacks(requestTimeout);
        main.removeCallbacks(heartbeat);
        clearPresence();
        roomSnapshot = false;
        pendingPeerSignals.clear();
        resetPlayerState();
        history.pause();
        if (status == Status.INCOMPATIBLE) return;
        if (!active()) { closeWhenIdle(); return; }
        status = Status.RECONNECTING;
        communication.disconnected();
        long delay = Math.min(10000L, 750L << Math.min(failures++, 4)) + ThreadLocalRandom.current().nextInt(500);
        main.postDelayed(reconnect, delay);
        notifyMenu();
    }

    private void closeWhenIdle() {
        if (active()) return;
        developer.lockRemote();
        main.removeCallbacks(networkTick);
        main.removeCallbacks(reconnect);
        main.removeCallbacks(handshakeTimeout);
        main.removeCallbacks(requestTimeout);
        main.removeCallbacks(heartbeat);
        if (socket != null) {
            if (status == Status.ONLINE) socket.close(1000, null);
            else socket.cancel();
            socket = null;
        }
        resume = null;
        failures = 0;
        roomSnapshot = false;
        lastDirectory = "";
        clearPresence();
        rooms = Collections.emptyList();
        error = null;
        if (status != Status.INCOMPATIBLE) status = Status.OFFLINE;
    }

    private void clearLinks() {
        if(nexusControl!=null)nexusControl.reset();
        clearNetwork();
        if(room==null){joinSpawnRoom=null;joinSpawnToken=0;scopeHostGate();publishInvasionRoster();}
        resetPlayerState();
        health.clear();healthRoom=null;nextHealthSend=0;
        links.clear();
        pendingPeerSignals.clear();
        retries.clear();
        if (peers != null) {
            peers.shutdown();
            peers = null;
        }
    }

    private void keepalive() {
        if(developer.renewDue())restoreDeveloper();
        history.checkpoint();
        notifyMenu();
        if (status == Status.ONLINE && send("keepalive", new JSONObject()) != 0)
            main.postDelayed(heartbeat, 30000);
    }

    boolean readyForCommand() {
        return status == Status.ONLINE && roomSnapshot && (lanMode?lanWire!=null:socket!=null);
    }

    int send(String type, JSONObject message) {
        if (status != Status.ONLINE || (lanMode?lanWire==null:socket==null)) return 0;
        if (sequence == Integer.MAX_VALUE) sequence = 0;
        int id = ++sequence;
        put(message, "type", type);
        put(message, "req", id);
        if (!(lanMode?lanWire.send(message.toString()):socket.send(message.toString()))) {
            if(lanMode)stopLanSession("lan_connect");else disconnected(socket);
            return 0;
        }
        return id;
    }

    private void receive(WebSocket ws, String text) {
        if (lanMode?ws!=null||lanWire==null:socket!=ws||ws==null) return;
        try {
            if (text.length() > 65536) throw new JSONException("oversized frame");
            JSONObject value = new JSONObject(text);
            String type = value.getString("type");
            if ("error".equals(type) && "version".equals(value.optString("code"))) {
                incompatible(ws);
                return;
            }
            if ("welcome".equals(type)) {
                if (value.getInt("v") != VERSION) { incompatible(ws); return; }
                if (status == Status.ONLINE) throw new JSONException("duplicate welcome");
                main.removeCallbacks(handshakeTimeout);
                status = Status.ONLINE;
                failures = 0;
                if(lanMode)lanChallenge=value.optString("challenge");else resume = value.getString("resume");
                self = value.getString("id");
                if(!lanMode)ownGlobalIds.add(self);
                nexusGameEnabled=!lanMode&&nexusControl!=null&&value.optInt("nexusGame")==1&&
                        nexusControl.configureNetwork(value.optString("nexusNetworkId",""));
                nexusMultiPeerEnabled=nexusGameEnabled&&value.optInt("nexusMultiPeer")==1;
                nexusEpochOverlapEnabled=nexusMultiPeerEnabled&&value.optInt("nexusEpochOverlap")==1;
                worldInvasionSupported=!lanMode&&value.optInt("worldInvasions")==1;
                worldIdentityOptional=worldInvasionSupported&&value.optInt("worldProfileOptional")==1;
                worldOfferSent=false;worldOfferRequest=0;worldOfferAck="none";
                nextWorldOffer=0;nextWorldProfile=0;nextWorldCheck=0;
                lastDirectory="";
                directoryDelta=!lanMode && value.optInt("directoryDelta")==1;
                roomDirectory.reset(); nextDirectoryResync=0;
                communication.welcome(value);
                if(!lanMode){relayDirectory.reset(value.optJSONArray("relayNodes"));if(listener!=null)probeRelays(false);notifyMenu();}
                if (!value.getBoolean("resumed") && (room != null || request != 0)) report("session_expired");
                request = 0;
                main.postDelayed(heartbeat, 30000);
                main.removeCallbacks(networkTick);
                main.postDelayed(networkTick, 2000);
                if(!lanMode){developerResumeUnsupported=false;restoreDeveloper();}
                notifyMenu();
                return;
            }
            if (status != Status.ONLINE) return;
            if(type.startsWith("nexus_")){
                if(nexusGameEnabled&&nexusControl!=null)nexusControl.receive(value);
                return;
            }
            switch (type) {
                case "relay_assignment": receiveRelay(value); break;
                case "rooms":
                    if(directoryDelta) updateRevisionedDirectory(value); else updateRooms(text, value.getJSONArray("rooms"));
                    break;
                case "rooms_delta": if(directoryDelta) updateDirectoryDelta(value); break;
                case "presence": updatePresence(value); break;
                case "session": updateSession(value); break;
                case "invasion_result": receiveInvasionResult(value); break;
                case "invasion_reward": receiveInvasionReward(value); break;
                case "network_stats": receiveNetworkStats(value); break;
                case "developer_state": developer.response(value.optInt("req"),value.optBoolean("authorized"),value.optInt("ttl"),value.optString("grant",null)); break;
                case "comm_signal": communication.receiveSignal(value); break;
                case "signal": {
                    String from = value.getString("from");
                    String link = value.getString("link");
                    if (!nexusExclusive() && peers != null && match(from, link))
                        peers.signal(from, link, value.getString("kind"), value.getString("sdp"));
                    break;
                }
                case "ok":
                case "error":
                    int ack=value.optInt("req");
                    if(worldOfferRequest!=0&&ack==worldOfferRequest){
                        worldOfferRequest=0;
                        worldOfferAck="ok".equals(type)?"accepted":"rejected: "+value.optString("code","invalid");
                        if(!"ok".equals(type))worldOfferSent=false;
                    }
                    if("error".equals(type)&&"invalid".equals(value.optString("code"))&&developer.unsupported(ack))developerResumeUnsupported=true;
                    String[] signal=pendingPeerSignals.remove(ack);
                    if(signal!=null&&match(signal[0],signal[1])&&"error".equals(type)){
                        Link peer=links.get(signal[0]);
                        peer.diagnostic="sinalização recusada: "+value.optString("code","invalid");
                        if(peers!=null && !"ice".equals(signal[2]))peers.reject(signal[0],signal[1],peer.diagnostic);
                        android.util.Log.w("DSR-P2P",peer.diagnostic);
                    }
                    communication.acknowledge(ack, "ok".equals(type));
                    if (request != 0 && request == value.optInt("req")) {
                        request = 0;
                        main.removeCallbacks(requestTimeout);
                        if ("error".equals(type)) {
                            if(room==null&&!clientReturnAdmitted)finishClientReturn();
                            restoreKey = null; report(value.optString("code", "invalid"));
                            if(lanMode&&room==null){stopLanSession(value.optString("code","invalid"));return;}
                        }
                        else error = null;
                        closeWhenIdle();
                        notifyMenu();
                    }
                    break;
                default: break;
            }
        } catch (JSONException | IllegalArgumentException invalid) {
            if(lanMode)stopLanSession("lan_connect");else disconnected(ws);
        }
    }

    private void incompatible(WebSocket ws) {
        if(lanMode){stopLanSession("lan_connect");return;}
        history.end();
        restoreKey = null;
        status = Status.INCOMPATIBLE;
        developer.lockRemote();
        clearNetwork();
        main.removeCallbacks(networkTick);
        clearPresence();
        socket = null;
        ws.cancel();
        main.removeCallbacks(handshakeTimeout);
        main.removeCallbacks(requestTimeout);
        main.removeCallbacks(heartbeat);
        room = null;
        members = Collections.emptyList();
        rooms = Collections.emptyList();
        request = 0;
        wantLeave = false;
        communication.resetRoom();
        clearLinks();
        finishClientReturn();
        notifyMenu();
    }

    private void clearPresence() {
        onlinePlayers = normalPlayers = invaderPlayers = -1;
        compatibleWorlds=incompatibleWorlds=0;
    }

    private void updatePresence(JSONObject value) {
        int online = value.optInt("online", -1);
        int normal = value.optInt("normal", -1);
        int invaders = value.optInt("invaders", -1);
        // A malformed optional statistics frame must never interrupt signaling.
        if (online < 0 || normal < 0 || invaders < 0 || (long) normal + invaders != online) return;
        if (onlinePlayers == online && normalPlayers == normal && invaderPlayers == invaders) return;
        onlinePlayers = online;
        normalPlayers = normal;
        invaderPlayers = invaders;
        notifyMenu();
    }

    private static LinkedHashMap<String,Room> parseDirectoryRows(JSONArray values,boolean strict) throws JSONException {
        if(values.length()>RoomDirectoryState.LIMIT)throw new JSONException("oversized directory");
        LinkedHashMap<String,Room> next=new LinkedHashMap<>();
        for(int i=0;i<values.length();i++){
            JSONObject row=values.getJSONObject(i);Object rawId=row.opt("id");
            if(strict&&(!(rawId instanceof String)||!RoomDirectoryState.validId((String)rawId)))
                throw new JSONException("invalid room ID");
            Room candidate=new Room(row);
            if(candidate.id.isEmpty()||(strict&&!rawId.equals(candidate.id))||next.put(candidate.id,candidate)!=null)
                throw new JSONException("duplicate or empty room ID");
        }
        return next;
    }

    private void displayDirectory(Iterable<Room> values) {
        List<Room> fresh=new ArrayList<>();
        int compatible=0,incompatible=0;
        for(Room candidate:values){
            if(isOwnWorld(candidate))continue;
            if(candidate.worldInvasion){
                if(candidate.compatible())compatible++;else incompatible++;
            }
            if(!candidate.worldInvasion||(worldInvasionSupported()&&candidate.compatible()))
                fresh.add(candidate);
        }
        compatibleWorlds=compatible;incompatibleWorlds=incompatible;
        rooms=fresh;
        notifyMenu();
    }

    private void updateRooms(String raw, JSONArray values) throws JSONException {
        if(raw.equals(lastDirectory))return;
        LinkedHashMap<String,Room> next=parseDirectoryRows(values,false);
        lastDirectory=raw;
        displayDirectory(next.values());
    }

    private void requestDirectoryResync(){
        long now=android.os.SystemClock.elapsedRealtime();
        if(now<nextDirectoryResync)return;
        nextDirectoryResync=now+1000;
        send("directory_resync",new JSONObject());
    }

    private static List<String> directoryIds(JSONArray values)throws JSONException{
        if(values.length()>RoomDirectoryState.LIMIT)throw new JSONException("oversized directory IDs");
        List<String> ids=new ArrayList<>();
        for(int i=0;i<values.length();i++){
            Object id=values.get(i);
            if(!(id instanceof String)||!RoomDirectoryState.validId((String)id))throw new JSONException("invalid directory ID");
            ids.add((String)id);
        }
        return ids;
    }

    private void updateRevisionedDirectory(JSONObject value){
        try {
            long revision=RoomDirectoryState.revision(value.get("revision"));
            List<Room> next=roomDirectory.replace(revision,parseDirectoryRows(value.getJSONArray("rooms"),true));
            nextDirectoryResync=0;displayDirectory(next);
        } catch(JSONException|IllegalArgumentException invalid){ requestDirectoryResync(); }
    }

    private void updateDirectoryDelta(JSONObject value){
        try {
            long base=RoomDirectoryState.revision(value.get("base")),revision=RoomDirectoryState.revision(value.get("revision"));
            List<String> remove=directoryIds(value.getJSONArray("remove"));
            List<String> order=value.has("order")?directoryIds(value.getJSONArray("order")):null;
            List<Room> next=roomDirectory.apply(base,revision,parseDirectoryRows(value.getJSONArray("upsert"),true),remove,order);
            nextDirectoryResync=0;displayDirectory(next);
        } catch(JSONException|IllegalArgumentException invalid){ requestDirectoryResync(); }
    }

    private void updateSession(JSONObject value) throws JSONException {
        roomSnapshot = true;
        if (value.isNull("room")) {
            // A reconnect's initial empty snapshot is expected while local
            // preparation has not sent the join command. Do not cancel it.
            if(!lanMode&&room==null&&clientReturnArmed&&!clientReturnAdmitted&&!admissionRequestSent){
                notifyMenu();return;
            }
            if(lanMode){
                if(lanPending!=null){Runnable pending=lanPending;lanPending=null;lanConnecting=false;pending.run();return;}
                stopLanSession("room_closed".equals(value.optString("reason"))?"room_closed":null);return;
            }
            history.end();
            restoreKey = null;
            if ("room_closed".equals(value.optString("reason")) && room != null) error = "room_closed";
            setInvasionRound(null);
            room = null;
            members = Collections.emptyList();
            resetWorldNotices();
            wantLeave = false;
            communication.resetRoom();
            communication.syncOptions();
            clearLinks();
            finishClientReturn();
            closeWhenIdle();
            notifyMenu();
            return;
        }
        if (wantLeave) {
            if (request == 0) command("leave", new JSONObject());
            return;
        }
        Room nextRoom = new Room(value.getJSONObject("room"));
        if(!nextRoom.compatible()){
            // Fail closed if a server sends an incompatible or legacy session.
            room=nextRoom;leave();report("build_mismatch");return;
        }
        JSONArray array = value.getJSONArray("members");
        List<Member> fresh = new ArrayList<>();
        for (int i = 0; i < array.length(); i++) fresh.add(new Member(array.getJSONObject(i)));
        boolean entered=room==null || !room.id.equals(nextRoom.id);
        if(entered){clearNetwork();resetWorldNotices();worldReset.enter(nextRoom.id);}
        room = nextRoom;
        members = fresh;
        worldOfferSent=false;worldOfferRequest=0;worldOfferAck="none";nextWorldOffer=0;
        scopeHostGate();
        // Publish the authoritative roster before resuming the game or
        // invoking the room-entered UI callback, regardless of P2P readiness.
        publishInvasionRoster();
        // Reject resumed or unexpected guest admission without a prepared snapshot.
        Member localAdmission=member(self);
        if(localAdmission!=null&&!"host".equals(localAdmission.role)&&
                (!clientReturnArmed||!requestedGuestRole.equals(localAdmission.role)||
                 !RoomAdmissionPolicy.acceptGuestStage(clientReturn(-1)))){
            leave();
            android.widget.Toast.makeText(context,Strings.t("mp_save_failed"),android.widget.Toast.LENGTH_LONG).show();return;
        }
        // Keep IDs across temporary offline/reconnect states; a real removal permits a new admission notice.
        announcedMembers.removeIf(id->member(id)==null);
        setInvasionRound(value.isNull("invasionRound")?null:value.optString("invasionRound",null));
        syncMenuSimulation();
        if(entered && roomEntered!=null)roomEntered.run();
        health.keySet().removeIf(id->{Member m=member(id);return m==null || !m.online;});
        for (Member member : members) if (member.id.equals(self)) {
            if(clientReturnArmed){
                if("host".equals(member.role))finishClientReturn();
                else {
                    clientReturnAdmitted=true;
                    if("invader".equals(member.role))clientReturn(5);
                    SettingsMenu.roomAdmissionFrames(false);
                }
            }
            history.session(room, member.role, restoreKey);
            restoreKey = null;
            break;
        }
        JSONArray config=value.getJSONArray("ice");
        int stun=0,turn=0;
        for(int i=0;i<config.length();i++){
            JSONArray urls=config.getJSONObject(i).getJSONArray("urls");
            for(int j=0;j<urls.length();j++){
                String url=urls.getString(j);
                if(url.startsWith("turn:")||url.startsWith("turns:"))turn++;
                else if(url.startsWith("stun:")||url.startsWith("stuns:"))stun++;
            }
        }
        iceReport="STUN="+stun+" · TURN="+turn;
        List<PeerConnection.IceServer> ice = loadIce(config,room.transport);
        reconcile(ice,loadIce(config,"p2p"));
        if(!lanMode&&entered)probeRelays(false);
        communication.updateSession(room.id, value.optJSONObject("communication"), ice);
        communication.syncOptions();
        notifyMenu();
    }

    private static List<PeerConnection.IceServer> loadIce(JSONArray config,String transport) throws JSONException {
        List<PeerConnection.IceServer> ice = new ArrayList<>();
        for (int i = 0; i < config.length(); i++) {
            JSONObject entry = config.getJSONObject(i);
            JSONArray urls = entry.getJSONArray("urls");
            List<String> list = new ArrayList<>();
            for (int j = 0; j < urls.length(); j++) {
                String url=urls.getString(j);
                if ("p2p".equals(transport) && (url.startsWith("turn:")||url.startsWith("turns:"))) continue;
                list.add(url);
            }
            if(list.isEmpty()) continue;
            ice.add(PeerConnection.IceServer.builder(list).setUsername(entry.optString("username"))
                    .setPassword(entry.optString("credential")).createIceServer());
        }
        return ice;
    }

    private void reconcile(List<PeerConnection.IceServer> ice,List<PeerConnection.IceServer> directIce) {
        boolean host = false;
        Map<String, String> active = new LinkedHashMap<>();
        for (Member member : members) {
            if (member.id.equals(self)) host = "host".equals(member.role);
            else if (member.online && !member.link.isEmpty()) active.put(member.id, member.link);
        }
        Iterator<String> ids = links.keySet().iterator();
        while (ids.hasNext()) {
            String id = ids.next();
            if (!active.containsKey(id)) {
                health.remove(id);playerStates.remove(id);priorityTokens.remove(id);fastActionTokens.remove(id);
                peers.close(id);
                ids.remove();
                retries.remove(id);
            }
        }
        for (Map.Entry<String, String> entry : active.entrySet()) {
            String id = entry.getKey(), generation = entry.getValue();
            if (match(id, generation)) continue;
            health.remove(id);playerStates.remove(id);priorityTokens.remove(id);fastActionTokens.remove(id);localNetwork.remove(id);roomNetwork.remove(id);
            Link next=new Link(generation);links.put(id,next);
            if (peers == null) peers = new MultiplayerPeers(context, this);
            Member remote=member(id);
            String mode=remote!=null&&!remote.transport.isEmpty()?remote.transport:room.transport;
            next.nexusGame=nexusGameEnabled&&!lanMode&&remote!=null&&remote.nexusGame;
            boolean exclusive=nexusExclusive();
            boolean relay=!exclusive&&!lanMode&&remote!=null&&remote.adaptiveRelay&&relayDirectory.available();
            next.relayCapable=relay;
            next.adaptive=exclusive||relay||next.nexusGame;
            if(exclusive)next.diagnostic=next.nexusGame?"aguardando Nexus exclusivo":"Nexus indisponível no servidor ou par";
            peers.open(id, generation, host, relay?directIce:ice,remote!=null&&remote.trickleIce,mode,next.adaptive,exclusive);
            if(relay){
                // Both players report on the same master socket; a guest may
                // request first. Server deduplicates simultaneous requests.
                probeRelays(false);
                main.postDelayed(()->{if(match(id,generation)&&!links.get(id).assigned&&!links.get(id).nexusGame)requestRelay(id,generation,null,false);},host?8000:6000);
            }
        }
        syncNexusRoom();
    }

    private void syncNexusRoom(){
        if(nexusControl==null)return;
        if(!nexusGameEnabled||lanMode||room==null||peers==null){
            nexusControl.reset();return;
        }
        Member own=member(self);
        if(own==null||!own.online){nexusControl.reset();return;}
        boolean host="host".equals(own.role);
        Map<String,String> selected=new LinkedHashMap<>();
        for(Map.Entry<String,Link> entry:links.entrySet()){
            Member remote=member(entry.getKey());
            if(remote==null||!remote.online||!entry.getValue().nexusGame)continue;
            boolean multi=nexusMultiPeerEnabled&&remote.nexusMultiPeer;
            if(members.size()!=2&&!multi)continue;
            if(host?nexusGuestRole(remote.role,multi):("host".equals(remote.role)&&nexusGuestRole(own.role,multi))){
                selected.put(remote.id,entry.getValue().generation);
                if(selected.size()>=(multi?2:1))break;
            }
        }
        if(selected.isEmpty()){nexusControl.reset();return;}
        nexusControl.update(room.id,self,selected,host,peers,nexusMultiPeerEnabled,nexusEpochOverlapEnabled);
    }

    private boolean nexusGuestRole(String role,boolean multi) {
        return ("ally".equals(role)&&!room.worldInvasion&&(invasionRound==null||
                multi&&!invasionRound.equals(lastInvasionResultRound)))||
                ("invader".equals(role)&&invasionRound!=null&&!invasionRound.equals(lastInvasionResultRound));
    }

    private boolean match(String id, String generation) {
        Link link = links.get(id);
        return link != null && link.generation.equals(generation);
    }

    @Override public void signal(String id, String link, String kind, String sdp) {
        main.post(() -> {
            if (!nexusExclusive() && match(id, link) && readyForCommand()){
                int req=send("signal", json("to", id, "link", link, "kind", kind, "sdp", sdp));
                if(req!=0){pendingPeerSignals.put(req,new String[]{id,link,kind});main.postDelayed(() -> pendingPeerSignals.remove(req),30000);}
            }
        });
    }

    @Override public void diagnostic(String id,String link,String detail){
        main.post(() -> {if(match(id,link)){links.get(id).diagnostic=detail;}});
    }

    @Override public void state(String id, String link, MultiplayerPeers.State state) {
        main.post(() -> {
            if (!match(id, link)) return;
            links.get(id).state = state;
            if (state != MultiplayerPeers.State.CONNECTED) {health.remove(id);playerStates.remove(id);priorityTokens.remove(id);fastActionTokens.remove(id);localNetwork.remove(id);roomNetwork.remove(id);}
            if (state == MultiplayerPeers.State.CONNECTED) retries.remove(id);
            if (state == MultiplayerPeers.State.FAILED && retries.getOrDefault(id, 0) < 2) {
                retries.merge(id, 1, Integer::sum);
                main.postDelayed(() -> sendRetry(id, link), 5500);
            }
            notifyMenu();
        });
    }

    private static final class NetworkSample {
        final int ping; final String route; final long at;
        NetworkSample(int ping,String route){this.ping=ping;this.route=route;at=android.os.SystemClock.elapsedRealtime();}
        boolean fresh(){return android.os.SystemClock.elapsedRealtime()-at<10000;}
    }

    private void clearNetwork(){localNetwork.clear();roomNetwork.clear();networkAt=0;roomPing=-1;}
    int roomPing(){return networkAt>0 && android.os.SystemClock.elapsedRealtime()-networkAt<10000?roomPing:-1;}
    String peerNetwork(Member m){
        if("host".equals(m.role)) return "";
        NetworkSample s=roomNetwork.get(m.id);
        if(s==null || !s.fresh()) return "— ms";
        return s.ping+" ms";
    }
    @Override public void networkStats(String id,String link,int ping,String route){
        main.post(()->{if(match(id,link)) localNetwork.put(id,new NetworkSample(ping,route));});
    }
    private void publishNetworkStats(){
        if(status!=Status.ONLINE) return;
        if(room!=null && host() && readyForCommand()){
            JSONArray rows=new JSONArray();
            for(Map.Entry<String,NetworkSample> e:localNetwork.entrySet()){
                Link l=links.get(e.getKey());NetworkSample s=e.getValue();
                if(l!=null && l.state==MultiplayerPeers.State.CONNECTED && s.fresh())
                    rows.put(json("id",e.getKey(),"link",l.generation,"ping",s.ping,"route",s.route));
            }
            send("network_stats",json("peers",rows));
        }
        if(room!=null){if(!lanMode&&!relayDirectory.fresh()&&links.values().stream().anyMatch(l->l.adaptive&&!l.assigned))probeRelays(false);notifyMenu();}
        main.postDelayed(networkTick,2000);
    }
    private void receiveNetworkStats(JSONObject value){
        if(room==null||!room.id.equals(value.optString("room"))) return;
        JSONArray rows=value.optJSONArray("peers");
        if(rows==null||rows.length()>5) return;
        roomNetwork.clear();
        for(int i=0;i<rows.length();i++){
            JSONObject row=rows.optJSONObject(i);if(row==null)continue;
            int ping=row.optInt("ping",-1);String id=row.optString("id");
            if(ping>=0&&ping<=10000&&member(id)!=null) roomNetwork.put(id,new NetworkSample(ping,row.optString("route","unknown")));
        }
        roomPing=value.optInt("ping",-1);networkAt=android.os.SystemClock.elapsedRealtime();
        notifyMenu();
    }
    boolean unlockDeveloper(String key,java.util.function.Consumer<Boolean> callback){
        if(DeveloperModeManager.TEMPORARY_LOCAL_AUTH)return developer.unlockLocal(key,callback);
        if(lanMode||!readyForCommand() || !developer.begin(callback)) return false;
        int requestId=send("developer_unlock",json("code",key));
        if(requestId==0){developer.lock();return false;}
        developer.setRequest(requestId);
        return true;
    }
    private void restoreDeveloper(){
        if(developerResumeUnsupported||status!=Status.ONLINE||socket==null||!developer.renewDue()||!developer.beginResume(allowed->notifyMenu()))return;
        int id=send("developer_resume",json("grant",developer.remembered()));
        if(id==0){developer.lock();return;}
        developer.setRequest(id);
    }
    void lockDeveloper(){
        developer.forget();developer.lock();
        if(readyForCommand())send("developer_lock",new JSONObject());
    }

    private void sendRetry(String id, String link) {
        if (match(id, link) && readyForCommand() && links.get(id).state == MultiplayerPeers.State.FAILED)
            send("retry", json("to", id, "link", link));
    }

    private void report(String code) { error = code; notifyMenu(); }
    private void notifyMenu() {
        if(!closed)syncMenuSimulation();
        if (listener != null) listener.run();
    }

    static JSONObject json(Object... fields) {
        JSONObject result = new JSONObject();
        for (int i = 0; i < fields.length; i += 2) put(result, (String) fields[i], fields[i + 1]);
        return result;
    }

    private static void put(JSONObject target, String key, Object value) {
        try { target.put(key, value); } catch (JSONException error) { throw new IllegalArgumentException(error); }
    }
}
