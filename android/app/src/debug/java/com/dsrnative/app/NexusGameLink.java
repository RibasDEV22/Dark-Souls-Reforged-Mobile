package com.dsrnative.app;

import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;

/** Optional SDK bridge binding. No SDK dependency in ordinary debug builds. */
final class NexusGameLink implements NexusTransportAdapter.Link {
    private final Object bridge;
    private final Method ready, offer, poll, close;
    private boolean closed;

    NexusGameLink(Object bridge) throws ReflectiveOperationException {
        Class<?> type = Class.forName("com.dsrnative.app.NexusGameBridge");
        if (!type.isInstance(bridge)) throw new IllegalArgumentException("Expected NexusGameBridge");
        this.bridge = bridge;
        ready = type.getDeclaredMethod("ready");
        offer = type.getDeclaredMethod("offer", byte[].class);
        poll = type.getDeclaredMethod("poll");
        close = type.getDeclaredMethod("close");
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
    }
}
