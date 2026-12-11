#pragma once

#include "pw/Graph.h"

#include <QMap>
#include <QObject>
#include <QPair>
#include <QString>

#include <memory>

struct pw_thread_loop;
struct pw_core;

namespace rostrum::pw {

// Owns the PipeWire connection on a pw_thread_loop and mirrors the registry on the Qt thread.
// All public methods are called from the Qt thread; commands take the loop lock internally.
class PwContext : public QObject
{
    Q_OBJECT
public:
    enum class State { Idle, Connecting, Ready, Failed };
    Q_ENUM(State)

    explicit PwContext(QObject *parent = nullptr);
    ~PwContext() override;

    // Connects and enumerates. Returns false (and sets errorString) if PipeWire is unreachable.
    bool start();
    void stop();

    State state() const;
    QString errorString() const;
    int errorCode() const; // errno from the last failed connect, 0 otherwise
    QString serverVersion() const;
    QString libraryVersion() const;
    QString wireplumberVersion() const;
    bool hasWirePlumber() const;

    const Graph &graph() const;
    QString defaultSinkName() const;
    QString defaultSourceName() const;
    QString metadataValue(uint32_t subject, const QString &key) const;
    // An entry of the daemon's "settings" metadata (clock.min-quantum and so on), read only.
    // Empty when it is not set or the daemon has no such metadata.
    QString settingValue(const QString &key) const;

    // Creates a support.null-audio-sink adapter node in the daemon with the given properties.
    void createNullNode(const QMap<QString, QString> &props);
    // Creates a bare SPA node (props must carry factory.name) through spa-node-factory. It has
    // no ports until setPortConfig.
    void createSpaNode(const QMap<QString, QString> &props);
    // Puts a node's input or output side in DSP mode with this many channels (1 = MONO, 2 = FL FR).
    void setPortConfig(uint32_t nodeId, bool output, int channels);
    // Sets entries of a node's Props "params" struct. Values may be bool, numbers or strings.
    void setNodeParams(uint32_t nodeId, const QList<QPair<QString, QVariant>> &params);
    void destroyObject(uint32_t id);
    // Removes a link only if, on the PipeWire thread, the ID still names a link with this
    // object.serial (empty: any link). PipeWire hands a removed object's ID to the next object at
    // once, and that thread hears of it before the graph() copy does. Returns whether it was sent.
    bool destroyLink(uint32_t id, const QString &serial);
    void createLink(uint32_t outPort, uint32_t inPort);
    void setNodeVolume(uint32_t nodeId, float linear, bool mute);
    void setNodeVolumes(uint32_t nodeId, const QList<float> &perChannel, bool mute); // the last repeats
    void setNodeVolume(uint32_t nodeId, float linear); // leaves mute alone
    void setNodeMute(uint32_t nodeId, bool mute);      // leaves volume alone
    // Sets a Device's SPA_PARAM_Profile by EnumProfile index (Bluetooth A2DP/BAP switch).
    // Returns false if the device is unknown or there is no daemon connection.
    bool setDeviceProfile(uint32_t deviceId, uint32_t profileIndex, bool save = true);
    // Blocks until the daemon has handled every request sent so far, or the timeout passes.
    bool roundtrip(int timeoutMs);
    // Both return false, and send nothing, while there is no "default" metadata (WirePlumber is
    // not running or is restarting).
    bool setMetadata(uint32_t subject, const QString &key, const QString &type, const QString &value);
    bool clearMetadata(uint32_t subject, const QString &key);

    pw_thread_loop *threadLoop() const;
    pw_core *core() const;

    // Unit tests only: install a stand-in graph without a daemon. Refuses if connected.
    void testingInstallGraph(const Graph &graph, State state = State::Ready);
    // Unit tests only: override defaults after testingInstallGraph. Refuses if connected.
    void testingSetDefaults(const QString &sink, const QString &source);
    // Unit tests only: the object IDs destroyObject() or destroyLink() was asked to remove while there
    // is no daemon.
    QList<uint32_t> testingDestroyRequests() const;
    // Unit tests only: the node IDs a volume or mute was sent to while there is no daemon, in order.
    QList<uint32_t> testingVolumeRequests() const;
    // Unit tests only: the node IDs setNodeParams was asked to update while there is no daemon, in order.
    QList<uint32_t> testingParamRequests() const;
    // Unit tests only: clearMetadata subject/key pairs while there is no daemon, in order.
    QList<QPair<uint32_t, QString>> testingMetadataClears() const;
    // Unit tests only: the links the PipeWire thread would know of while there is no daemon, when
    // they differ from the installed graph (events graph() has not seen yet). Refuses if connected.
    void testingSetLoopLinks(const QHash<uint32_t, Link> &links);
    // Unit tests only: set or, with an empty value, clear a "settings" metadata entry. Refuses if
    // connected.
    void testingSetSetting(const QString &key, const QString &value);

Q_SIGNALS:
    void stateChanged();
    void aboutToStop(); // the loop and core are still valid; drop streams created on them
    void graphChanged(); // coalesced, at most once per event-loop turn
    void nodeAdded(uint32_t id);
    void nodeRemoved(uint32_t id, const QString &name);
    void objectRemoved(uint32_t id); // registry removal boundary, before the ID can be reused in the mirror
    void metadataChanged(uint32_t subject, const QString &key);
    // The "default" metadata went away or was replaced: every cached entry was dropped, and
    // anything Rostrum set there has to be set again.
    void metadataReset();
    void settingsChanged();
    void defaultsChanged();
    // nodeName: the node.name of a node that could not be created, empty for links.
    void createFailed(const QString &message, const QString &nodeName);

public:
    struct Impl;
    void scheduleChanged();

private:
    // volumes: one per channel, a single value for all, or empty to leave them; mute: -1 untouched, 0/1
    void sendProps(uint32_t nodeId, const QList<float> &volumes, int mute);
    void createObject(const char *factory, const char *type, uint32_t version, const QMap<QString, QString> &props);
    std::unique_ptr<Impl> d;
};

} // namespace rostrum::pw
