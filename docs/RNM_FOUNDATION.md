# RNM foundation — launcher-only experimental branch

No in-game multiplayer. Rooms, global/LAN signaling, adaptive relay, WebRTC, chat/voice, developer access and history remain. Native game networking stays offline. Lobby admission no longer calls old warp/save preparation. No legacy gameplay messages are consumed or generated. Legacy JNI entry points are inert compatibility methods; no hooks, native memory writes, or gameplay polling. Local pickup notifications retain their original observation path. Invasion gameplay and rewards are unavailable pending native RNM. Legacy policy headers/tests remain as reference where build dependencies exist. Do not distribute as a production release or merge into main before device regression testing.

Next: confirm native session lifecycle and define a private transport adapter. No proprietary game files are included.
