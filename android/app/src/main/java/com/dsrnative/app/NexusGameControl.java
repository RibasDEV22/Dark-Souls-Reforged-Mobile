package com.dsrnative.app;

import android.content.Context;
import android.os.Handler;
import org.json.JSONObject;

/** Release-safe interface; implementation is present only in the optional private SDK source set. */
interface NexusGameControl {
    interface Sender { boolean send(JSONObject frame); }
    static NexusGameControl create(Context context, Handler main, Sender sender) {
        if (!BuildConfig.NEXUS_SDK_INCLUDED ||
                android.os.Build.VERSION.SDK_INT < 33 ||
                !BuildConfig.MULTIPLAYER_URL.startsWith("wss://")) return null;
        try {
            return (NexusGameControl) Class.forName("com.dsrnative.app.PrivateNexusGameControl")
                    .getDeclaredConstructor(Context.class, Handler.class, Sender.class)
                    .newInstance(context, main, sender);
        } catch (ReflectiveOperationException | RuntimeException | LinkageError e) {
            android.util.Log.w("DSRNative", "Private Nexus control unavailable", e);
            return null;
        }
    }
    boolean configureNetwork(String advertised);
    String enrollmentStatus();
    void update(String room,String self,java.util.Map<String,String> generationsByPeer,boolean host,MultiplayerPeers peers,boolean multi,boolean rotation);
    void receive(JSONObject frame);
    void reset();
}
