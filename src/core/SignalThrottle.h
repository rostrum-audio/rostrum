#pragma once

#include <functional>
#include <optional>
#include <utility>

namespace rostrum {

// Sends a state at most once per window, on both edges. Leading edge: a change while no window is
// open is sent at once and opens the window. Trailing edge: changes while the window is open are
// gathered, and when it ends the latest state is sent (opening the next window). A state equal to
// the last one sent is never sent, and the window timer runs only after a send, never while idle.
//
// The caller owns the timer: startWindow() starts it (single-shot), and its timeout calls
// windowEnded(). DBusControl uses one per D-Bus change signal, with a 50 ms QTimer.
template<typename State> class SignalThrottle
{
public:
    struct Hooks
    {
        std::function<State()> read;             // the current state
        std::function<void(const State &)> send; // emit it
        std::function<void()> startWindow;       // start the window timer
    };

    explicit SignalThrottle(Hooks hooks) : m_hooks(std::move(hooks)) {}

    // Takes the current state as already sent, sending nothing.
    void prime() { m_sent = m_hooks.read(); }

    // Something the state is read from may have changed.
    void changed()
    {
        if (m_open) {
            m_pending = true;
            return;
        }
        sendIfChanged();
    }

    void windowEnded()
    {
        m_open = false;
        if (std::exchange(m_pending, false)) {
            sendIfChanged();
        }
    }

    bool windowOpen() const { return m_open; }

private:
    void sendIfChanged()
    {
        State now = m_hooks.read();
        if (m_sent && *m_sent == now) {
            return;
        }
        m_sent = std::move(now);
        m_hooks.send(*m_sent);
        m_open = true;
        m_hooks.startWindow();
    }

    Hooks m_hooks;
    std::optional<State> m_sent;
    bool m_open = false;
    bool m_pending = false;
};

} // namespace rostrum
