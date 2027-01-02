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
    /** Up to four nonblocking private TCP connections on distinct local ports, mutually exclusive with UDP diagnostics. */
    public static synchronized long openTcp(byte[] peer,int localPort,int remotePort,boolean listener){
        requireLoaded();
        if(peer==null||peer.length!=4||localPort<1024||localPort>65535||remotePort<1024||remotePort>65535)
            throw new IllegalArgumentException("invalid TCP endpoint");
        return nativeOpenTcp(peer,localPort,remotePort,listener);
    }
    /** 0 pending, 1 connected, -1 terminal. */
    public static synchronized int pollTcp(long handle){requireLoaded();return nativePollTcp(handle);}
    private static void requireChunk(byte[] bytes,int offset,int length){
        if(bytes==null||offset<0||length<1||length>1182||length>bytes.length||offset>bytes.length-length)
            throw new IllegalArgumentException("invalid TCP chunk");
    }
    /** Positive bytes, zero would block, negative terminal (including EOF). */
    public static synchronized int sendTcp(long handle,byte[] bytes,int offset,int length){
        requireLoaded();requireChunk(bytes,offset,length);return nativeSendTcp(handle,bytes,offset,length);
    }
    public static synchronized int receiveTcp(long handle,byte[] bytes,int offset,int length){
        requireLoaded();requireChunk(bytes,offset,length);return nativeReceiveTcp(handle,bytes,offset,length);
    }
    public static synchronized void closeTcp(long handle){requireLoaded();nativeCloseTcp(handle);}
    private static native long nativeOpenTcp(byte[] peer,int localPort,int remotePort,boolean listener);
    private static native int nativePollTcp(long handle);
    private static native int nativeSendTcp(long handle,byte[] bytes,int offset,int length);
    private static native int nativeReceiveTcp(long handle,byte[] bytes,int offset,int length);
    private static native void nativeCloseTcp(long handle);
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

