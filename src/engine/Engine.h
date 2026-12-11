#pragma once

#include "core/AppClassifier.h"
#include "core/AppIdentity.h"
#include "core/DesktopEntries.h"
#include "core/Ducking.h"
#include "core/MicFilters.h"
#include "core/Model.h"
#include "engine/MixPlan.h"
#include "engine/NodeSpecs.h"
#include "pw/MeterBank.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <optional>

namespace rostrum::pw {
class PwContext;
struct Graph;
struct Node;
struct Port;
}

namespace rostrum::engine {

struct AppStream
{
    uint32_t nodeId = 0;
    StreamProps props;
    AppIdentity identity;
    QString busId;          // effective bus, empty if unassigned
    AppKey ruleKey;         // the rule that placed it, if any
    bool sessionOnly = false; // placed by a "this launch only" assignment
    bool automatic = false;   // placed by what Rostrum recognised, not by the user
    Classification detected;  // what Rostrum recognised, whether or not it placed it
    QString detectedName;     // e.g. the Steam game's name, empty if none
    bool skipped = false;     // the user took it off its automatic bus
    QStringList iconNames;    // theme icon names or absolute paths, best first
    double volume = 1.0;
    bool muted = false;
    // Where the app really plays when another program moved it off its bus (for example
    // "Easy Effects Sink"); empty while it plays into its bus, or has no bus.
    QString divertedTo;
};

// An app recording the mic, for the mic filter app list.
struct MicApp
{
    uint32_t nodeId = 0;
    AppIdentity identity;
    QStringList iconNames;
    micfx::AppChoice choice = micfx::AppChoice::Default;
    bool excludedByDefault = false; // an audio tool or recorder: the untouched mic unless chosen
    bool filtered = false;          // records the filtered mic, or the chat mic while Studio Voice runs
    QString recordsFrom;            // another program's source it was moved to, empty if none
};

// The device Rostrum links for headphones (sink) or the mic: the saved node.name if present,
// otherwise the system default, otherwise the highest priority.session. With `fallback` off, a
// saved device that is missing resolves to nothing. An empty `saved` always follows the default.
// Rostrum nodes are never candidates.
//
// For Bluetooth, `btAddress` (api.bluez5.address) matches when node.name changed after a reconnect
// or profile flip. Among headphone sinks, A2DP and LE Audio (BAP) beat headset mode. With an empty
// `saved` (follow default), the system default wins over the address; the address is only tried
// when the default is missing.
const pw::Node *resolveDevice(const pw::Graph &graph, const QString &saved, const QString &systemDefault,
                              bool sink, bool fallback, const QString &btAddress = QString());

// Playback buses whose destination is Stream only (not the mic). Used for the Mixer Bluetooth hint.
QStringList streamOnlyPlaybackBusNames(const Scene &scene);

// Owns the desired Rostrum graph for the current scene and reconciles PipeWire toward it
// whenever either side changes. The engine never deletes the scene because a device vanished.
class Engine : public QObject
{
    Q_OBJECT
public:
    explicit Engine(pw::PwContext *pw, QObject *parent = nullptr);

    pw::PwContext *pw() const { return m_pw; }

    const Scene &scene() const { return m_scene; }
    // fade: ramp bus and master levels over sceneFadeMs() instead of jumping. The scene takes the
    // new values at once; the ramp is session-only and never saved. The mic is never faded.
    void setScene(const Scene &scene, bool fade = false);
    void setSceneFadeMs(int ms);
    int sceneFadeMs() const { return m_sceneFadeMs; }
    bool fading() const { return !m_fades.isEmpty(); }
    // The fader position being sent to a bus or master node mid-fade, if it is fading.
    std::optional<double> fadingPosition(const QString &nodeName) const;
    // An undo or redo step on the live scene: unlike setScene, solo stays on buses that remain,
    // structure changes are announced so they persist, and it never fades. Holds and ducking
    // carry on untouched.
    void restoreScene(const Scene &scene);

    // Node creation is opt-in: the wizard (or a completed first run) turns it on.
    bool mixEnabled() const { return m_mixEnabled; }
    void createMix();
    void rebuildMix();
    void destroyMix(); // removes every node Rostrum created; used by rebuild and teardown
    bool mixReady() const; // every desired node exists in the graph
    QString mixError() const { return m_mixError; }

    // Levels: these change the live scene and make it dirty until saved.
    // A playback bus: both levels. The mic: its gain.
    void setBusVolume(const QString &id, double volume);
    // One level of a playback bus; a linked bus moves the other level by the same amount.
    void setBusMixVolume(const QString &id, Mix mix, double volume);
    // Both levels by the same amount, linked or not (the Compact View fader).
    void setBusMixVolumeTogether(const QString &id, Mix mix, double volume);
    // One level of a playback bus, never the other, linked or not (deck side keys).
    void setBusMixVolumeAlone(const QString &id, Mix mix, double volume);
    void setBusLinked(const QString &id, bool linked);
    void setBusMuted(const QString &id, bool muted);
    void setBusBalance(const QString &id, double balance); // playback buses; -1 left .. 1 right
    void setBusDestination(const QString &id, Destination d);
    void setBusVod(const QString &id, bool on);
    // The bus's voice chat destination. Refused, returning false, on the mic, on a bus that
    // receives Voice (voice chat would hear itself) and on a bus that is not in the scene.
    // Turning it on also switches it back on live (clears chatMuted).
    bool setBusChat(const QString &id, bool on);
    // The live switch: mutes the bus's chat send only, so no app is moved.
    void setBusChatMuted(const QString &id, bool muted);
    void setBusChatVolume(const QString &id, double position); // fader position, 0..1
    void setMasterPhones(double volume);
    void setMasterPhonesMuted(bool muted);
    void setMasterStream(double volume);
    void setMasterStreamMuted(bool muted);
    void setMicMuted(bool muted);
    bool micMuted() const;
    void setSidetoneEnabled(bool on); // the mic destination's Phones half
    bool sidetoneEnabled() const;
    void setSidetoneVolume(double volume);
    static constexpr double kDefaultSidetoneVolume = 0.5; // fader position used when turned on at zero

    // Solo is session-only. It is applied as an effective mute and never stored in the scene.
    void setSolo(const QString &id, bool soloed);
    bool isSoloed(const QString &id) const { return m_soloed.contains(id); }
    bool anySolo() const { return !m_soloed.isEmpty(); }
    bool dimmedBySolo(const QString &id) const;
    void clearSolo();

    // Holds from hotkeys and remote control are session-only too: they change what is sent to
    // PipeWire, never the scene. An explicit mic or Stream choice ends a hold that contradicts it.
    void setPushToTalk(bool held); // mic live while held
    void setPushToMute(bool held); // mic muted while held; wins over push to talk
    void setPanic(bool on);        // mic and Stream master muted until turned off, across scene switches
    bool pushToTalk() const { return m_pushToTalk; }
    bool pushToMute() const { return m_pushToMute; }
    bool panic() const { return m_panicMic || m_panicStream; }
    bool effectiveMicMuted() const;
    bool effectiveStreamMuted() const;
    // Drops every hold and sends the scene's own mutes now, so quitting leaves the mix as saved.
    void releaseHolds();

    // Structure: persisted right away by the app without saving fader moves.
    QString addBus(const QString &name, const QString &color = QString());
    bool removeBus(const QString &id);
    void renameBus(const QString &id, const QString &name);
    void recolorBus(const QString &id, const QString &color);
    QString duplicateBus(const QString &id);
    bool canAddBus() const { return m_scene.buses.size() < kMaxBuses; }

    // Devices. Empty name = follow the system default.
    void setHeadphoneDevice(const QString &nodeName);
    void setHeadphonesBtAddress(const QString &address);
    void setMicDevice(const QString &nodeName);
    void setMicBtAddress(const QString &address);
    QString headphoneDevice() const { return m_headphones; }
    QString headphonesBtAddress() const { return m_headphonesBtAddress; }
    QString micDevice() const { return m_micDevice; }
    QString micBtAddress() const { return m_micBtAddress; }
    QString resolvedSinkName() const;
    QString resolvedSourceName() const;
    bool headphonesMissing() const;
    bool micMissing() const;
    // Resolved BlueZ headphone sink stayed in PipeWire ERROR for ~2s.
    bool headphonesTransportUnhealthy() const { return m_headphonesTransportUnhealthy; }
    bool hasMic() const { return !resolvedSourceName().isEmpty(); }
    // Off by default: while the saved mic is unplugged, rostrum.mic stays unlinked and muted.
    // On: another mic stands in, the way headphones fall back. Never rewrites the saved mic.
    void setMicFallback(bool on);
    bool micFallback() const { return m_micFallback; }
    bool micSilenced() const; // the saved mic is missing and nothing stands in for it
    // The mute of the mic Rostrum captures (the chosen one, the default, or the one standing in),
    // as PipeWire reports it: set by another mixer or the desktop's mic-mute key, never by Rostrum.
    // False while no mic is captured, so a missing mic is not reported as a muted one.
    bool micDeviceMuted() const;
    // Friendly label for the saved device while it is unplugged; empty when nothing is missing.
    QString missingMicLabel() const;
    QString missingHeadphonesLabel() const;
    // Both headphone channels carry L+R at half level, by linking each side into both. Off by default.
    void setMonoHeadphones(bool on);
    bool monoHeadphones() const { return m_monoHeadphones; }

    // Auto-ducking: while the trigger is heard, the target buses are turned down. Applied as a
    // multiplier when volumes are sent; the scene never changes. Its meter streams exist only
    // while ducking is on (a mic trigger keeps the desktop's mic indicator lit).
    void setDucking(const ducking::Settings &settings);
    const ducking::Settings &ducking() const { return m_ducking; }
    bool isDucked(const QString &busId) const; // a target bus, turned down right now
    bool isDuckTarget(const QString &busId) const;
    // On quit: ends ducking and any scene fade, sending every bus its scene level, so nothing is
    // left turned down. Returns whether anything was sent.
    bool releaseTransientLevels();

    // Apps
    QList<AppStream> appStreams() const;
    // Icons for a saved rule's app while it is not running, from the app menu, best first.
    QStringList ruleIconCandidates(const AppRule &rule) const;
    // always = true writes a rule into the scene; false places the app for this launch only.
    void assignApp(const AppKey &key, const QString &busId, bool always);
    void unassignApp(const AppKey &key);
    void unassignStream(uint32_t nodeId);
    // Moves a stream another program took off its bus back onto it.
    void reclaimStream(uint32_t nodeId);
    void setAppVolume(const AppKey &key, double volume);
    double appVolume(const AppKey &key) const;
    // Saved in the app's rule like its volume; for apps without a rule, until Rostrum quits.
    void setAppMuted(const AppKey &key, bool muted);
    bool appMuted(const AppKey &key) const;
    // On quit: unmutes the streams Rostrum muted, so quitting never leaves an app silent. Saved
    // mutes apply again at the next start. Returns whether anything was sent.
    bool releaseAppMutes();
    void removeRule(const AppKey &key);
    void editRule(const AppKey &oldKey, const AppKey &newKey);
    void setRuleLabel(const AppKey &key, const QString &label);
    // Unit tests only: where process facts are read from instead of /proc.
    void testingSetProcRoot(const QString &root);

    // Automatic assignment: recognised apps go to the bus whose autoCategory matches, below
    // "this launch only" choices and rules. Taking an app off its automatic bus skips it from
    // then on, until the user assigns it again or forgets the skips.
    void setAutoAssign(bool on);
    bool autoAssign() const { return m_autoAssign; }
    void setAutoSkip(const QStringList &keys);
    QStringList autoSkip() const;
    void forgetAutoSkip();
    void setBusAutoCategory(const QString &busId, AppCategory category);

    // Mic filters run in the PipeWire daemon: the mic feeds rostrum.micfx, which feeds the stream
    // mic, sidetone and rostrum.filtered, the virtual mic apps are moved to. The hardware mic and
    // the system default are never changed, and everything lingers if Rostrum quits.
    void setMicFilters(const micfx::Settings &settings);
    const micfx::Settings &micFilters() const { return m_micFx; }
    // The plugin PipeWire loads; empty with `error` set when there is none.
    void setMicFilterPlugin(const QString &path, bool denoise, const QString &error);
    bool micFiltersHaveDenoise() const { return m_fxDenoise; }
    // Why mic filters cannot run on this system, empty when they can.
    QString micFiltersUnavailable() const;
    // Separate Headphones and Stream levels are in use: PipeWire has spa-node-factory and every
    // send got its ports. Otherwise each bus has one level (its Stream level) for both mixes.
    bool perMixLevels() const;
    QString perMixUnavailable() const; // why not, as a sentence; empty while the sends are in use
    enum class MicFxState { Off, Starting, Active, Failed };
    MicFxState micFiltersState() const;
    QString micFilterError() const { return m_fxError; }
    QList<MicApp> micApps() const;
    void setMicAppChoice(const AppKey &key, micfx::AppChoice choice);
    // The node the mic meter and ducking read: the filtered mic while filters run, else the mic.
    QString micMeterNode() const;

    // Rostrum Chat Mic (rostrum.chatmic): the filtered mic's voice plus the chat sends of the buses
    // that go to voice chat. Wanted while any saved scene has such a bus; the app decides that.
    // It is created while the mix runs with per-mix levels, and lingers like every node.
    void setChatMicWanted(bool on);
    bool chatMicWanted() const { return m_chatMicWanted; }
    // The owned chat mic (the oldest, if a create race left two), whether or not it is in use.
    const pw::Node *chatMicNode() const;
    QStringList chatBlockedBusNames() const;
    bool chatBlocked(const QString &busId) const { return m_chatBlocked.contains(busId); } // chat send muted to break a loop
    // Apps that play on a bus with voice chat on and also record the chat mic (display names).
    QStringList chatLoopApps() const { return m_chatLoopApps; }
    // In use: it has its ports and the filtered mic is linked into it, so apps moved to it hear
    // the voice.
    bool chatMicActive() const;
    // Why voice chat cannot be used (it needs per-mix levels), as a sentence; empty when it can.
    QString chatUnavailable() const;

Q_SIGNALS:
    void sceneChanged();
    void structureChanged(); // bus list, names, colors or rules changed: persist without saving faders
    void mixStateChanged();
    void perMixLevelsChanged();
    void appsChanged();
    void levelsChanged();
    void soloChanged();
    void devicesChanged();
    void missingMicLabelChanged();
    void missingHeadphonesLabelChanged();
    void headphonesLost(const QString &description);
    void headphonesRestored();
    void micLost(const QString &description);
    void micRestored();
    void autoSkipChanged();
    void duckedChanged();
    void micFiltersChanged();      // the settings changed (app choices, or switched off by Rostrum)
    void micFiltersStateChanged(); // running, starting, failed
    // PipeWire went down twice right after the filters loaded, so Rostrum switched them off.
    void micFiltersTripped(const QString &reason);
    void chatLoopChanged(); // chatLoopApps() changed
    void chatMicChanged(); // chatMicActive() or chatUnavailable() changed
    void micDeviceMutedChanged();

protected:
    void scheduleReconcile();
    virtual void reconcile();
    void reconcileNodes();
    void reconcileRoutes();
    void reconcileLinks();
    void reconcileVolumes();
    void reconcileDevices();
    void publishMissingLabels(); // emit missing*LabelChanged when the QML-facing strings change
    bool phonesCrossLinked() const; // headphone links that carry one side into the other
    using Level = FadeLevel;
    QHash<QString, Level> fadeLevels(const Scene &scene, bool withSolo) const; // by node name
    std::optional<Level> fadingLevel(const QString &nodeName) const;
    void cancelFade(const QString &nodeName);
    void cancelLevelFades(const Bus &b); // the bus node and its sends
    void setMixLevels(const QString &id, Mix mix, double volume, bool together);
    void fadeTick();
    void reconcileDucking();
    void reconcileMicFx();
    uint32_t micFxForceQuantum() const; // node.force-quantum for rostrum.micfx, 0 for none
    void reconcileMicRoutes();
    void updateChatLoop(); // fills m_chatBlocked; emits chatLoopChanged when chatLoopApps() changed
    void reconcileChatMic();
    // The chat mic should exist: the mix runs, it is wanted and per-mix levels are in use.
    bool chatMicNeeded() const;
    void updateChatMic(); // emits chatMicChanged when chatMicActive() or chatUnavailable() changed
    void updateMicDeviceMuted(); // emits micDeviceMutedChanged when micDeviceMuted() changed
    // Look at the volumes again in `ms`, unless a look is already due sooner.
    void recheckVolumesIn(qint64 ms);
    void applyMicFxControls(const pw::Node &fx);
    void micFxConnectionChanged();
    bool micFxWanted() const;
    bool micFxRunning() const;            // wanted, and this run sent the graph to the node
    bool micFxReleaseHeld() const;        // filters off, apps still on filtered: keep the processed feed
    const pw::Node *micFxNode() const;    // processing node with both port sides, if usable
    const pw::Node *filteredNode() const; // owned rostrum.filtered, whether or not micfx DSP is running
    const pw::Node *appsMic() const;      // the mic apps record: saved mic if present, else the default
    void setMicFxState(MicFxState state, const QString &error = QString());
    void duckTick();
    QString duckTriggerBus() const; // the voice bus that triggers, if the trigger includes it
    void levelChanged();
    const pw::Node *resolveSink() const;
    const pw::Node *resolveSource() const;
    bool isOwnStream(const pw::Node &n) const;
    StreamProps propsOf(const pw::Node &n) const;
    // The program a Java playback stream's process runs, as a Java rule matches it; cached.
    QString javaProgramOf(const pw::Node &n) const;
    // The older rule for every Java app (by binary, or by the name OpenAL Soft gives) that places
    // the running Java app `key`, which has no rule of its own; null if none.
    const AppRule *olderJavaRule(const AppKey &key) const;
    struct JavaLookup
    {
        QString signature; // serial, pid, binary and Flatpak id it was read for
        QString program;   // rule match (known name, or the raw program)
        QString raw;       // command-line program before known-name normalisation
    };
    struct Placement
    {
        QString busId;
        AppKey ruleKey;
        bool session = false;
        bool automatic = false;
    };
    struct Recognised
    {
        QString signature; // the props it was computed from; a change recomputes it
        AppFacts facts;
        Classification detected;
        QString skipKey; // "steam:<id>" for Steam games, else the app key
    };
    const Recognised &recognise(const pw::Node &n, const StreamProps &props, const AppIdentity &id) const;
    Placement place(const pw::Node &n, const StreamProps &props, const AppIdentity &id) const;
    bool isRostrumTarget(const QString &target) const;
    bool isPlainTarget(const QString &target) const;
    void skipAuto(const AppKey &key, bool skip);
    // The node a stream's ports are linked to that is not `expected`, if any.
    const pw::Node *divertedNode(const pw::Node &stream, uint32_t expected, bool output) const;
    QString describeTarget(const QString &target) const;
    const pw::Node *nodeNamed(const QString &target) const; // by serial or node.name
    static bool isEffectsNode(const pw::Node *n);           // Easy Effects' virtual sink or source

    // A program that moves every new stream to itself (Easy Effects does, by default) races
    // Rostrum when an app starts. A move away this soon after Rostrum's is taken back, a few
    // times per stream; later moves are the user's and are left alone.
    static constexpr qint64 kReclaimWindowMs = 5000;
    static constexpr int kMaxReclaims = 3;
    struct Routed
    {
        QString busId;
        QString previousTarget; // metadata target.object before Rostrum moved it, empty if none
        QString requested;      // the bus serial Rostrum last asked for
        QElapsedTimer since;    // when Rostrum first asked for `requested`
        int reclaims = 0;
    };
    QHash<uint32_t, Routed> m_routed;
    QHash<QString, QString> m_sessionAssign;    // AppKey string -> bus id
    QHash<QString, double> m_sessionVolume;      // AppKey string -> volume for apps without a rule
    QHash<QString, bool> m_sessionMuted;         // AppKey string -> mute for apps without a rule
    QHash<QString, QElapsedTimer> m_sessionSeen; // AppKey string -> last time a stream was present
    QHash<uint32_t, double> m_appliedStreamVolume;
    QHash<uint32_t, bool> m_appliedStreamMute;
    QSet<QString> m_seenThisSession;
    bool m_autoAssign = true;
    QSet<QString> m_autoSkip; // lower-case skip keys
    mutable QHash<uint32_t, Recognised> m_recognised;
    mutable QHash<uint32_t, JavaLookup> m_javaPrograms;
    mutable DesktopIndex m_desktop;
    QString m_procRoot = QStringLiteral("/proc");

    QSet<QString> m_soloed;
    bool m_pushToTalk = false;
    bool m_pushToMute = false;
    bool m_panicMic = false;
    bool m_panicStream = false;
    void holdsChanged();
    QString m_headphones;
    QString m_headphonesBtAddress;
    QString m_micDevice;
    QString m_micBtAddress;
    QString m_lastSinkDescription;
    bool m_headphonesWereMissing = false;
    bool m_headphonesTransportUnhealthy = false;
    QElapsedTimer m_headphonesErrorSince;
    QString m_lastSourceDescription;
    bool m_micWasMissing = false;
    QString m_publishedMissingMicLabel;
    QString m_publishedMissingHeadphonesLabel;
    bool m_micFallback = false;
    bool m_monoHeadphones = false;
    bool m_phonesCrossLinkWanted = false;
    QString m_devicesSignature;
    QHash<QString, QElapsedTimer> m_pendingLinks; // "out:in" port pairs being created
    struct SentVolume
    {
        QList<float> volumes; // linear, one per channel or one for all
        bool mute = false;
        QElapsedTimer when;
    };
    QHash<uint32_t, SentVolume> m_sentVolume;
    // Due while a node differs from what Rostrum sent less than a second ago, so the scene is put
    // back once the second is up even if PipeWire reports nothing more. Idle otherwise.
    QTimer m_volumeRecheck;
    bool m_micDeviceMuted = false; // last value micDeviceMutedChanged reported
    struct Fade
    {
        Level from;
        Level to;
    };
    QHash<QString, Fade> m_fades; // node name -> ramp; all share one clock
    QElapsedTimer m_fadeClock;
    int m_fadeLength = 0;
    int m_sceneFadeMs = 0;
    QTimer m_fadeTimer;
    ducking::Settings m_ducking;
    ducking::Envelope m_duckEnvelope;
    pw::MeterBank m_duckMeters;
    QTimer m_duckTimer;
    QElapsedTimer m_duckClock;
    QString m_duckMicNode;   // hardware mic being metered, empty when the mic is not live
    QString m_duckVoiceNode; // voice bus being metered
    double m_duckGainSent = 1.0;
    bool m_levelsReleased = false; // quitting: ducking and fades stay off
    micfx::Settings m_micFx;
    QString m_fxPlugin;
    QString m_fxPluginError;
    bool m_fxDenoise = false;
    MicFxState m_fxState = MicFxState::Off;
    QString m_fxError;
    bool m_fxFailed = false;          // did not start; cleared by switching filters on again or a new plugin
    QTimer m_fxTimer;                 // re-checks while the node or graph is starting
    uint32_t m_fxConfigured = 0;      // node PortConfig was sent to
    uint32_t m_fxGraphNode = 0;       // node the graph was loaded into this session
    QString m_fxGraphJson;            // the graph's layout (plugin path, denoise)
    QElapsedTimer m_fxGraphClock;     // since the graph was last sent
    QList<micfx::Control> m_fxGraphControls; // the values in that graph
    QElapsedTimer m_fxMissingClock;   // running without reporting the graph since
    bool m_fxVerified = false;        // the node reported the graph's controls since it was sent
    int m_fxStrikes = 0;              // PipeWire losses right after a graph load
    // Since the filter node last began running with the graph sent, which is when PipeWire builds
    // it and runs the plugin. Invalid while the node is idle: a resend then loads nothing.
    QElapsedTimer m_fxBuildClock;
    struct SentControl
    {
        float value = 0.0f;
        QElapsedTimer when;
    };
    QHash<QString, SentControl> m_fxSent;
    struct MicRouted
    {
        QString previousTarget; // metadata target.object before Rostrum moved it, empty if none
        QString requested;      // the filtered or chat mic's serial Rostrum asked for
        QElapsedTimer since;
        int reclaims = 0;
        bool chat = false; // `requested` is the chat mic's
    };
    QHash<uint32_t, MicRouted> m_micRouted;
    struct MicRecognised
    {
        QString signature;
        AppIdentity identity;
        QStringList iconNames;
        bool excluded = false;
    };
    const MicRecognised &recogniseCapture(const pw::Node &n) const;
    bool isMicCapture(const pw::Node &n) const;
    bool linked(uint32_t outNode, uint32_t inNode) const;
    mutable QHash<uint32_t, MicRecognised> m_micRecognised;
    QHash<uint32_t, QElapsedTimer> m_micFirstSeen;
    // Turning filters off points apps back at the mic before the filter nodes go, so no app
    // records a node that is being removed. Streams pointed back, until the nodes are gone:
    QSet<uint32_t> m_micReleased;
    QElapsedTimer m_fxReleaseClock; // since removing the filter nodes was first held back
    bool micStreamsOnFilter(const QList<const pw::Node *> &filterNodes) const;
    bool m_feedHandoffWait = false; // a backstop reconcile is queued while one feed into filtered is torn down
    bool m_chatMicWanted = false;
    // Once it is no longer wanted, apps are moved off the chat mic before it goes. Since removing it
    // was first held back:
    QElapsedTimer m_chatReleaseClock;
    // Since the chat mic was wanted and present but not in use (its ports or the filtered link
    // dropped). Apps already on it stay until it is in use again, or this exceeds kChatMicReleaseMs.
    QElapsedTimer m_chatInactiveClock;
    bool m_chatActiveReported = false;
    QString m_chatReason;
    // Buses whose chat send is muted because an app on them also records the chat mic (it would
    // hear itself).
    QSet<QString> m_chatBlocked;
    QStringList m_chatLoopApps;

    bool isOwnedNode(const pw::Node &n) const;
    // The mix runs each playback bus through a Headphones and a Stream send node.
    bool perMixActive() const;
    void checkSendPorts(); // falls back to one level per bus when a send has no ports in time
    void updatePerMixLevels(); // emits perMixLevelsChanged when perMixLevels() or the reason changed
    void destroyOnce(uint32_t id);
    // Everything remembered about a node is keyed by its registry ID, which PipeWire hands to the
    // next object once the node goes (a browser replacing its stream gets the same ID back in one
    // burst, before any reconciliation). Forget it all when the node is removed, and whenever a
    // stream shows up under a known ID with a different object.serial. Ports share that ID pool.
    void forgetNode(uint32_t id);
    void checkNodeSerial(const pw::Node &n);
    void checkPortSerial(const pw::Port &p);
    void dropPendingLinksFor(uint32_t portId);
    void metadataReset();
    void connectionChanged();
    QHash<uint32_t, QString> m_nodeSerial;
    QHash<uint32_t, QString> m_portSerial;

    pw::PwContext *m_pw = nullptr;
    Scene m_scene;
    bool m_mixEnabled = false;
    bool m_reportedReady = false;
    QString m_mixError;
    bool m_mixErrorFromLink = false; // m_mixError came from a failed link create
    bool m_reconcilePending = false;
    QHash<QString, QElapsedTimer> m_pendingCreate;
    QSet<uint32_t> m_sendsConfigured; // send nodes this run has put into DSP mode
    QHash<QString, QElapsedTimer> m_sendWaiting; // wanted sends without ports, since first wanted
    QString m_sendFailure; // set when a send never got ports; cleared by rebuildMix() or a retry
    bool m_perMixReported = false;
    QString m_perMixReason;
    QSet<uint32_t> m_pendingDestroy;
    QElapsedTimer m_mixRequested;
};

} // namespace rostrum::engine
