package com.dsrnative.app;

import java.util.Arrays;

/** Composes the existing authenticated transport primitives.
 * Caller must validate the master grant and supply its bound context and lease.
 * Opening is blocking and must run outside UI and gameplay workers.
 */
final class NexusGameConnection {
    private NexusGameConnection() {}

    static NexusGameBridge open(byte[] peer, int localPort, int remotePort,
            NexusHandshake.Role role, NexusHandshake.Context context,
            NexusRenewableLease lease, byte[] sharedKey,
            java.util.function.BooleanSupplier allowed) throws Exception {
        NexusTcpLink.Stream stream = null;
        NexusTcpLink link = null;
        try {
            if (role == null || context == null || lease == null ||
                    sharedKey == null || sharedKey.length != 32 || allowed == null)
                throw new IllegalArgumentException("Missing authorized Nexus connection parameters");
            lease.check();
            if (!allowed.getAsBoolean()) throw new java.io.IOException("Nexus connection cancelled");
            stream = NexusTcpLink.openNative(peer, localPort, remotePort,
                    role == NexusHandshake.Role.HOST, lease.deadline(), allowed);
            lease.check();
            if (!allowed.getAsBoolean()) throw new java.io.IOException("Nexus connection cancelled");
            NexusTcpLink.Stream owned = stream;
            stream = null; // openRenewable consumes stream and key on failure too
            link = NexusTcpLink.openRenewable(owned, sharedKey, context, role, lease);
            NexusGameBridge bridge = NexusGameBridge.open(link);
            link = null;
            return bridge;
        } finally {
            if (sharedKey != null) Arrays.fill(sharedKey, (byte) 0);
            if (link != null) link.close();
            if (stream != null) stream.close();
        }
    }
}
