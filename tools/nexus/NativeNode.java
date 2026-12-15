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

    /** One connected private IPv4 UDP socket per diagnostic node. No DNS or OS socket fallback. */
    public static synchronized long openUdp(byte[] peer, int localPort, int remotePort) {
        requireLoaded();
        if (peer == null || peer.length != 4 || localPort < 1 || localPort > 65535 ||
                remotePort < 1 || remotePort > 65535) throw new IllegalArgumentException("invalid endpoint");
        return nativeOpenUdp(peer, localPort, remotePort);
    }
    public static synchronized int sendUdp(long handle, byte[] packet) {
        requireLoaded();
        if (packet == null || packet.length < 28 || packet.length > 1180)
            throw new IllegalArgumentException("invalid datagram");
        return nativeSendUdp(handle, packet);
    }
    /** Positive = received, zero = no usable datagram, negative = terminal link error. */
    public static synchronized int receiveUdp(long handle, byte[] buffer) {
        requireLoaded();
        if (buffer == null || buffer.length != 1181)
            throw new IllegalArgumentException("receive buffer must include oversize sentinel");
        return nativeReceiveUdp(handle, buffer);
    }
    public static synchronized void closeUdp(long handle) { requireLoaded(); nativeCloseUdp(handle); }
    /** Native node signs only the validated identity proof transcript; no key export. */
    public static synchronized byte[] signIdentityChallenge(byte[] transcript) {
        requireLoaded();
        if (transcript == null || transcript.length != 97) throw new IllegalArgumentException("invalid identity transcript");
        return nativeSignIdentityChallenge(transcript);
    }
    private static native byte[] nativeSignIdentityChallenge(byte[] transcript);
    private static native long nativeOpenUdp(byte[] peer, int localPort, int remotePort);
    private static native int nativeSendUdp(long handle, byte[] packet);
    private static native int nativeReceiveUdp(long handle, byte[] buffer);
    private static native void nativeCloseUdp(long handle);

    private static native int nativeStart(byte[] path,long network);
    private static native int nativePoll();
    private static native long nativeNodeId();
    private static native String nativeIpv4();
    private static native void nativeShutdown();
}

