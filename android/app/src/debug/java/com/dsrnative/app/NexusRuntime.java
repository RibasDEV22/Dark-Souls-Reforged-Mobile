package com.dsrnative.app;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import java.io.File;

/** Process-wide lifecycle for the optional private game SDK.
 * All calls and callbacks run on the supplied multiplayer worker.
 * Native shutdown is terminal: reconnect peers without stopping the node.
 */
final class NexusRuntime {
    enum State { NEW, JOINING, READY, FAILED, CLOSED }
    interface Listener { void changed(State state); }
    private static NexusRuntime owner;
    private final Handler worker;
    private final Listener listener;
    private final File identity;
    private State state = State.NEW;
    static final class Identity {
        final String ipv4, node;
        Identity(String ipv4,long node){this.ipv4=ipv4;this.node=String.format(java.util.Locale.ROOT,"%010x",node);}
    }
    private volatile Identity identitySnapshot;
    Identity snapshot(){return identitySnapshot;}
    private boolean started;
    private long deadline;
    private String ipv4;
    private long nodeId;
    private final Runnable tick = this::poll;

    NexusRuntime(Context context, Handler worker, Listener listener) {
        this.worker = worker;
        this.listener = listener;
        identity = new File(context.getNoBackupFilesDir(), "nexus-game");
    }
    private void checkWorker() {
        if (Looper.myLooper() != worker.getLooper())
            throw new IllegalStateException("Nexus worker required");
    }
    private void change(State next) {
        if(next!=State.READY)identitySnapshot=null;
        if (state != next) { state = next; listener.changed(next); }
    }
    State state() { checkWorker(); return state; }
    String ipv4() { checkWorker(); return state == State.READY ? ipv4 : null; }
    long nodeId() { checkWorker(); return state == State.READY ? nodeId : 0; }

    // Reflection keeps ordinary debug builds independent of optional SDK sources.
    private Class<?> bridge;
    private Object invoke(String name, Class<?>[] types, Object... args) throws ReflectiveOperationException {
        return bridge.getMethod(name, types).invoke(null, args);
    }
    private Object invoke(String name) throws ReflectiveOperationException {
        return invoke(name, new Class<?>[0]);
    }
    void start(String network) {
        checkWorker();
        if (state != State.NEW) throw new IllegalStateException("Nexus already started");
        if (!BuildConfig.NEXUS_SDK_INCLUDED || network == null ||
                !network.matches("[0-9a-fA-F]{16}") || network.equals("0000000000000000")) {
            change(State.FAILED); return;
        }
        synchronized (NexusRuntime.class) {
            if (owner != null) { change(State.FAILED); return; }
            owner = this;
        }
        try {
            if (!identity.isDirectory() && !identity.mkdirs())
                throw new IllegalStateException("Cannot create Nexus identity directory");
            bridge = Class.forName("com.dsrnative.nexus.NativeNode");
            invoke("load");
            started = true;
            int result = (Integer) invoke("start", new Class<?>[]{String.class, String.class},
                    identity.getAbsolutePath(), network);
            if (result < 0) { fail(); return; }
            deadline = SystemClock.elapsedRealtime() + 90000;
            change(State.JOINING);
            poll();
        } catch (ReflectiveOperationException | RuntimeException | LinkageError e) { fail(); }
    }
    private void poll() {
        checkWorker();
        if (state != State.JOINING && state != State.READY) return;
        try {
            int result = (Integer) invoke("poll");
            if (result < 0 || result == 4) { fail(); return; }
            if (result == 3) {
                ipv4 = (String) invoke("virtualIpv4");
                nodeId = (Long) invoke("publicNodeId");
                if (ipv4 != null && !ipv4.isEmpty() && nodeId != 0) {
                    identitySnapshot=new Identity(ipv4,nodeId);change(State.READY);
                }
                else if (state == State.READY) {
                    deadline = SystemClock.elapsedRealtime() + 90000;
                    change(State.JOINING);
                }
            } else if (state == State.READY) {
                deadline = SystemClock.elapsedRealtime() + 90000;
                change(State.JOINING);
            }
            if (state == State.JOINING && SystemClock.elapsedRealtime() >= deadline) {
                fail(); return;
            }
            if (state == State.JOINING || state == State.READY) worker.postDelayed(tick, 250);
        } catch (ReflectiveOperationException | RuntimeException | LinkageError e) { fail(); }
    }
    private void stopNative() {
        worker.removeCallbacks(tick);
        ipv4 = null; nodeId = 0;
        if (started) {
            started = false;
            try { invoke("shutdown"); }
            catch (ReflectiveOperationException | RuntimeException | LinkageError ignored) {}
        }
        // Do not release owner: native shutdown cannot be restarted in this process.
    }
    private void fail() { stopNative(); change(State.FAILED); }
    void close() { checkWorker(); stopNative(); change(State.CLOSED); }
}
