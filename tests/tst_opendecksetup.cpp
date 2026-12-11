#include "IsolatedHome.h"
#include "app/AppController.h"
#include "app/OpenDeckSetup.h"
#include "core/OpenDeck.h"

#include <KLocalizedString>
#include <QDesktopServices>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

using namespace rostrum;

// Catches the OpenDeck website link, so no browser opens during the test.
class UrlCatcher : public QObject
{
    Q_OBJECT
public:
    QList<QUrl> urls;
public Q_SLOTS:
    void open(const QUrl &url) { urls << url; }
};

// The notice's Update runs activate(); Desktop reports its `finished`. Every activate() must end
// in exactly one `finished` that tells the truth, or the notice says the wrong thing or a later
// install from Settings pops up a desktop notification.
class TestOpenDeckSetup : public QObject
{
    Q_OBJECT
    test::IsolatedHome m_home;
    UrlCatcher m_urls;

    static void setVersion(const QString &plugins, const QString &version)
    {
        const QString path = plugins + QLatin1Char('/') + opendeck::pluginId() + QStringLiteral("/manifest.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        auto object = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        object.insert(QStringLiteral("Version"), version);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(QJsonDocument(object).toJson());
    }

private Q_SLOTS:
    void initTestCase()
    {
        // Nothing here may reach the user's home, config, audio session or browser.
        const QString leak = m_home.leak();
        QVERIFY2(leak.isEmpty(), qPrintable(QStringLiteral("would write outside the test folder: ") + leak));
        KLocalizedString::setApplicationDomain("rostrum");
        QStandardPaths::setTestModeEnabled(true);
        QDesktopServices::setUrlHandler(QStringLiteral("https"), &m_urls, "open");
    }

    void updateOnACurrentPluginReportsSuccess()
    {
        // Updated from Settings meanwhile: the notice's Update finds nothing to do.
        QTemporaryDir plugins;
        QCOMPARE(opendeck::install({QStringLiteral("custom"), plugins.path()}, true).error, opendeck::Error::None);
        app::AppController app(nullptr);
        app.settings().openDeckPluginsFolder = plugins.path();
        app::OpenDeckSetup setup(&app, nullptr);
        QSignalSpy finished(&setup, &app::OpenDeckSetup::finished);
        setup.activate();
        QCOMPARE(finished.count(), 1);
        QCOMPARE(finished.at(0).at(0).toBool(), true);
    }

    void updateWithoutOpenDeckStillFinishes()
    {
        app::AppController app(nullptr);
        app::OpenDeckSetup setup(&app, nullptr);
        QSignalSpy finished(&setup, &app::OpenDeckSetup::finished);
        m_urls.urls.clear();
        setup.activate();
        QCOMPARE(m_urls.urls.size(), 1); // the website, caught above
        QCOMPARE(finished.count(), 1);
        QCOMPARE(finished.at(0).at(0).toBool(), false);
    }

    void updateWhileInstallingFinishesOnce()
    {
        // Update in the notice while an install from Settings runs: that install's result is the one.
        QTemporaryDir plugins;
        QCOMPARE(opendeck::install({QStringLiteral("custom"), plugins.path()}, true).error, opendeck::Error::None);
        setVersion(plugins.path(), QStringLiteral("1.3.0"));
        app::AppController app(nullptr);
        app.settings().openDeckPluginsFolder = plugins.path();
        app::OpenDeckSetup setup(&app, nullptr);
        QSignalSpy finished(&setup, &app::OpenDeckSetup::finished);
        setup.activate();
        setup.activate();
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished.at(0).at(0).toBool(), true);
        QTest::qWait(50);
        QCOMPARE(finished.count(), 1);
        QCOMPARE(opendeck::installedVersion({QStringLiteral("custom"), plugins.path()}), opendeck::bundledVersion());
    }

    // The notice is shown once per bundled plugin. Once that plugin is installed, the record is
    // cleared, so an older Rostrum's Repair putting its own plugin back brings the notice back.
    void downgradeAfterInstallNotifiesAgain()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("python3")).isEmpty())
            QSKIP("The notice needs python3, as the plugin does.");
        QTemporaryDir plugins;
        QCOMPARE(opendeck::install({QStringLiteral("custom"), plugins.path()}, true).error, opendeck::Error::None);
        app::AppController app(nullptr);
        app.settings().openDeckPluginsFolder = plugins.path();
        app.settings().openDeckNotifiedVersion = opendeck::bundledVersion(); // shown, then Update
        app::OpenDeckSetup setup(&app, nullptr);
        QCOMPARE(setup.actionText(), QStringLiteral("Installed"));
        QVERIFY(app.settings().openDeckNotifiedVersion.isEmpty());

        setVersion(plugins.path(), QStringLiteral("1.2.0")); // Rostrum 0.4.0's Repair
        QSignalSpy notice(&setup, &app::OpenDeckSetup::updateAvailable);
        setup.checkForUpdate();
        QCOMPARE(notice.count(), 1);
        QCOMPARE(notice.at(0).at(0).toString(), opendeck::bundledVersion());
        QCOMPARE(notice.at(0).at(1).toString(), QStringLiteral("1.2.0"));
    }

    void ignoredNoticeIsNotRepeated()
    {
        QTemporaryDir plugins;
        QCOMPARE(opendeck::install({QStringLiteral("custom"), plugins.path()}, true).error, opendeck::Error::None);
        setVersion(plugins.path(), QStringLiteral("1.2.0"));
        app::AppController app(nullptr);
        app.settings().openDeckPluginsFolder = plugins.path();
        app.settings().openDeckNotifiedVersion = opendeck::bundledVersion(); // shown, not acted on
        app::OpenDeckSetup setup(&app, nullptr);
        QSignalSpy notice(&setup, &app::OpenDeckSetup::updateAvailable);
        setup.checkForUpdate();
        QCOMPARE(notice.count(), 0);
        QCOMPARE(app.settings().openDeckNotifiedVersion, opendeck::bundledVersion());
    }

    void newerInstalledPluginClearsTheRecord()
    {
        QTemporaryDir plugins;
        QCOMPARE(opendeck::install({QStringLiteral("custom"), plugins.path()}, true).error, opendeck::Error::None);
        setVersion(plugins.path(), QStringLiteral("99.0.0"));
        app::AppController app(nullptr);
        app.settings().openDeckPluginsFolder = plugins.path();
        app.settings().openDeckNotifiedVersion = opendeck::bundledVersion();
        app::OpenDeckSetup setup(&app, nullptr);
        QCOMPARE(setup.actionText(), QStringLiteral("Installed (newer)"));
        QVERIFY(app.settings().openDeckNotifiedVersion.isEmpty());
    }

    // Successful Update/Repair ends with checkForUpdate so a still-older plugin can notify
    // without waiting for the next launch (startup's 10 s check may have run too early).
    void successfulActivateRechecksForNotice()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("python3")).isEmpty())
            QSKIP("Needs python3, as the plugin does.");
        QTemporaryDir plugins;
        QCOMPARE(opendeck::install({QStringLiteral("custom"), plugins.path()}, true).error, opendeck::Error::None);
        setVersion(plugins.path(), QStringLiteral("1.2.0"));
        app::AppController app(nullptr);
        app.settings().openDeckPluginsFolder = plugins.path();
        app::OpenDeckSetup setup(&app, nullptr);
        QSignalSpy notice(&setup, &app::OpenDeckSetup::updateAvailable);
        QSignalSpy finished(&setup, &app::OpenDeckSetup::finished);
        setup.activate();
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished.at(0).at(0).toBool(), true);
        QCOMPARE(setup.actionText(), QStringLiteral("Installed"));
        // Updated to this release: nothing left to announce.
        QCOMPARE(notice.count(), 0);

        // An older Repair put 1.2.0 back; activate's trailing checkForUpdate would catch it on a
        // later Update press. Direct check proves the same path still notifies.
        setVersion(plugins.path(), QStringLiteral("1.2.0"));
        setup.checkForUpdate();
        QCOMPARE(notice.count(), 1);
    }
};

QTEST_MAIN(TestOpenDeckSetup)
#include "tst_opendecksetup.moc"
