package com.dsrnative.app;

import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;

/** Optional SDK bridge binding. No SDK dependency in ordinary debug builds. */
final class NexusGameLink implements NexusTransportAdapter.Link {
    private final Object bridge;
    private final Method ready, offer, poll, close;
    private boolean closed;
    private Runnable onClosed;

    NexusGameLink(Object bridge) throws ReflectiveOperationException {
        Class<?> type = Class.forName("com.dsrnative.app.NexusGameBridge");
        if (!type.isInstance(bridge)) throw new IllegalArgumentException("Expected NexusGameBridge");
        this.bridge = bridge;
        ready = type.getDeclaredMethod("ready");
        offer = type.getDeclaredMethod("offer", byte[].class);
        poll = type.getDeclaredMethod("poll");
        close = type.getDeclaredMethod("close");
    }
    /** Prepare on a dedicated connection thread, then transfer ownership to peers. */
    static NexusGameLink prepare(byte[] peer, int localPort, int remotePort,
            NexusHandshake.Role role, NexusHandshake.Context context,
            Object lease, byte[] key, java.util.function.BooleanSupplier allowed) throws Exception {
        Object opened = null;
        try {
            Class<?> factory = Class.forName("com.dsrnative.app.NexusGameConnection");
            Class<?> leaseType = Class.forName("com.dsrnative.app.NexusRenewableLease");
            Method open = factory.getDeclaredMethod("open", byte[].class, int.class, int.class,
                    NexusHandshake.Role.class, NexusHandshake.Context.class, leaseType,
                    byte[].class, java.util.function.BooleanSupplier.class);
            opened = open.invoke(null, peer, localPort, remotePort, role, context, lease, key, allowed);
            NexusGameLink result = new NexusGameLink(opened);
            opened = null;
            return result;
        } finally {
            if (key != null) java.util.Arrays.fill(key, (byte) 0);
            if (opened != null) ((AutoCloseable) opened).close();
        }
    }

    /** Bound connection preparation independently by the reserved local port. */
    private static final java.util.Set<Integer> connecting = new java.util.HashSet<>();
    private static synchronized boolean reserve(int port) {
        return port>=1024&&port<=65535&&connecting.size()<4&&connecting.add(port);
    }
    private static synchronized void release(int port) { connecting.remove(port); }
    static boolean connect(MultiplayerPeers peers, String id, String generation,
            byte[] peer, int localPort, int remotePort, NexusHandshake.Role role,
            NexusHandshake.Context context, Object lease, byte[] key,
            java.util.function.BooleanSupplier allowed, Runnable failed) {
        return connectEpoch(peers,id,generation,peer,localPort,remotePort,role,context,lease,key,allowed,failed,null,null,null);
    }
    static boolean connectEpoch(MultiplayerPeers peers,String id,String generation,
            byte[] peer,int localPort,int remotePort,NexusHandshake.Role role,
            NexusHandshake.Context context,Object lease,byte[] key,
            java.util.function.BooleanSupplier allowed,Runnable failed,String epoch,String replaces,Runnable ready) {
        if (peers == null || id == null || generation == null || allowed == null ||
                peer == null || key == null || !reserve(localPort)) {
            if (key != null) java.util.Arrays.fill(key, (byte) 0);
            return false;
        }
        byte[] address = peer.clone();
        try {
            new Thread(() -> {
                NexusGameLink prepared = null;
                try {
                    prepared = prepare(address, localPort, remotePort, role, context, lease, key, allowed);
                    if (allowed.getAsBoolean()) {
                        prepared.onClosed=failed;
                        if(epoch==null)peers.adoptNexus(id, generation, prepared, allowed);
                        else peers.adoptNexusEpoch(id,generation,epoch,replaces,prepared,allowed,ready);
                        prepared = null;
                    }
                } catch (Exception | LinkageError e) {
                    android.util.Log.w("DSRNative", "Nexus connection preparation failed", e);
                    if(failed!=null)failed.run();
                } finally {
                    try { if (prepared != null) prepared.close(); }
                    finally {
                        java.util.Arrays.fill(key, (byte) 0);
                        release(localPort);
                    }
                }
            }, "DSRM-Nexus-Connect").start();
            return true;
        } catch (RuntimeException | Error e) {
            java.util.Arrays.fill(key, (byte) 0);
            release(localPort);
            throw e;
        }
    }

    private Object call(Method method, Object... args) throws Exception {
        try { return method.invoke(bridge, args); }
        catch (InvocationTargetException e) {
            Throwable cause = e.getCause();
            if (cause instanceof Exception) throw (Exception) cause;
            if (cause instanceof Error) throw (Error) cause;
            throw new IllegalStateException(cause);
        }
    }
    @Override public boolean ready() {
        if (closed) return false;
        try { return (Boolean) call(ready); }
        catch (Exception e) { throw new IllegalStateException(e); }
    }
    @Override public boolean offer(byte[] frame) throws Exception {
        return !closed && (Boolean) call(offer, (Object) frame);
    }
    @Override public byte[] poll() throws Exception {
        return closed ? null : (byte[]) call(poll);
    }
    @Override public void close() {
        if (closed) return;
        closed = true;
        try { call(close); }
        catch (Exception e) { throw new IllegalStateException(e); }
        finally { if(onClosed!=null)onClosed.run(); }
    }
}
