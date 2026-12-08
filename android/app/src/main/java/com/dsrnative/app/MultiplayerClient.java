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
        final boolean trickleIce, adaptiveRelay;

        Member(JSONObject value) throws JSONException {
            id = value.getString("id");
            role = value.getString("role");
            link = value.optString("link");
            transport = value.optString("transport", "");
            online = value.getBoolean("online");
            trickleIce=value.optBoolean("trickleIce",false);
            adaptiveRelay=value.optInt("adaptiveRelay",0)==1;
            JSONObject character = value.getJSONObject("character");
            name = character.getString("name");
            level = character.getInt("level");
        }
    }

    private static final class Link {
        final String generation;
        MultiplayerPeers.State state = MultiplayerPeers.State.CONNECTING;
        String diagnostic="aguardando conexão";
        boolean adaptive, assigned;
        Link(String generation) { this.generation = generation; }
    }

    private static final int VERSION = 1;
    private final Context context;
    private final GameActivity activity;
    final MultiplayerHistory history;
    final MultiplayerCommunication communication;
    private String restoreKey;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final OkHttpClient http = new OkHttpClient.Builder()
            .connectTimeout(12, TimeUnit.SECONDS).pingInterval(20, TimeUnit.SECONDS)
            .retryOnConnectionFailure(false).build();
    private final RelayDirectory relayDirectory=new RelayDirectory(main);
    private final Map<String, Link> links = new HashMap<>();
    private final Map<Integer, String[]> pendingPeerSignals=new HashMap<>();
    private String iceReport="aguardando sessão";
    static final class Health {
        final int current,maximum; final long at;
        Health(int current,int maximum,long at){this.current=current;this.maximum=maximum;this.at=at;}
        static Health from(long raw){int hp=(int)raw,max=(int)(raw>>>32);return valid(hp,max)?new Health(hp,max,android.os.SystemClock.elapsedRealtime()):null;}
        static boolean valid(int hp,int max){return max>0 && max<=10000000 && hp>=0 && hp<=max;}
    }
    // Room membership and transport are not in-game sessions.
    String invasionResultKey;
    boolean worldInvasionSupported(){return false;}
    void gameplayForeground(boolean visible){}
    String admissionStatus(){return "";}
    String gameplayLinkStatus(){
        if(room==null)return "";
        for(Member m:members)if(!m.id.equals(self)&&m.online&&linkState(m)==MultiplayerPeers.State.CONNECTED)
            return "Transport ready · RNM gameplay not implemented";
        return "Lobby ready · waiting for transport · RNM gameplay not implemented";
    }
    String playerStateReport(){return "RNM foundation (launcher only) · "+status+" · "+iceReport;}
    Health healthFor(String id){return null;}
    void publishHealth(long raw){}
    private Member member(String id){for(Member m:members)if(m.id.equals(id))return m;return null;}
    private boolean host(){Member m=member(self);return m!=null&&"host".equals(m.role);}
    @Override public void message(String id,String link,String text){}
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
        main.removeCallbacks(reconnect);main.removeCallbacks(handshakeTimeout);main.removeCallbacks(requestTimeout);main.removeCallbacks(heartbeat);main.removeCallbacks(networkTick);
        WebSocket old=socket;socket=null;if(old!=null)old.cancel();
        resume=null;self=null;lastDirectory="";failures=0;clearPresence();developer.lock();
        communication.resetRoom();clearLinks();rooms=Collections.emptyList();error=null;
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
        communication.resetRoom();clearLinks();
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
    List<Member> members = Collections.emptyList();

    MultiplayerClient(Context context) {
        this.context = context.getApplicationContext();
        this.activity=context instanceof GameActivity?(GameActivity)context:null;
        developer = new DeveloperModeManager(this.context);
        history = new MultiplayerHistory(this.context);
        communication = new MultiplayerCommunication(this.context, this);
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
        if (visible) ensureConnection();
        // Keep signaling and heartbeat alive while the activity is in the background.
    }

    void shutdown() {
        developer.lock();
        gameplayForeground(false);
        SettingsMenu.multiplayerSession(false);
        communication.shutdown();
        history.end();
        closed = true;
        closeLanResources();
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
        if (!checkBuild(target) || !canJoin(profile)) return;
        if(target.worldInvasion&&(password!=null||!worldInvasionSupported()||target.id.equals("world:"+self)))return;
        if (password != null && !validPassword(password)) { report("password"); return; }
        if(lanMode&&lanWire==null){
            if(password==null||target.lanAddress.isEmpty()){report("invalid");return;}
            startLan(target.lanAddress,false,()->join(profile,target,password));return;
        }
        restoreKey = null;
        JSONObject data = json("character", identity(profile), "room", target.id,
                "role", password == null ? "invader" : "ally");
        if(password!=null){if(lanMode)put(data,"proof",LanLobby.proof(target.id,password,lanChallenge));else put(data,"password",password);}
        invasionResultKey=null;
        command("join",data);
    }

    void leave() {
        if (room == null || wantLeave) return;
        history.end();
        restoreKey = null;
        wantLeave = true;
        error = null;
        room = null;
        members = Collections.emptyList();
        communication.resetRoom();
        clearLinks();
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
        return ready()&&room==null&&canUse(profile);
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
        if(lanMode||status!=Status.ONLINE||!relayDirectory.available())return;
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
            Link l=e.getValue();if(l.adaptive&&!l.assigned)requestRelay(e.getKey(),l.generation,null,false);
        }
    }
    private void requestRelay(String id,String link,String avoid,boolean renew){
        if(lanMode||!readyForCommand()||!match(id,link)||!links.get(id).adaptive)return;
        JSONObject data=json("to",id,"link",link);
        if(avoid!=null)put(data,"avoid",avoid);
        if(renew)put(data,"renew",true);
        send("relay_request",data);
    }
    @Override public void relayRequest(String id,String link,String avoid,boolean renew){
        main.post(()->{if(avoid!=null)probeRelays(false);requestRelay(id,link,avoid,renew);});
    }
    private void receiveRelay(JSONObject value){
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
                    JSONObject hello = json("type", "hello", "v", VERSION, "build", BuildConfig.VERSION_NAME, "communication", communication.hello(),"trickleIce",true,"commTrickle",true,"adaptiveRelay",1);
                    if (resume != null) put(hello, "resume", resume);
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
        relayDirectory.reset(null);
        developer.lock();
        clearNetwork();
        main.removeCallbacks(networkTick);
        ws.cancel();
        main.removeCallbacks(handshakeTimeout);
        main.removeCallbacks(requestTimeout);
        main.removeCallbacks(heartbeat);
        clearPresence();
        roomSnapshot = false;
        pendingPeerSignals.clear();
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
        developer.lock();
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
        clearNetwork();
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
            switch (type) {
                case "relay_assignment": receiveRelay(value); break;
                case "rooms": updateRooms(text, value.getJSONArray("rooms")); break;
                case "presence": updatePresence(value); break;
                case "session": updateSession(value); break;
                case "invasion_result": case "invasion_reward": break;
                case "network_stats": receiveNetworkStats(value); break;
                case "developer_state": developer.response(value.optInt("req"),value.optBoolean("authorized"),value.optInt("ttl"),value.optString("grant",null)); break;
                case "comm_signal": communication.receiveSignal(value); break;
                case "signal": {
                    String from = value.getString("from");
                    String link = value.getString("link");
                    if (peers != null && match(from, link))
                        peers.signal(from, link, value.getString("kind"), value.getString("sdp"));
                    break;
                }
                case "ok":
                case "error":
                    int ack=value.optInt("req");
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
        developer.lock();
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
        notifyMenu();
    }

    private void clearPresence() {
        onlinePlayers = normalPlayers = invaderPlayers = -1;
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

    private void updateRooms(String raw, JSONArray values) throws JSONException {
        if (raw.equals(lastDirectory)) return;
        List<Room> fresh = new ArrayList<>();
        for (int i = 0; i < values.length(); i++){
            Room candidate=new Room(values.getJSONObject(i));
            if(!candidate.worldInvasion||(worldInvasionSupported()&&candidate.compatible()&&!candidate.id.equals("world:"+self)))
                fresh.add(candidate);
        }
        lastDirectory = raw;
        rooms = fresh;
        notifyMenu();
    }

    private void updateSession(JSONObject value) throws JSONException {
        roomSnapshot = true;
        if (value.isNull("room")) {
            if(lanMode){
                if(lanPending!=null){Runnable pending=lanPending;lanPending=null;lanConnecting=false;pending.run();return;}
                stopLanSession("room_closed".equals(value.optString("reason"))?"room_closed":null);return;
            }
            history.end();
            restoreKey = null;
            if ("room_closed".equals(value.optString("reason")) && room != null) error = "room_closed";
                room = null;
            members = Collections.emptyList();
            wantLeave = false;
            communication.resetRoom();
            communication.syncOptions();
            clearLinks();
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
        boolean entered=room==null || !room.id.equals(nextRoom.id);
        if(entered)clearNetwork();
        room = nextRoom;
        if(entered && roomEntered!=null)roomEntered.run();
        JSONArray array = value.getJSONArray("members");
        List<Member> fresh = new ArrayList<>();
        for (int i = 0; i < array.length(); i++) fresh.add(new Member(array.getJSONObject(i)));
        members = fresh;
        for (Member member : members) if (member.id.equals(self)) {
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
                
                peers.close(id);
                ids.remove();
                retries.remove(id);
            }
        }
        for (Map.Entry<String, String> entry : active.entrySet()) {
            String id = entry.getKey(), generation = entry.getValue();
            if (match(id, generation)) continue;
            localNetwork.remove(id);roomNetwork.remove(id);
            Link next=new Link(generation);links.put(id,next);
            if (peers == null) peers = new MultiplayerPeers(context, this);
            Member remote=member(id);
            String mode=remote!=null&&!remote.transport.isEmpty()?remote.transport:room.transport;
            next.adaptive=!lanMode&&remote!=null&&remote.adaptiveRelay&&relayDirectory.available();
            peers.open(id, generation, host, next.adaptive?directIce:ice,remote!=null&&remote.trickleIce,mode,next.adaptive);
            if(next.adaptive){
                // Both players report on the same master socket; a guest may
                // request first. Server deduplicates simultaneous requests.
                probeRelays(false);
                main.postDelayed(()->{if(match(id,generation)&&!links.get(id).assigned)requestRelay(id,generation,null,false);},host?8000:6000);
            }
        }
    }

    private boolean match(String id, String generation) {
        Link link = links.get(id);
        return link != null && link.generation.equals(generation);
    }

    @Override public void signal(String id, String link, String kind, String sdp) {
        main.post(() -> {
            if (match(id, link) && readyForCommand()){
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
            if (state != MultiplayerPeers.State.CONNECTED) {localNetwork.remove(id);roomNetwork.remove(id);}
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
