#include "app/QuitSignals.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTest>

#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

// Each test runs this binary again as a child with --quit-child MODE, so the child has its own
// QCoreApplication and default signal handling, then signals it and watches how it ends.
//   quits  the event loop runs: a quit signal makes exec() return 0
//   stuck  the main thread never returns to the event loop, as when it waits on another thread
namespace {

constexpr const char *kChildFlag = "--quit-child";

int runChild(const char *mode)
{
    int argc = 1;
    char name[] = "tst_quitsignals-child";
    char *argv[] = {name, nullptr};
    QCoreApplication app(argc, argv);
    rostrum::app::installQuitSignals(&app);
    [[maybe_unused]] const ssize_t n = ::write(STDOUT_FILENO, "ready\n", 6);
    if (std::strcmp(mode, "stuck") == 0) {
        for (;;) {
            ::pause();
        }
    }
    return app.exec();
}

struct Child
{
    pid_t pid = -1;
    int out = -1;
};

// `alarmOff`: the child inherits SIGALRM ignored and blocked, as from a launcher that set it so.
Child spawn(const char *mode, bool alarmOff = false)
{
    Child child;
    int fds[2];
    if (::pipe2(fds, O_CLOEXEC) != 0) {
        return child;
    }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, fds[1], STDOUT_FILENO);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    // Default actions and an empty mask, whatever QtTest installed in this process.
    posix_spawnattr_t attr;
    posix_spawnattr_init(&attr);
    sigset_t defaults;
    sigemptyset(&defaults);
    for (int sig : {SIGTERM, SIGINT, SIGHUP}) {
        sigaddset(&defaults, sig);
    }
    sigset_t mask;
    sigemptyset(&mask);
    if (alarmOff) {
        sigaddset(&mask, SIGALRM);
    } else {
        sigaddset(&defaults, SIGALRM);
    }
    posix_spawnattr_setsigdefault(&attr, &defaults);
    posix_spawnattr_setsigmask(&attr, &mask);
    // An ignored signal stays ignored across exec.
    struct sigaction ignore = {}, before = {};
    ignore.sa_handler = SIG_IGN;
    sigemptyset(&ignore.sa_mask);
    if (alarmOff) {
        sigaction(SIGALRM, &ignore, &before);
    }
    posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK);
    char self[] = "/proc/self/exe";
    char flag[] = "--quit-child";
    char modeArg[16] = {};
    std::strncpy(modeArg, mode, sizeof modeArg - 1);
    char *argv[] = {self, flag, modeArg, nullptr};
    if (posix_spawn(&child.pid, self, &actions, &attr, argv, environ) != 0) {
        child.pid = -1;
    }
    if (alarmOff) {
        sigaction(SIGALRM, &before, nullptr);
    }
    posix_spawn_file_actions_destroy(&actions);
    posix_spawnattr_destroy(&attr);
    ::close(fds[1]);
    child.out = fds[0];
    return child;
}

bool waitReady(const Child &child, int ms)
{
    QByteArray seen;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms && !seen.contains("ready\n")) {
        pollfd p{child.out, POLLIN, 0};
        if (::poll(&p, 1, 50) > 0) {
            char buf[64];
            const ssize_t n = ::read(child.out, buf, sizeof buf);
            if (n <= 0) {
                break;
            }
            seen.append(buf, n);
        }
    }
    return seen.contains("ready\n");
}

// The child's wait status once it has ended, or -1 if it is still running after `ms`.
int waitEnd(const Child &child, int ms, qint64 *took)
{
    QElapsedTimer timer;
    timer.start();
    int status = 0;
    while (timer.elapsed() < ms) {
        if (::waitpid(child.pid, &status, WNOHANG) == child.pid) {
            *took = timer.elapsed();
            return status;
        }
        QTest::qSleep(10);
    }
    *took = timer.elapsed();
    return -1;
}

void reap(Child &child)
{
    if (child.pid > 0 && ::waitpid(child.pid, nullptr, WNOHANG) == 0) {
        ::kill(child.pid, SIGKILL);
        ::waitpid(child.pid, nullptr, 0);
    }
    if (child.out >= 0) {
        ::close(child.out);
    }
}

} // namespace

class TestQuitSignals : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void quitSignalQuitsNormally_data()
    {
        QTest::addColumn<int>("sig");
        QTest::newRow("SIGTERM") << SIGTERM;
        QTest::newRow("SIGINT") << SIGINT;
        QTest::newRow("SIGHUP") << SIGHUP;
    }

    void quitSignalQuitsNormally()
    {
        QFETCH(int, sig);
        Child child = spawn("quits");
        QVERIFY(child.pid > 0);
        QVERIFY(waitReady(child, 5000));
        ::kill(child.pid, sig);
        qint64 took = 0;
        const int status = waitEnd(child, 3000, &took);
        reap(child);
        QVERIFY2(status != -1, "still running 3 s after the signal");
        QVERIFY2(WIFEXITED(status), qPrintable(QStringLiteral("ended by signal %1").arg(WTERMSIG(status))));
        QCOMPARE(WEXITSTATUS(status), 0);
        QVERIFY(took < 1000);
    }

    void stuckQuitEndsAtTheDeadline()
    {
        // The event loop never reads the signal's byte: SIGALRM ends the process.
        Child child = spawn("stuck");
        QVERIFY(child.pid > 0);
        QVERIFY(waitReady(child, 5000));
        ::kill(child.pid, SIGTERM);
        qint64 took = 0;
        const int status = waitEnd(child, (rostrum::app::kQuitDeadlineSeconds + 3) * 1000, &took);
        reap(child);
        QVERIFY2(status != -1, "still running after the deadline");
        QVERIFY(WIFSIGNALED(status));
        QCOMPARE(WTERMSIG(status), SIGALRM);
        QVERIFY2(took >= rostrum::app::kQuitDeadlineSeconds * 1000 - 500, qPrintable(QString::number(took)));
    }

    void deadlineHoldsWhenSigalrmWasInheritedIgnoredAndBlocked()
    {
        Child child = spawn("stuck", true);
        QVERIFY(child.pid > 0);
        QVERIFY(waitReady(child, 5000));
        ::kill(child.pid, SIGTERM);
        qint64 took = 0;
        const int status = waitEnd(child, (rostrum::app::kQuitDeadlineSeconds + 3) * 1000, &took);
        reap(child);
        QVERIFY2(status != -1, "still running after the deadline");
        QVERIFY(WIFSIGNALED(status));
        QCOMPARE(WTERMSIG(status), SIGALRM);
    }

    void laterSignalOfAnotherKindKeepsTheDeadline()
    {
        Child child = spawn("stuck");
        QVERIFY(child.pid > 0);
        QVERIFY(waitReady(child, 5000));
        ::kill(child.pid, SIGTERM);
        QElapsedTimer sinceFirst;
        sinceFirst.start();
        QTest::qSleep(2000);
        ::kill(child.pid, SIGHUP); // its handler is still installed; it must not restart the clock
        qint64 took = 0;
        const int status = waitEnd(child, (rostrum::app::kQuitDeadlineSeconds + 3) * 1000, &took);
        const qint64 total = sinceFirst.elapsed();
        reap(child);
        QVERIFY(status != -1);
        QVERIFY(WIFSIGNALED(status));
        QCOMPARE(WTERMSIG(status), SIGALRM);
        QVERIFY2(total < (rostrum::app::kQuitDeadlineSeconds + 1) * 1000, qPrintable(QString::number(total)));
    }

    void secondSignalEndsAtOnce()
    {
        Child child = spawn("stuck");
        QVERIFY(child.pid > 0);
        QVERIFY(waitReady(child, 5000));
        ::kill(child.pid, SIGTERM);
        QTest::qSleep(200);
        ::kill(child.pid, SIGTERM);
        qint64 took = 0;
        const int status = waitEnd(child, 2000, &took);
        reap(child);
        QVERIFY(status != -1);
        QVERIFY(WIFSIGNALED(status));
        QCOMPARE(WTERMSIG(status), SIGTERM);
    }
};

int main(int argc, char **argv)
{
    if (argc == 3 && std::strcmp(argv[1], kChildFlag) == 0) {
        return runChild(argv[2]);
    }
    TestQuitSignals test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_quitsignals.moc"
