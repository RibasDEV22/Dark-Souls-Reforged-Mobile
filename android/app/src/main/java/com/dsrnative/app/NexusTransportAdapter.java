package com.dsrnative.app;

import android.os.Handler;
import android.os.Looper;
import java.io.IOException;

/** Adapts an authenticated Nexus link to complete existing D7 frames.
 * Does not implement gameplay, ACKs, or retransmission.
 */
final class NexusTransportAdapter implements AutoCloseable {
    interface Link extends AutoCloseable {
        boolean ready();
        boolean offer(byte[] frame) throws Exception;
        byte[] poll() throws Exception;
        void close();
    }
    interface Events {
        void ready(boolean ready);
        void frame(byte[] frame);
        void failed(Exception cause);
    }
    private final Handler worker;
    private final Events events;
    private Link link;
    private boolean ready, closed;
    private final Runnable tick = this::poll;

    NexusTransportAdapter(Handler worker, Events events) {
        this.worker = worker;
        this.events = events;
    }
    private void checkWorker() {
        if (Looper.myLooper() != worker.getLooper())
            throw new IllegalStateException("Nexus transport worker required");
    }
    void attach(Link next) {
        checkWorker();
        if (closed || next == null || link != null)
            throw new IllegalStateException("Invalid Nexus link attachment");
        link = next;
        worker.post(tick);
    }
    boolean send(byte[] frame) {
        checkWorker();
        if (closed || !ready || link == null || !AdaptiveFrameWire.valid(frame)) return false;
        try { return link.offer(frame); }
        catch (Exception e) { fail(e); return false; }
    }
    private void poll() {
        checkWorker();
        if (closed || link == null) return;
        Link current = link;
        try {
            byte[] frame = current.poll();
            boolean next = current.ready();
            if (ready != next) {
                ready = next;
                events.ready(next);
            }
            if (closed || link != current) return;
            if (frame != null) {
                if (!ready || !AdaptiveFrameWire.valid(frame))
                    throw new IOException("Invalid Nexus D7 frame");
                events.frame(frame);
            }
            if (!closed && link == current) worker.postDelayed(tick, 10);
        } catch (Exception e) { fail(e); }
    }
    private void fail(Exception cause) {
        try { detach(); } finally { events.failed(cause); }
    }
    void detach() {
        checkWorker();
        worker.removeCallbacks(tick);
        Link old = link;
        link = null;
        boolean wasReady = ready;
        ready = false;
        try { if (old != null) old.close(); }
        finally { if (wasReady) events.ready(false); }
    }
    @Override public void close() {
        checkWorker();
        if (closed) return;
        closed = true;
        detach();
    }
}
