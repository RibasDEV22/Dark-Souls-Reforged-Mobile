package com.dsrnative.nexus;

import java.nio.charset.StandardCharsets;

/** Experimental standalone JNI bridge. Not part of the game APK.
 * Invoke from one dedicated worker, never the Android UI thread.
 * Native state is process-global; do not mix with other libzt users.
 */
public final class NativeNode {
    public static final int FAILED=-1, NEW=0, STARTING=1, JOINING=2, READY=3, CLOSED=4;
    private static boolean loaded;
    private NativeNode() {}

    public static synchronized void load() {
        if (!loaded) {
            System.loadLibrary("nexus_jni");
            loaded=true;
        }
    }
    private static void requireLoaded() {
        if (!loaded) throw new IllegalStateException("load bridge explicitly first");
    }
    public static synchronized int start(String privateDirectory, String networkHex) {
        requireLoaded();
        if (privateDirectory==null || !privateDirectory.startsWith("/") ||
            privateDirectory.indexOf(0)>=0 || networkHex==null ||
            !networkHex.matches("[0-9a-fA-F]{16}"))
            throw new IllegalArgumentException("invalid private network configuration");
        long network=Long.parseUnsignedLong(networkHex,16);
        byte[] path=privateDirectory.getBytes(StandardCharsets.UTF_8);
        if (network==0 || path.length>4095) throw new IllegalArgumentException("invalid configuration");
        return nativeStart(path,network);
    }
    /** Poll periodically on worker; no sleeps or callback crossings in JNI. */
    public static synchronized int poll() { requireLoaded(); return nativePoll(); }
    /** Returns only public node identifier, or zero when not available. */
    public static synchronized long publicNodeId() { requireLoaded(); return nativeNodeId(); }
    public static synchronized String virtualIpv4() { requireLoaded(); return nativeIpv4(); }
    /** Terminal for this process. A dedicated diagnostic process may be restarted. */
    public static synchronized void shutdown() { requireLoaded(); nativeShutdown(); }

    private static native int nativeStart(byte[] path,long network);
    private static native int nativePoll();
    private static native long nativeNodeId();
    private static native String nativeIpv4();
    private static native void nativeShutdown();
}
