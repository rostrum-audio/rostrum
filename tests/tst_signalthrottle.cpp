#include "core/SignalThrottle.h"

#include <QList>
#include <QPair>
#include <QTest>

using namespace rostrum;

// A throttle on a fake clock. The window "timer" is a due time that advanceTo() fires.
struct Clocked
{
    int now = 0;
    int due = -1; // when the open window ends; -1 = no timer running
    int state = 0;
    QList<QPair<int, int>> sent; // (time, state)
    SignalThrottle<int> throttle{{[this] { return state; }, [this](const int &s) { sent.append({now, s}); },
                                  [this] { due = now + 50; }}};

    void set(int value)
    {
        state = value;
        throttle.changed();
    }
    void advanceTo(int t)
    {
        while (due >= 0 && due <= t) {
            now = due;
            due = -1;
            throttle.windowEnded();
        }
        now = t;
    }
};

class TestSignalThrottle : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void singleChangeGoesOutAtOnce()
    {
        Clocked c;
        c.set(1);
        QCOMPARE(c.sent, (QList<QPair<int, int>>{{0, 1}}));
        c.advanceTo(200);
        QCOMPARE(c.sent.size(), 1);
        QCOMPARE(c.due, -1); // the window closed with nothing to send: no timer while idle
    }

    void burstSendsFirstThenOneTrailing()
    {
        Clocked c;
        for (int t = 0; t <= 30; t += 10) {
            c.advanceTo(t);
            c.set(t + 1);
        }
        c.advanceTo(500);
        QCOMPARE(c.sent, (QList<QPair<int, int>>{{0, 1}, {50, 31}}));
        QCOMPARE(c.due, -1);
    }

    void changeAfterAQuietWindowGoesOutAtOnce()
    {
        Clocked c;
        c.set(1);
        c.advanceTo(120);
        c.set(2);
        QCOMPARE(c.sent.last(), (QPair<int, int>{120, 2}));
    }

    void longBurstSendsAboutTwentyASecondAndEndsOnTheFinalState()
    {
        // A 2 s fader drag in 16 ms steps.
        Clocked c;
        int last = 0;
        for (int t = 0; t <= 2000; t += 16) {
            c.advanceTo(t);
            last = t / 16 + 1;
            c.set(last);
        }
        c.advanceTo(3000);
        QVERIFY2(c.sent.size() <= 42, qPrintable(QString::number(c.sent.size())));
        QVERIFY(c.sent.size() >= 38);
        for (qsizetype i = 1; i < c.sent.size(); ++i) {
            QVERIFY(c.sent[i].first - c.sent[i - 1].first >= 50);
        }
        QCOMPARE(c.sent.last().second, last);
        QCOMPARE(c.due, -1);
    }

    void valueAndBackInTheWindowSendsNothingMore()
    {
        Clocked c;
        c.set(1);
        c.advanceTo(10);
        c.set(2);
        c.advanceTo(20);
        c.set(1);
        c.advanceTo(500);
        QCOMPARE(c.sent, (QList<QPair<int, int>>{{0, 1}}));
        QCOMPARE(c.due, -1);
    }

    void unchangedStateSendsNothing()
    {
        Clocked c;
        c.state = 7;
        c.throttle.prime(); // what Rostrum has when it registers: taken as sent
        c.throttle.changed();
        c.advanceTo(500);
        QVERIFY(c.sent.isEmpty());
        QCOMPARE(c.due, -1);
        c.set(8);
        QCOMPARE(c.sent, (QList<QPair<int, int>>{{500, 8}}));
    }

    void twoThrottlesDoNotHoldEachOtherBack()
    {
        // Each signal has its own window: a burst on one does not delay the other.
        Clocked levels;
        Clocked chat;
        levels.set(1);
        levels.advanceTo(10);
        chat.advanceTo(10);
        levels.set(2);
        chat.set(5);
        QCOMPARE(chat.sent, (QList<QPair<int, int>>{{10, 5}}));
        levels.advanceTo(100);
        QCOMPARE(levels.sent, (QList<QPair<int, int>>{{0, 1}, {50, 2}}));
    }
};

QTEST_GUILESS_MAIN(TestSignalThrottle)
#include "tst_signalthrottle.moc"
