#include "IsolatedHome.h"
#include "app/AppController.h"
#include "app/Cli.h"
#include "app/DBusControl.h"
#include "app/Preferences.h"
#include "core/Paths.h"
#include "core/Settings.h"

#include <KLocalizedString>
#include <QDir>
#include <QFile>
#include <QTest>

using namespace rostrum;
using namespace rostrum::app;

// DBusControl::actionList calls this; apply() does not. Avoid linking Preferences.cpp (Desktop).
QString Preferences::actionLabel(const QString &id, const QString &)
{
    return id;
}

class TestCli : public QObject
{
    Q_OBJECT
    test::IsolatedHome m_home;

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY2(m_home.leak().isEmpty(), qPrintable(m_home.leak()));
        QVERIFY(QDir().mkpath(QFileInfo(paths::settingsFile()).absolutePath()));
        Settings s;
        s.wizardDone = true;
        s.setupVersion = 3;
        QString err;
        QVERIFY2(saveSettings(paths::settingsFile(), s, &err), qPrintable(err));
    }

    // Cold-start apply(): a refused --scene must not keep applying later --set-volume flags.
    void applyStopsAfterRefusedScene()
    {
        AppController app(nullptr);
        app.start();
        DBusControl control(&app, nullptr);

        QCOMPARE(control.setBusVolume(QStringLiteral("game"), 0.8).name, QString());
        QCOMPARE(app.engine()->scene().bus(QStringLiteral("game"))->volume, 0.8);

        cli::Request r;
        r.scene = QStringLiteral("Nowhere");
        r.volumes = {{QStringLiteral("game"), 0.25}};
        cli::apply(r, control);

        QCOMPARE(app.engine()->scene().bus(QStringLiteral("game"))->volume, 0.8);
        QCOMPARE(app.currentScene(), QStringLiteral("Live"));

        // A valid scene alone still switches; volume after a good scene still applies.
        r.scene = QStringLiteral("Live");
        r.volumes = {{QStringLiteral("game"), 0.4}};
        cli::apply(r, control);
        QCOMPARE(app.engine()->scene().bus(QStringLiteral("game"))->volume, 0.4);
    }
};

QTEST_GUILESS_MAIN(TestCli)
#include "tst_cli.moc"
