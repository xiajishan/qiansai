#pragma once

#include <functional>

namespace webrtc {

enum class CallState {
    IDLE,
    CONNECTING,
    CONNECTED,
    DISCONNECTED,
};

class WebRTCCall {
public:
    static WebRTCCall &instance();

    /** Init audio codec hardware (called once at boot). */
    void init();

    /** Join a room and build media pipeline. Returns false on failure. */
    bool joinRoom(const char *room_url, const char *room_id);

    /** Send doorbell RING to center. */
    void sendRing();

    /** Leave room and release WebRTC resources. */
    void stop();
    void query();
    const char *roomId() const { return m_room_id; }

    using StateCallback = std::function<void(CallState)>;
    void setStateCallback(StateCallback cb) { m_state_cb = cb; }
    void notifyState(CallState state);

private:
    WebRTCCall() = default;
    bool buildMedia();

    char m_room_id[32] = {};
    StateCallback m_state_cb;
    bool m_media_built = false;
};

} // namespace webrtc
