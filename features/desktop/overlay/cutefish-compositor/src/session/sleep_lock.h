// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#pragma once

#include <functional>

#include "base/dbus.h"
#include "base/timer.h"
#include "session/session_state.h"

namespace cutefish::session {
class SessionController;

// A logind delay inhibitor holds sleep back until the lock is on every output, so
// waking never shows the desktop.
class SleepLock : public SessionObserver
{
public:
    // The system bus when no connection is given.
    explicit SleepLock(SessionController *session, base::dbus::Connection *bus = nullptr);
    SleepLock(const SleepLock &) = delete;
    SleepLock &operator=(const SleepLock &) = delete;
    ~SleepLock() override;

    // The login screen has nothing to lock and only prepares for sleep.
    bool start(bool locks = true);

    bool holdsInhibitor() const { return m_inhibitor.isValid(); }

    // Ends this session so the login screen (the MacShell greeter) shows again.
    // Used for every lock request in a MacShell greeter build (power button,
    // lock shortcuts, ScreenSaver Lock, idle lock, wake from display-off): the
    // session is not kept behind Cutefish's own lock screen. The session ends
    // itself through cutefish-session so its process exits cleanly and SDDM
    // restarts its greeter; logind Terminate is the fallback.
    // Returns false when the session cannot be asked; the built-in lock screen
    // then takes over.
    // onFailed runs when the request fails, so the caller can fall back to the
    // built-in lock screen.
    bool endSessionToGreeter(const std::function<void()> &onFailed = {});

    void onSessionStateChanged(SessionState state) override;

private:
    void prepareForSleep(bool sleeping);
    void inhibit();
    void releaseWhenLocked();
    void updateLockedHint(SessionState state);

    SessionController *m_session;
    base::dbus::Connection *m_bus;
    base::dbus::Proxy m_manager;
    base::dbus::Proxy m_logindSession;
    base::dbus::Proxy m_sessionService;
    base::dbus::Match m_prepareForSleep;
    base::dbus::PendingCall m_inhibiting;
    base::dbus::PendingCall m_endingCall;
    base::dbus::UnixFd m_inhibitor;
    // Not from inside the controller's own state change.
    base::Timer m_relock;
    bool m_sleeping = false;
    bool m_lockedHint = false;
    bool m_started = false;
    bool m_locks = true;
    bool m_ending = false;
};
} // namespace cutefish::session
