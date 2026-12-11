#include "app/AppController.h"

#include "core/DspPlugin.h"
#include "core/Paths.h"
#include "core/Requirements.h"
#include "core/SettingsBackup.h"

#include <KLocalizedString>

#include <QClipboard>
#include <QGuiApplication>
#include <QJSEngine>
#include <QLoggingCategory>

#include <cstring>

Q_LOGGING_CATEGORY(lcApp, "rostrum.app")

namespace rostrum::app {

namespace {
constexpr int kSaveDelayMs = 500;
constexpr int kRetryMs = 5000;
} // namespace

AppController *AppController::s_instance = nullptr;

AppController::AppController(QObject *parent)
    : QObject(parent)
    , m_engine(&m_pw)
    , m_scenes(&m_engine, paths::scenesDir())
    , m_controls(&m_engine, &m_scenes)
{
    Q_ASSERT(!s_instance);
    s_instance = this;

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(kSaveDelayMs);
    connect(&m_saveTimer, &QTimer::timeout, this, &AppController::saveSettingsNow);

    // While PipeWire is gone, try again quietly; the Retry button does the same thing now.
    m_retryTimer.setInterval(kRetryMs);
    connect(&m_retryTimer, &QTimer::timeout, this, &AppController::retry);

    connect(&m_pw, &pw::PwContext::stateChanged, this, &AppController::onConnectionChanged);
    connect(&m_pw, &pw::PwContext::graphChanged, this, &AppController::updateStatus);
    connect(&m_pw, &pw::PwContext::graphChanged, this, &AppController::devicesChanged);
    connect(&m_pw, &pw::PwContext::defaultsChanged, this, &AppController::devicesChanged);

    connect(&m_engine, &engine::Engine::mixStateChanged, this, [this] {
        updateStatus();
        Q_EMIT mixChanged();
    });
    connect(&m_engine, &engine::Engine::devicesChanged, this, [this] {
        updateStatus();
        // Bluetooth reconnect may refresh headphones node.name; keep settings.toml in sync.
        if (m_settings.headphones != m_engine.headphoneDevice() ||
            m_settings.headphonesBtAddress != m_engine.headphonesBtAddress() ||
            m_settings.mic != m_engine.micDevice() ||
            m_settings.micBtAddress != m_engine.micBtAddress()) {
            m_settings.headphones = m_engine.headphoneDevice();
            m_settings.headphonesBtAddress = m_engine.headphonesBtAddress();
            m_settings.mic = m_engine.micDevice();
            m_settings.micBtAddress = m_engine.micBtAddress();
            saveSettingsSoon();
        }
        Q_EMIT devicesChanged();
    });
    connect(&m_engine, &engine::Engine::levelsChanged, this, &AppController::levelsChanged);
    connect(&m_engine, &engine::Engine::sceneChanged, this, &AppController::levelsChanged);
    connect(&m_engine, &engine::Engine::headphonesLost, this, &AppController::headphonesLost);
    connect(&m_engine, &engine::Engine::micLost, this, &AppController::micLost);
    connect(&m_engine, &engine::Engine::missingHeadphonesLabelChanged, this,
            &AppController::missingHeadphonesLabelChanged);
    connect(&m_engine, &engine::Engine::missingMicLabelChanged, this, &AppController::missingMicLabelChanged);
    // App choices, the hotkey and the crash breaker change mic filter settings inside the engine.
    connect(&m_engine, &engine::Engine::micFiltersChanged, this, [this] {
        if (m_settings.micFilters != m_engine.micFilters()) {
            m_settings.micFilters = m_engine.micFilters();
            saveSettingsSoon();
            Q_EMIT settingsChanged();
        }
    });
    connect(&m_engine, &engine::Engine::micFiltersTripped, this, &AppController::micFiltersTripped);

    for (auto sig : {&engine::SceneManager::scenesChanged, &engine::SceneManager::currentChanged,
                     &engine::SceneManager::dirtyChanged}) {
        connect(&m_scenes, sig, this, &AppController::scenesChanged);
    }
    connect(&m_scenes, &engine::SceneManager::defaultChanged, this, [this] {
        m_settings.defaultScene = m_scenes.defaultName();
        saveSettingsSoon();
        Q_EMIT scenesChanged();
    });
    connect(&m_scenes, &engine::SceneManager::scenesChanged, this, [this] {
        if (const QStringList order = m_scenes.names(); order != m_settings.sceneOrder) {
            m_settings.sceneOrder = order;
            saveSettingsSoon();
        }
    });
    connect(&m_scenes, &engine::SceneManager::errorOccurred, this, &AppController::toast);
    connect(&m_scenes, &engine::SceneManager::savedChatChanged, &m_engine, &engine::Engine::setChatMicWanted);
    connect(&m_engine, &engine::Engine::structureChanged, this, &AppController::updateBusActions);
    connect(&m_scenes, &engine::SceneManager::scenesChanged, this, &AppController::updateBusActions);
    connect(&m_scenes, &engine::SceneManager::currentChanged, this, &AppController::updateBusActions);
    connect(&m_engine, &engine::Engine::autoSkipChanged, this, [this] {
        m_settings.autoSkip = m_engine.autoSkip();
        saveSettingsSoon();
        Q_EMIT settingsChanged();
    });
}

AppController::~AppController()
{
    s_instance = nullptr;
}

AppController *AppController::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership);
    return s_instance;
}

void AppController::start()
{
    QString err;
    m_settings = loadSettings(paths::settingsFile(), &err);
    if (!err.isEmpty()) {
        qCWarning(lcApp) << "Settings file could not be read, using defaults." << err;
    }
    m_engine.setHeadphoneDevice(m_settings.headphones);
    m_engine.setHeadphonesBtAddress(m_settings.headphonesBtAddress);
    m_engine.setMicDevice(m_settings.mic);
    m_engine.setMicBtAddress(m_settings.micBtAddress);
    m_engine.setMicFallback(m_settings.micFallback);
    m_engine.setMonoHeadphones(m_settings.monoHeadphones);
    m_engine.setSceneFadeMs(m_settings.sceneFadeMs);
    m_engine.setDucking(m_settings.ducking);
    QString pluginError;
    const QString plugin = dsp::pluginPath(&pluginError);
    if (!pluginError.isEmpty()) {
        qCWarning(lcApp) << "Mic filters unavailable:" << pluginError;
    }
    m_engine.setMicFilterPlugin(plugin, dsp::hasDenoise(), pluginError);
    m_engine.setMicFilters(m_settings.micFilters);
    m_engine.setAutoAssign(m_settings.autoAssign);
    m_engine.setAutoSkip(m_settings.autoSkip);
    m_scenes.setAutoSave(m_settings.autoSaveScenes);
    m_scenes.setOrder(m_settings.sceneOrder);
    m_scenes.setTrashDir(paths::trashDir());
    m_scenes.load(m_settings.defaultScene);
    m_engine.setChatMicWanted(m_scenes.chatMicWanted());
    updateBusActions();
    if (m_settings.wizardDone) {
        m_engine.createMix();
    }
    Q_EMIT settingsChanged();
    Q_EMIT windowStateChanged();
    qCInfo(lcApp) << "Starting with scene" << m_scenes.currentName();
    m_pw.start();
    onConnectionChanged();
}

void AppController::retry()
{
    if (m_pw.state() == pw::PwContext::State::Connecting) {
        return;
    }
    m_versionRefused = false;
    m_pw.start();
}

void AppController::onConnectionChanged()
{
    const auto state = m_pw.state();
    if (state == pw::PwContext::State::Failed) {
        m_retryTimer.start();
    } else {
        m_retryTimer.stop();
    }
    if (state == pw::PwContext::State::Ready) {
        if (!requirements::pipewireOk(m_pw.serverVersion())) {
            qCWarning(lcApp) << "PipeWire" << m_pw.serverVersion() << "is older than"
                             << qUtf8Printable(QStringLiteral("%1.%2")
                                                   .arg(requirements::kMinPipeWireMajor)
                                                   .arg(requirements::kMinPipeWireMinor));
            m_versionRefused = true;
            m_pw.stop();
        }
    }
    updateStatus();
    Q_EMIT devicesChanged();
}

void AppController::updateStatus()
{
    QString status;
    QString detail;
    const auto state = m_pw.state();
    if (m_versionRefused) {
        status = QStringLiteral("missing");
        detail = i18n("PipeWire %1 is too old. Rostrum needs PipeWire %2 or newer.", m_pw.serverVersion(),
                      QStringLiteral("%1.%2")
                          .arg(requirements::kMinPipeWireMajor)
                          .arg(requirements::kMinPipeWireMinor));
    } else if (state == pw::PwContext::State::Failed || state == pw::PwContext::State::Idle) {
        status = QStringLiteral("missing");
        detail = connectFailureText();
    } else if (state == pw::PwContext::State::Connecting) {
        status = QStringLiteral("connecting");
    } else {
        QStringList problems;
        if (!m_pw.hasWirePlumber()) {
            problems << i18n("The session manager is not WirePlumber.");
        } else if (!requirements::wireplumberOk(m_pw.wireplumberVersion())) {
            problems << i18n("WirePlumber %1 is older than 0.5.", m_pw.wireplumberVersion());
        }
        if (!m_engine.mixError().isEmpty()) {
            problems << m_engine.mixError();
        }
        if (m_engine.headphonesMissing()) {
            problems << i18n("The saved headphones are not connected.");
        }
        if (m_engine.micSilenced()) {
            problems << i18n("The saved mic is not connected, so the stream mic is silent.");
        } else if (m_engine.micMissing()) {
            problems << i18n("The saved mic is not connected.");
        }
        status = problems.isEmpty() ? QStringLiteral("ok") : QStringLiteral("degraded");
        detail = problems.join(QLatin1Char(' '));

        // Rule export only makes sense when WirePlumber does the fallback linking.
        if (!m_ruleExportOn && m_pw.hasWirePlumber()) {
            m_ruleExportOn = true;
            m_scenes.enableRuleExport(paths::pipewirePulseFragment(), paths::pipewireClientFragment());
        }
    }
    if (status != m_status || detail != m_detail) {
        m_status = status;
        m_detail = detail;
        Q_EMIT statusChanged();
    }
}

QString AppController::pipewireStatusText() const
{
    if (m_status == QLatin1String("ok")) {
        return i18n("PipeWire OK");
    }
    if (m_status == QLatin1String("degraded")) {
        return i18n("PipeWire degraded");
    }
    if (m_status == QLatin1String("connecting")) {
        return i18n("Connecting to PipeWire…");
    }
    return i18n("PipeWire missing");
}

QString AppController::connectFailureText() const
{
    if (m_pw.errorString().isEmpty()) {
        return i18n("PipeWire is not running.");
    }
    switch (requirements::connectProblem(m_pw.errorCode())) {
    case requirements::ConnectProblem::NotRunning:
        return i18n("PipeWire is not running in your session, so there is no audio server to connect to.");
    case requirements::ConnectProblem::NotAnswering:
        return i18n("PipeWire is not answering. The service may have stopped or crashed.");
    case requirements::ConnectProblem::NotAllowed:
        return i18n("Rostrum is not allowed to connect to PipeWire. Run it as your own user, not with sudo.");
    case requirements::ConnectProblem::Other:
        break;
    }
    return i18n("Could not connect to PipeWire: %1", QString::fromLocal8Bit(std::strerror(m_pw.errorCode())));
}

QString AppController::startCommand() const { return requirements::startCommand(); }

QVariantList AppController::installCommands() const
{
    QVariantList out;
    for (const auto &c : requirements::installCommands()) {
        out << QVariantMap{{QStringLiteral("distro"), c.distro}, {QStringLiteral("command"), c.command}};
    }
    return out;
}
bool AppController::connected() const { return m_pw.state() == pw::PwContext::State::Ready && !m_versionRefused; }
bool AppController::hasWirePlumber() const { return m_pw.hasWirePlumber(); }
QString AppController::pipewireVersion() const { return m_pw.serverVersion(); }
QString AppController::wireplumberVersion() const { return m_pw.wireplumberVersion(); }
QString AppController::version() const { return QStringLiteral(ROSTRUM_VERSION); }

QString AppController::describeNode(const QString &nodeName) const
{
    if (nodeName.isEmpty()) {
        return {};
    }
    const pw::Node *n = m_pw.graph().nodeByName(nodeName);
    if (!n) {
        return nodeName;
    }
    return n->description.isEmpty() ? n->name : n->description;
}

QString AppController::headphonesText() const
{
    if (!connected()) {
        return i18n("Unknown");
    }
    const QString d = describeNode(m_engine.resolvedSinkName());
    return d.isEmpty() ? i18n("None") : d;
}

QString AppController::micText() const
{
    if (!connected()) {
        return i18n("Unknown");
    }
    if (m_engine.micSilenced()) {
        return i18nc("@info mic device that is not plugged in", "%1 (unplugged)", m_engine.missingMicLabel());
    }
    const QString d = describeNode(m_engine.resolvedSourceName());
    return d.isEmpty() ? i18n("None") : d;
}

bool AppController::headphonesMissing() const { return connected() && m_engine.headphonesMissing(); }
bool AppController::micMissing() const { return connected() && m_engine.micMissing(); }
QString AppController::missingHeadphonesLabel() const
{
    return connected() ? m_engine.missingHeadphonesLabel() : QString();
}
QString AppController::missingMicLabel() const
{
    return connected() ? m_engine.missingMicLabel() : QString();
}
bool AppController::hasMic() const { return connected() && m_engine.hasMic(); }

bool AppController::micMuted() const { return m_engine.effectiveMicMuted(); }
void AppController::setMicMuted(bool muted) { m_engine.setMicMuted(muted); }
void AppController::toggleMicMute() { m_engine.setMicMuted(!m_engine.effectiveMicMuted()); }

double AppController::micGain() const
{
    const Bus *mic = m_engine.scene().micBus();
    return mic ? mic->volume : 1.0;
}

void AppController::setMicGain(double position) { m_engine.setBusVolume(QString::fromLatin1(kMicBusId), position); }
bool AppController::sidetoneEnabled() const { return m_engine.sidetoneEnabled(); }
void AppController::setSidetoneEnabled(bool on) { m_engine.setSidetoneEnabled(on); }
double AppController::sidetoneVolume() const { return m_engine.scene().sidetoneVolume; }
void AppController::setSidetoneVolume(double position) { m_engine.setSidetoneVolume(position); }

QStringList AppController::sceneNames() const { return m_scenes.names(); }
QString AppController::currentScene() const { return m_scenes.currentName(); }
QString AppController::defaultScene() const { return m_scenes.defaultName(); }
bool AppController::sceneDirty() const { return m_scenes.dirty(); }

bool AppController::switchScene(const QString &name) { return m_scenes.switchTo(name); }

void AppController::requestSceneSwitch(const QString &name)
{
    if (name.isEmpty() || name == m_scenes.currentName()) {
        return;
    }
    if (m_settings.confirmSceneSwitch && !m_scenes.autoSave() && m_scenes.dirty()) {
        Q_EMIT raiseRequested();
        Q_EMIT sceneSwitchConfirmRequested(name);
        return;
    }
    m_scenes.switchTo(name);
}

void AppController::triggerAction(const QString &id)
{
    if (actions::isHold(id) && m_controls.isHeld(id)) {
        releaseAction(id, Origin::Window);
    } else {
        runAction(id, Origin::Window);
    }
}

engine::Controls::Outcome AppController::runAction(const QString &id, Origin origin)
{
    using Result = engine::Controls::Result;
    const bool remote = origin == Origin::Remote;
    const bool sceneAction = id == QLatin1String(actions::kNextScene) ||
                             id == QLatin1String(actions::kPrevScene) || actions::sceneSlot(id) > 0;
    // Scene keys do nothing while PipeWire is away; a remote caller still gets its switch.
    if (sceneAction && !remote && !connected()) {
        return {Result::Done, {}};
    }
    if (id == QLatin1String(actions::kMicCheck)) {
        Q_EMIT micCheckRequested();
        return {Result::Done, {}};
    }
    const Snapshot before = snapshot();
    const auto out = m_controls.press(id);
    switch (out.result) {
    case Result::SwitchScene:
        if (remote) {
            if (out.scene != m_scenes.currentName()) {
                m_scenes.switchTo(out.scene);
            }
        } else {
            requestSceneSwitch(out.scene);
        }
        break;
    case Result::NoSuchScene:
        if (!remote) {
            Q_EMIT toast(i18n("There is no scene %1", actions::sceneSlot(id)));
        }
        break;
    case Result::NoSuchBus:
        if (!remote) {
            Q_EMIT toast(i18n("This scene has no bus “%1”", busName(actions::busOfAction(id))));
        }
        break;
    case Result::Done:
    case Result::UnknownAction:
        break;
    }
    if ((origin == Origin::Hotkey || remote) && !actions::isHold(id)) {
        reportChange(before);
    }
    return out;
}

void AppController::releaseAction(const QString &id, Origin)
{
    m_controls.release(id);
}

QString AppController::busName(const QString &busId) const
{
    for (const auto &[id, name] : m_controls.buses()) {
        if (id == busId) {
            return name;
        }
    }
    return busId;
}

void AppController::updateBusActions()
{
    const auto buses = m_controls.buses();
    if (buses != m_busActions) {
        m_busActions = buses;
        Q_EMIT actionsChanged();
    }
}

AppController::Snapshot AppController::snapshot() const
{
    return {m_engine.effectiveMicMuted(), m_engine.effectiveStreamMuted(), m_engine.panic(),
            m_scenes.currentName(), m_engine.micFilters().enabled};
}

void AppController::reportChange(const Snapshot &before)
{
    const Snapshot now = snapshot();
    if (now.panic != before.panic) {
        Q_EMIT feedbackRequested(now.panic ? QStringLiteral("audio-volume-muted")
                                           : QStringLiteral("audio-volume-high"),
                                 now.panic ? i18n("Panic mute: mic and stream muted")
                                           : i18n("Panic mute off: mic and stream restored"));
    } else if (now.scene != before.scene) {
        Q_EMIT feedbackRequested(QStringLiteral("view-media-playlist"), i18n("Scene: %1", now.scene));
    } else if (now.micMuted != before.micMuted) {
        Q_EMIT feedbackRequested(now.micMuted ? QStringLiteral("microphone-sensitivity-muted")
                                              : QStringLiteral("audio-input-microphone"),
                                 now.micMuted ? i18n("Mic muted") : i18n("Mic live"));
    } else if (now.streamMuted != before.streamMuted) {
        Q_EMIT feedbackRequested(now.streamMuted ? QStringLiteral("audio-volume-muted")
                                                 : QStringLiteral("audio-volume-high"),
                                 now.streamMuted ? i18n("Stream muted") : i18n("Stream unmuted"));
    } else if (now.micFilters != before.micFilters) {
        Q_EMIT feedbackRequested(QStringLiteral("audio-input-microphone"),
                                 now.micFilters ? i18n("Studio Voice on") : i18n("Studio Voice off"));
    }
}

bool AppController::saveScene()
{
    if (!m_scenes.save()) {
        return false;
    }
    Q_EMIT toast(i18n("Scene saved"));
    return true;
}

bool AppController::mixEnabled() const { return m_engine.mixEnabled(); }
bool AppController::mixReady() const { return m_engine.mixReady(); }
bool AppController::mixBusy() const { return m_engine.mixEnabled() && !m_engine.mixReady() && m_engine.mixError().isEmpty(); }
QString AppController::mixError() const { return m_engine.mixError(); }
void AppController::createMix() { m_engine.createMix(); }

void AppController::finishWizard()
{
    if (m_settings.wizardDone) {
        return;
    }
    const int previousSetup = m_settings.setupVersion;
    const QString previousPage = m_settings.lastPage;
    m_settings.wizardDone = true;
    m_settings.setupVersion = kSetupVersion;
    m_settings.lastPage = QStringLiteral("mixer");
    if (m_scenes.dirty()) {
        m_scenes.save();
    }
    if (!writeSettings()) {
        m_settings.wizardDone = false;
        m_settings.setupVersion = previousSetup;
        m_settings.lastPage = previousPage;
        Q_EMIT settingsChanged();
        return;
    }
    Q_EMIT settingsChanged();
    Q_EMIT windowStateChanged();
}

void AppController::skipWizard()
{
    m_engine.createMix();
    finishWizard();
}

void AppController::finishSetupUpdate()
{
    if (!setupUpdateNeeded()) {
        return;
    }
    const int previousSetup = m_settings.setupVersion;
    m_settings.setupVersion = kSetupVersion;
    if (!writeSettings()) {
        m_settings.setupVersion = previousSetup;
        Q_EMIT settingsChanged();
        return;
    }
    Q_EMIT settingsChanged();
}

void AppController::copyToClipboard(const QString &text, const QString &toastText)
{
    QGuiApplication::clipboard()->setText(text);
    Q_EMIT toast(toastText.isEmpty() ? i18n("Copied") : toastText);
}

void AppController::setLastPage(const QString &page)
{
    if (page == m_settings.lastPage) {
        return;
    }
    m_settings.lastPage = page;
    saveSettingsSoon();
    Q_EMIT windowStateChanged();
}

void AppController::setSidebarCollapsed(bool collapsed)
{
    if (collapsed == m_settings.sidebarCollapsed) {
        return;
    }
    m_settings.sidebarCollapsed = collapsed;
    saveSettingsSoon();
    Q_EMIT windowStateChanged();
}

void AppController::setWindowWidth(int w)
{
    if (w == m_settings.windowWidth) {
        return;
    }
    m_settings.windowWidth = w;
    saveSettingsSoon();
    Q_EMIT windowStateChanged();
}

void AppController::setWindowHeight(int h)
{
    if (h == m_settings.windowHeight) {
        return;
    }
    m_settings.windowHeight = h;
    saveSettingsSoon();
    Q_EMIT windowStateChanged();
}

void AppController::setCompactWindow(bool on)
{
    if (on == m_settings.compactWindow) {
        return;
    }
    m_settings.compactWindow = on;
    saveSettingsSoon();
    Q_EMIT windowStateChanged();
}

void AppController::setCompactWidth(int w)
{
    w = std::max(kCompactMinWidth, w);
    if (w == m_settings.compactWidth) {
        return;
    }
    m_settings.compactWidth = w;
    saveSettingsSoon();
    Q_EMIT windowStateChanged();
}

void AppController::setCompactHeight(int h)
{
    h = std::max(kCompactMinHeight, h);
    if (h == m_settings.compactHeight) {
        return;
    }
    m_settings.compactHeight = h;
    saveSettingsSoon();
    Q_EMIT windowStateChanged();
}

void AppController::setKeepOnTop(bool on)
{
    if (on == m_settings.keepOnTop) {
        return;
    }
    m_settings.keepOnTop = on;
    saveSettingsSoon();
    Q_EMIT windowStateChanged();
}

void AppController::saveSettingsSoon() { m_saveTimer.start(); }

bool AppController::writeBackup(const QString &path, QString *error)
{
    m_scenes.flush();
    m_settings.headphones = m_engine.headphoneDevice();
    m_settings.headphonesBtAddress = m_engine.headphonesBtAddress();
    m_settings.mic = m_engine.micDevice();
    m_settings.micBtAddress = m_engine.micBtAddress();
    const QString text = backup::serialize(m_settings, m_scenes.scenes(), QDateTime::currentDateTimeUtc());
    return SceneStore::writeFile(path, text, error);
}

bool AppController::restoreBackup(const QString &path, QString *safetyCopy, QString *error,
                                  bool *launchAtLogin)
{
    QString readError;
    const QString text = SceneStore::readFile(path, &readError);
    if (!readError.isEmpty()) {
        if (error) {
            *error = readError;
        }
        return false;
    }
    const auto bundle = backup::parse(text, error);
    if (!bundle) {
        return false;
    }
    const QString safety = paths::backupsDir() + QStringLiteral("/before-restore-") +
                           QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")) +
                           QStringLiteral(".toml");
    if (!writeBackup(safety, error)) {
        return false;
    }
    if (safetyCopy) {
        *safetyCopy = safety;
    }
    if (launchAtLogin) {
        *launchAtLogin = bundle->settings.launchAtLogin;
    }

    m_scenes.restoreScenes(bundle->scenes);
    m_settings = backup::restoredSettings(m_settings, bundle->settings);
    m_engine.setHeadphoneDevice(m_settings.headphones);
    m_engine.setHeadphonesBtAddress(m_settings.headphonesBtAddress);
    m_engine.setMicDevice(m_settings.mic);
    m_engine.setMicBtAddress(m_settings.micBtAddress);
    m_engine.setMicFallback(m_settings.micFallback);
    m_engine.setMonoHeadphones(m_settings.monoHeadphones);
    m_engine.setSceneFadeMs(m_settings.sceneFadeMs);
    m_engine.setDucking(m_settings.ducking);
    m_engine.setMicFilters(m_settings.micFilters);
    m_engine.setAutoAssign(m_settings.autoAssign);
    m_engine.setAutoSkip(m_settings.autoSkip);
    m_scenes.setAutoSave(m_settings.autoSaveScenes);
    const QString defaultScene = m_settings.defaultScene;
    m_scenes.setOrder(m_settings.sceneOrder);
    m_scenes.setDefault(defaultScene);
    m_settings.defaultScene = m_scenes.defaultName();
    saveSettingsNow();
    Q_EMIT settingsChanged();
    Q_EMIT devicesChanged();
    return true;
}

bool AppController::writeSettings()
{
    m_saveTimer.stop();
    m_settings.headphones = m_engine.headphoneDevice();
    m_settings.headphonesBtAddress = m_engine.headphonesBtAddress();
    m_settings.mic = m_engine.micDevice();
    m_settings.micBtAddress = m_engine.micBtAddress();
    QString err;
    if (!saveSettings(paths::settingsFile(), m_settings, &err)) {
        qCWarning(lcApp) << "Could not save settings:" << err;
        Q_EMIT toast(i18n("Could not save settings: %1", err));
        return false;
    }
    return true;
}

void AppController::saveSettingsNow()
{
    writeSettings();
}

void AppController::quit()
{
    m_scenes.flush();
    saveSettingsNow();
    QGuiApplication::quit();
}

void AppController::restart(bool hidden)
{
    m_scenes.flush();
    saveSettingsNow();
    Q_EMIT restartRequested(hidden);
}

} // namespace rostrum::app
