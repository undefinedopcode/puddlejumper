/*
 * test-rexaccount — choosing the account on a Rex server
 * (https://ACCOUNT@host, a rex.as.ACCOUNT subprotocol), and why a server
 * refuses one. Run against a server that lets anonymous callers use your
 * account, e.g. atlantis with an accounts file listing "anonymous" for
 * you:
 *
 *   ./build/test-rexaccount http://127.0.0.1:PORT
 *
 * Dev tool only; never installed.
 */

#include "rexsocket.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>

#include <cstdio>

static int failures = 0;

static void check(bool ok, const char *what, const QString &detail = QString())
{
    std::printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", what, detail.isEmpty() ? "" : ": ",
                qPrintable(detail));
    if (!ok)
        ++failures;
}

struct Outcome {
    bool connected = false;
    QString reason;
};

static Outcome attempt(const QUrl &server)
{
    RexSocket socket;
    Outcome out;
    QEventLoop loop;
    QObject::connect(&socket, &RexSocket::connected, &loop, [&]() {
        out.connected = true;
        loop.quit();
    });
    QObject::connect(&socket, &RexSocket::disconnected, &loop, [&]() {
        out.reason = socket.failureReason();
        loop.quit();
    });
    QTimer::singleShot(10000, &loop, [&]() {
        out.reason = QStringLiteral("(timed out)");
        loop.quit();
    });
    socket.open(server, QStringLiteral("/api/control"), QStringLiteral("rex.control.v1"));
    loop.exec();
    return out;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QString me = qEnvironmentVariable("USER");

    // Addresses.
    const QUrl a = rexaddress::parse(QStringLiteral("alice@build.example:7297"));
    check(a.scheme() == QLatin1String("http") && a.host() == QLatin1String("build.example")
              && rexaddress::account(a) == QLatin1String("alice"),
          "alice@host:port is an http address naming alice", a.toString());
    check(rexaddress::displayName(a) == QLatin1String("alice@build.example:7297"), "its display name",
          rexaddress::displayName(a));
    const QUrl b = rexaddress::parse(QStringLiteral("https://root@build.example"));
    check(rexaddress::account(b) == QLatin1String("root"), "https://root@host names root");
    check(rexaddress::account(rexaddress::parse(QStringLiteral("build.example:7297"))).isEmpty(),
          "no account without one");
    check(rexaddress::account(QUrl(QStringLiteral("unix://x@/tmp/s"))).isEmpty(), "never on a Unix socket");

    if (argc < 2) {
        std::printf("(no server given: skipping the connections)\n");
        return failures ? 1 : 0;
    }
    QUrl server = rexaddress::parse(QString::fromLocal8Bit(argv[1]));

    Outcome plain = attempt(server);
    check(plain.connected, "no account: connects", plain.reason);

    QUrl mine = server;
    mine.setUserName(me);
    Outcome own = attempt(mine);
    check(own.connected, "your own account: connects", own.reason);

    QUrl root = server;
    root.setUserName(QStringLiteral("root"));
    Outcome refused = attempt(root);
    check(!refused.connected && refused.reason.contains(QLatin1String("may not act as root")),
          "root: refused, with the server's reason", refused.reason);

    QUrl other = server;
    other.setUserName(QStringLiteral("no-such-account-x7"));
    Outcome unknown = attempt(other);
    check(!unknown.connected && unknown.reason.contains(QLatin1String("no-such-account-x7")),
          "an account that isn't there: refused, with the server's reason", unknown.reason);

    std::printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
