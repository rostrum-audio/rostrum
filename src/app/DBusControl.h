#pragma once

#include "core/SignalThrottle.h"

#include <QDBusConnection>
#include <QDBusContext>
#include <QHash>
#include <QList>
#include <QMetaType>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

class QDBusArgument;
class QDBusServiceWatcher;

namespace rostrum {
struct Scene;
}

namespace rostrum::app {

class AppController;

struct BusInfo
{
    QString id;
    QString name;
    double position = 0.0;
    bool muted = false;
};
using BusInfoList = QList<BusInfo>;

// ListBusLevels: both levels of each fader. The mic and the masters have one level, repeated, and
// no destination.
struct BusLevels
{
    QString id;
    QString name;
    double stream = 0.0;
    double phones = 0.0;
    bool muted = false;
    QString destination; // "both", "stream", "phones", or empty
    bool operator==(const BusLevels &) const = default;
};
using BusLevelsList = QList<BusLevels>;

// ListBusChat: the voice chat send of each playback bus that may have one.
struct BusChat
{
    QString id;
    bool chat = false;  // the destination is set up
    bool muted = false; // and switched off live
    double volume = 0.0;
    bool operator==(const BusChat &) const = default;
};
using BusChatList = QList<BusChat>;

struct ActionInfo
{
    QString id;
    QString label;
};
using ActionInfoList = QList<ActionInfo>;

QDBusArgument &operator<<(QDBusArgument &arg, const BusInfo &b);
const QDBusArgument &operator>>(const QDBusArgument &arg, BusInfo &b);
QDBusArgument &operator<<(QDBusArgument &arg, const BusLevels &b);
const QDBusArgument &operator>>(const QDBusArgument &arg, BusLevels &b);
QDBusArgument &operator<<(QDBusArgument &arg, const BusChat &b);
const QDBusArgument &operator>>(const QDBusArgument &arg, BusChat &b);
QDBusArgument &operator<<(QDBusArgument &arg, const ActionInfo &a);
const QDBusArgument &operator>>(const QDBusArgument &arg, ActionInfo &a);

// dev.getrostrum.Rostrum1 at /dev/getrostrum/Rostrum/Control, described in data/dev.getrostrum.Rostrum1.xml.
// The command line and scripts (Stream Deck, KDE Connect, keyboard daemons) drive the running
// instance through it. Calls never open a dialog: a scene switch happens at once, and with
// auto-save off unsaved fader moves are dropped, as the Switch button in the dialog would.
class DBusControl : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "dev.getrostrum.Rostrum1")
    Q_PROPERTY(bool MicMuted READ micMuted)
    Q_PROPERTY(bool MicDeviceMuted READ micDeviceMuted)
    Q_PROPERTY(bool StreamMuted READ streamMuted)
    Q_PROPERTY(bool Panic READ panic)
    Q_PROPERTY(QString CurrentScene READ currentScene)
    Q_PROPERTY(bool Connected READ connected)
    Q_PROPERTY(bool MicFilters READ micFilters)
    Q_PROPERTY(bool PerMixLevels READ perMixLevels)
    Q_PROPERTY(bool ChatMic READ chatMic)

public:
    // An error to send back, or to print when the command line runs in this process.
    struct Error
    {
        QString name; // empty = no error
        QString message;
        explicit operator bool() const { return !name.isEmpty(); }
    };

    explicit DBusControl(AppController *app, QObject *parent = nullptr);
    ~DBusControl() override;

    bool registerOn(QDBusConnection bus);

    bool micMuted() const;
    bool micDeviceMuted() const; // the captured mic muted outside Rostrum (Engine::micDeviceMuted)
    bool streamMuted() const;
    bool panic() const;
    QString currentScene() const;
    bool connected() const;
    bool micFilters() const;
    // False only when Rostrum knows this system has one level per bus. Before PipeWire connects
    // nothing is known, and nothing is applied either.
    bool perMixLevels() const;
    bool chatMic() const; // Rostrum Chat Mic is in use

    Error triggerAction(const QString &id);
    Error switchScene(const QString &name);
    Error setBusVolume(const QString &busId, double position);
    Error setBusMuted(const QString &busId, bool muted);
    Error toggleBusMuted(const QString &busId);
    // Moves a level from where it is. "stream" or "phones" moves only that level, even on a linked
    // bus; "both" moves both by the same amount. *position is the new level (Stream for "both").
    Error stepBusVolume(const QString &busText, const QString &mix, double delta, double *position);
    // Takes a playback bus off one mix or puts it back, never changing the other (remote::toggledInMix).
    // "chat" sets up voice chat on the first call and then switches it off and on, moving no app.
    Error toggleBusInMix(const QString &busText, const QString &mix);
    void setMicMuted(bool muted);
    void toggleMicMute();
    void setMicFilters(bool on);
    // Stream and Headphones masters, the mic, then the playback buses, as saved in `scene`.
    static BusInfoList busesOf(const Scene &scene);
    BusInfoList buses() const; // the live scene, with holds and panic applied
    BusLevelsList busLevels() const; // buses() with both levels and the destination
    BusChatList busChat() const;     // playback buses that may go to voice chat
    ActionInfoList actionList() const;

public Q_SLOTS:
    void TriggerAction(const QString &id);
    void PressAction(const QString &id);
    void ReleaseAction(const QString &id);
    void SwitchScene(const QString &name);
    void SetBusVolume(const QString &busId, double position);
    void SetBusMuted(const QString &busId, bool muted);
    void ToggleBusMuted(const QString &busId);
    double StepBusVolume(const QString &busId, const QString &mix, double delta);
    void ToggleBusInMix(const QString &busId, const QString &mix);
    void SetMicMuted(bool muted);
    void ToggleMicMute();
    void SetMicFilters(bool on);
    QStringList ListScenes();
    rostrum::app::BusInfoList ListBuses();
    rostrum::app::BusLevelsList ListBusLevels();
    rostrum::app::BusChatList ListBusChat();
    rostrum::app::ActionInfoList ListActions();

Q_SIGNALS:
    // Every row of ListBusLevels / ListBusChat when one changes, at most one of each every 50 ms
    // (SignalThrottle: the first change at once, the latest when the window ends).
    Q_SCRIPTABLE void BusLevelsChanged(const rostrum::app::BusLevelsList &buses);
    Q_SCRIPTABLE void BusChatChanged(const rostrum::app::BusChatList &buses);

private:
    void reply(const Error &e);
    QString resolveBus(const QString &text) const;
    Error checkKnown(const QString &id) const;
    void releaseHoldsOf(const QString &service);
    void publishChanges();

    AppController *m_app = nullptr;
    QDBusConnection m_bus;
    QDBusServiceWatcher *m_watcher = nullptr;
    QHash<QString, QSet<QString>> m_holds; // caller's unique name -> hold actions it pressed
    QVariantMap m_published;
    QTimer m_levelsWindow;
    QTimer m_chatWindow;
    SignalThrottle<BusLevelsList> m_levelsSignal;
    SignalThrottle<BusChatList> m_chatSignal;
};

} // namespace rostrum::app

Q_DECLARE_METATYPE(rostrum::app::BusInfo)
Q_DECLARE_METATYPE(rostrum::app::BusLevels)
Q_DECLARE_METATYPE(rostrum::app::BusChat)
Q_DECLARE_METATYPE(rostrum::app::ActionInfo)
