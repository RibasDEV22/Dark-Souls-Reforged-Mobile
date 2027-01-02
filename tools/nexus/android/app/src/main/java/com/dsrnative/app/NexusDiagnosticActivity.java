package com.dsrnative.app;

import android.app.Activity;
import android.os.Bundle;
import android.system.Os;
import android.text.InputType;
import android.view.WindowManager;
import android.widget.*;
import com.dsrnative.nexus.NativeNode;
import java.io.File;
import java.util.Arrays;
import java.util.Base64;
import java.util.concurrent.atomic.AtomicBoolean;

/** Private test-only app: no game code, no login/control API, no input from intents. */
public final class NexusDiagnosticActivity extends Activity {
    private LinearLayout form;
    private EditText network, endpoint, localPort, remotePort, context, secret, serverUrl, roomId, roomPassword;
    private RadioButton host;
    private TextView status;
    private Button start, identityStart, roomStart, tcpStart, gameStart, renewStart;
    private final AtomicBoolean stop = new AtomicBoolean();
    private volatile boolean destroyed;
    private static final byte[] PAYLOAD = {'N','X',1};

    @Override public void onCreate(Bundle saved) {
        super.onCreate(saved);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        ScrollView scroll = new ScrollView(this);
        form = new LinearLayout(this); form.setOrientation(LinearLayout.VERTICAL);
        int pad = (int)(16*getResources().getDisplayMetrics().density);
        form.setPadding(pad,pad,pad,pad); scroll.addView(form); setContentView(scroll);
        label("Private Nexus diagnostic — only two explicitly approved test devices. This is not game multiplayer.");
        network = field("Private network ID (16 hex)",false);
        serverUrl=field("Trusted isolated diagnostic WSS URL (/v1/lobby)",false);
        identityStart=new Button(this); identityStart.setText("Test controller identity proof"); form.addView(identityStart);
        identityStart.setOnClickListener(v -> beginIdentity());
        roomId=field("Diagnostic room ID (guest only)",false);
        roomPassword=field("Private test room password",true);
        roomStart=new Button(this); roomStart.setText("Test authenticated room + UDP");
        form.addView(roomStart);roomStart.setOnClickListener(v -> beginRoom(false,false,false));
        tcpStart=new Button(this);tcpStart.setText("Test authenticated room + TCP");
        form.addView(tcpStart);tcpStart.setOnClickListener(v -> beginRoom(true,false,false));
        gameStart=new Button(this);gameStart.setText("Test authenticated TCP game-frame bridge");
        form.addView(gameStart);gameStart.setOnClickListener(v -> beginRoom(true,true,false));
        renewStart=new Button(this);renewStart.setText("Test renewable TCP game-frame session");
        form.addView(renewStart);renewStart.setOnClickListener(v -> beginRoom(true,true,true));
        endpoint = field("Other device's assigned private IPv4",false);
        localPort = field("Local UDP/TCP port",false);
        remotePort = field("Peer UDP port",false);
        context = field("Room / link / host / guest / host nonce / guest nonce (six lines)",false);
        context.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        context.setSingleLine(false); context.setMinLines(6);
        secret = field("Fresh test grant key (base64url, 32 bytes)",true);
        RadioGroup roles = new RadioGroup(this);
        host = new RadioButton(this); host.setText("Host"); host.setId(1);
        RadioButton guest = new RadioButton(this); guest.setText("Guest"); guest.setId(2);
        roles.addView(host); roles.addView(guest); roles.check(1); form.addView(roles);
        start = new Button(this); start.setText("Start private test"); form.addView(start);
        start.setOnClickListener(v -> begin());
        Button cancel = new Button(this); cancel.setText("Stop"); form.addView(cancel);
        cancel.setOnClickListener(v -> stop.set(true));
        status = label("Enter the same fresh test grant context on both devices, with opposite roles. No input is saved.");
    }
    private TextView label(String s) {
        TextView view = new TextView(this); view.setText(s); form.addView(view); return view;
    }
    private EditText field(String hint, boolean password) {
        EditText view=new EditText(this); view.setHint(hint); view.setSaveEnabled(false);
        view.setImportantForAutofill(android.view.View.IMPORTANT_FOR_AUTOFILL_NO);
        view.setInputType(InputType.TYPE_CLASS_TEXT | (password ? InputType.TYPE_TEXT_VARIATION_PASSWORD :
                InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS));
        form.addView(view); return view;
    }
    private static byte[] ipv4(String value) {
        String[] pieces=value.split("\\.",-1);
        if(pieces.length!=4) throw new IllegalArgumentException();
        byte[] b=new byte[4];
        for(int i=0;i<4;i++) {
            if(!pieces[i].matches("0|[1-9][0-9]{0,2}")) throw new IllegalArgumentException();
            int n=Integer.parseInt(pieces[i]); if(n>255) throw new IllegalArgumentException(); b[i]=(byte)n;
        }
        int a=b[0]&255, c=b[1]&255;
        if(!(a==10 || a==172 && c>=16 && c<=31 || a==192 && c==168)) throw new IllegalArgumentException();
        return b;
    }
    private void begin() {
        byte[] key=null;
        try {
            String networkId=network.getText().toString().trim();
            if(!networkId.matches("[0-9a-fA-F]{16}") || networkId.equals("0000000000000000")) throw new IllegalArgumentException();
            byte[] peer=ipv4(endpoint.getText().toString().trim());
            int local=Integer.parseInt(localPort.getText().toString().trim()),
                remote=Integer.parseInt(remotePort.getText().toString().trim());
            if(local<1 || local>65535 || remote<1 || remote>65535) throw new IllegalArgumentException();
            String[] ctx=context.getText().toString().split("\\r?\\n",-1);
            if(ctx.length!=6) throw new IllegalArgumentException();
            NexusHandshake.Context grant=new NexusHandshake.Context(ctx[0],ctx[1],ctx[2],ctx[3],ctx[4],ctx[5]);
            String encoded=secret.getText().toString();
            key=Base64.getUrlDecoder().decode(encoded);
            if(key.length!=32 || !Base64.getUrlEncoder().withoutPadding().encodeToString(key).equals(encoded))
                throw new IllegalArgumentException();
            secret.getText().clear();
            NexusHandshake.Role role=host.isChecked()?NexusHandshake.Role.HOST:NexusHandshake.Role.GUEST;
            start.setEnabled(false); identityStart.setEnabled(false); roomStart.setEnabled(false);tcpStart.setEnabled(false);gameStart.setEnabled(false);renewStart.setEnabled(false);
            stop.set(false);
            byte[] transfer=key; key=null;
            new Thread(() -> runTest(networkId,peer,local,remote,grant,role,transfer),"nexus-worker").start();
        } catch (RuntimeException e) { update("Invalid test configuration; check the input fields."); }
        finally { if(key!=null) Arrays.fill(key,(byte)0); }
    }
    private void beginIdentity() {
        try {
            String id=network.getText().toString().trim().toLowerCase(java.util.Locale.ROOT);
            if(!id.matches("[0-9a-f]{16}") || id.equals("0000000000000000")) throw new IllegalArgumentException();
            String url=NexusIdentityDiagnostic.validateUrl(serverUrl.getText().toString().trim());
            secret.getText().clear();
            start.setEnabled(false); identityStart.setEnabled(false); roomStart.setEnabled(false);tcpStart.setEnabled(false);gameStart.setEnabled(false);renewStart.setEnabled(false); stop.set(false);
            new Thread(() -> runIdentity(id,url),"nexus-identity-worker").start();
        } catch(RuntimeException e) { update("Enter the private network ID and trusted WSS diagnostic endpoint."); }
    }
    private void beginRoom(boolean tcp,boolean gameFrames,boolean renewable) {
        try {
            if(android.os.Build.VERSION.SDK_INT<33){update("Room diagnostic requires Android 13 or later (XDH).");return;}
            String id=network.getText().toString().trim().toLowerCase(java.util.Locale.ROOT);
            if(!id.matches("[0-9a-f]{16}")||id.equals("0000000000000000"))throw new IllegalArgumentException();
            String url=NexusIdentityDiagnostic.validateUrl(serverUrl.getText().toString().trim());
            String room=roomId.getText().toString().trim(),password=roomPassword.getText().toString();
            boolean isHost=host.isChecked();
            int port=Integer.parseInt(localPort.getText().toString().trim());
            if(port<1024||port>65535||password.length()<4||password.length()>64||
                    (!isHost&&!room.matches("[0-9a-f-]{36}")))throw new IllegalArgumentException();
            roomPassword.getText().clear();secret.getText().clear();
            start.setEnabled(false);identityStart.setEnabled(false);roomStart.setEnabled(false);tcpStart.setEnabled(false);gameStart.setEnabled(false);renewStart.setEnabled(false);stop.set(false);
            new Thread(() -> runRoom(id,url,isHost,room,password,port,tcp,gameFrames,renewable),"nexus-room-worker").start();
        }catch(RuntimeException e){update("Enter trusted WSS URL, network, test room password, local port, and room ID for guest.");}
    }
    private void runRoom(String id,String url,boolean isHost,String room,String password,int port,boolean tcp,boolean gameFrames,boolean renewable){
        boolean loaded=false;
        try{
            NativeNode.load();loaded=true;
            if(awaitNode(id)!=NativeNode.READY||stop.get()){update("Network unavailable or stopped. Restart process before retry.");return;}
            long node=NativeNode.publicNodeId();
            if(node==0)throw new IllegalStateException();
            NexusRoomDiagnostic.run(url,id,String.format(java.util.Locale.ROOT,"%010x",node),isHost,room,password,port,tcp,gameFrames,renewable,stop,this::update);
        }catch(Exception|LinkageError e){update("Room diagnostic failed, revoked or timed out. Restart process before retry. No credentials logged.");}
        finally{if(loaded)NativeNode.shutdown();}
    }
    private int awaitNode(String id) throws Exception {
        File directory=new File(getNoBackupFilesDir(),"nexus-identity");
        if(!directory.isDirectory() && !directory.mkdir()) throw new IllegalStateException();
        Os.chmod(directory.getAbsolutePath(),0700);
        int state=NativeNode.start(directory.getAbsolutePath(),id);
        while(!stop.get() && (state==NativeNode.STARTING || state==NativeNode.JOINING)) {
            long node=NativeNode.publicNodeId();
            update(node==0?"Connecting node…":"Public node ID: "+String.format(java.util.Locale.ROOT,"%010x",node)+" — waiting for private network approval");
            Thread.sleep(150); state=NativeNode.poll();
        }
        return state;
    }
    private void runIdentity(String id,String url) {
        boolean loaded=false;
        try {
            NativeNode.load(); loaded=true;
            if(awaitNode(id)!=NativeNode.READY || stop.get()) {update("Network unavailable or stopped. Restart app process before retry.");return;}
            long node=NativeNode.publicNodeId();
            if(node==0) throw new IllegalStateException();
            update("Private network ready. Proving node identity to the diagnostic server…");
            long remaining=new NexusIdentityDiagnostic().run(url,id,String.format(java.util.Locale.ROOT,"%010x",node),stop);
            update("Native identity proof and fresh controller recheck passed ("+remaining+" ms remained). Diagnostic socket closed; no gameplay grant issued.");
        } catch(Exception | LinkageError e) {update("Identity proof failed, disconnected, or diagnostics disabled. No credentials logged.");}
        finally {if(loaded) NativeNode.shutdown();}
    }
    private void update(String message) { runOnUiThread(() -> { if(!destroyed) status.setText(message); }); }

    private void runTest(String id,byte[] peer,int local,int remote,NexusHandshake.Context grant,NexusHandshake.Role role,byte[] key) {
        boolean loaded=false;
        try {
            NativeNode.load(); loaded=true;
            int state=awaitNode(id);
            if(stop.get()) { update("Stopped."); return; }
            if(state!=NativeNode.READY) { update("Network unavailable. Check controller approval, then restart the app process."); return; }
            String address=NativeNode.virtualIpv4();
            update("Private IPv4: "+address+" — waiting for authenticated peer");
            try(var link=NexusDatagramLink.open(NexusDatagramLink.openNative(peer,local,remote),key,grant,role)) {
                int[] counts=new int[4];
                long started=System.nanoTime(), next=started, lastStatus=started-500_000_000L;
                int kind=1;
                while(!stop.get() && System.nanoTime()-started<45_000_000_000L) {
                    if(NativeNode.poll()!=NativeNode.READY) throw new IllegalStateException();
                    var packet=link.poll();
                    if(packet!=null && packet.kind>=1 && packet.kind<=3 && Arrays.equals(packet.payload,PAYLOAD)) counts[packet.kind]++;
                    long now=System.nanoTime();
                    if(link.isReady() && now-next>=0) {
                        if(link.send(kind,PAYLOAD)) kind=kind%3+1;
                        next=now+250_000_000L;
                    }
                    if(now-lastStatus>=500_000_000L) {
                        update("IPv4: "+address+" | "+(link.isReady()?"Peer proof passed":"Awaiting peer proof")+
                                "\nReceived gameplay / voice / text test frames: "+counts[1]+" / "+counts[2]+" / "+counts[3]);
                        lastStatus=now;
                    }
                    Thread.sleep(20);
                }
                update("Test ended. Received gameplay / voice / text: "+counts[1]+" / "+counts[2]+" / "+counts[3]+
                        "\n"+(counts[1]>0 && counts[2]>0 && counts[3]>0?"All frame types received. Verify both devices.":"Incomplete test.")+
                        "\nRestart the app process before another test with a fresh grant.");
            }
        } catch(Exception | LinkageError e) { update("Diagnostic failed or disconnected; restart the app process. No credentials logged."); }
        finally {
            Arrays.fill(key,(byte)0);
            if(loaded) NativeNode.shutdown();
        }
    }
    @Override public void onDestroy() { destroyed=true; stop.set(true); super.onDestroy(); }
}
