/*
 * test-rexaccount — choosing the account on a Rex server
 * (https://ACCOUNT@host, a rex.as.ACCOUNT subprotocol), and why a server
 * refuses one. Run against a server that lets anonymous callers use your
 * account, e.g. atlantis with an accounts file listing "anonymous" for
 * you:
 *
 *   ./build/test-rexaccount http://127.0.0.1:PORT
 *
 * A server that asks for an SSH key (atlantis with authorized keys or
 * ssh: principals) is signed in to with ssh-agent's keys; it says which.
 *
 * Given an https address with a self-signed certificate, it also checks
 * trusting a certificate by hand (rextrust); it clears the trusted
 * certificates of its own settings (puddlejumper-test) first.
 *
 * Dev tool only; never installed.
 */

#include "rexclient.h"
#include "rexsocket.h"
#include "rexsshauth.h"

#include <QCoreApplication>
#include <QSettings>
#include <QEventLoop>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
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
    QCoreApplication::setOrganizationName(QStringLiteral("puddlejumper-test"));
    QCoreApplication::setApplicationName(QStringLiteral("test-rexaccount"));
    const QString me = qEnvironmentVariable("USER");
    // An OIDC sign-in's "browser": fetches the sign-in page and follows its
    // redirects (a stand-in identity provider approves at once, and sends
    // it back to the loopback port).
    auto *nam = new QNetworkAccessManager(&app);
    rexoidc::setBrowser([nam](const QUrl &url) {
        std::printf("     (browser) %s\n", qPrintable(url.adjusted(QUrl::RemoveQuery).toString()));
        QNetworkReply *reply = nam->get(QNetworkRequest(url));
        QObject::connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
        return true;
    });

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

    // SSH sign-in's format: a key's fingerprint, as ssh-keygen -l has it.
    const QByteArray blob = QByteArray::fromBase64("AAAAC3NzaC1lZDI1NTE5AAAAIBUDf6rkZb1S+SUtjlz3MLt1QqSWHvkPu6ARObUlVNfE");
    check(rexssh::fingerprint(blob) == QLatin1String("SHA256:0kQcR4R6OwH8Hfes2T60Uz7ZUatnYJNtzIcGyew8zbM"),
          "an SSH key's fingerprint", rexssh::fingerprint(blob));
    check(rexssh::keyType(blob) == "ssh-ed25519", "its type");
    check(rexssh::signedData("ns", "m").startsWith(QByteArray("SSHSIG\0\0\0\2ns\0\0\0\0\0\0\0\6sha512\0\0\0\x40", 30)),
          "what an SSHSIG signature covers");

    if (argc < 2) {
        std::printf("(no server given: skipping the connections)\n");
        return failures ? 1 : 0;
    }
    QUrl server = rexaddress::parse(QString::fromLocal8Bit(argv[1]));

    // https with a certificate this computer doesn't trust (self-signed):
    // refused, with its fingerprint; trusted by hand, accepted; a different
    // one trusted, refused as changed.
    if (server.scheme() == QLatin1String("https")) {
        QSettings().remove(QStringLiteral("rex/trustedCertificates"));
        Outcome first = attempt(server);
        const rextrust::Untrusted u = rextrust::untrusted(server);
        check(!first.connected && !u.sha256.isEmpty() && !u.changed && first.reason.contains(u.sha256),
              "an untrusted certificate: refused, with its SHA-256", first.reason);
        rextrust::trust(server, QStringLiteral("00:11:22"));
        Outcome changed = attempt(server);
        check(!changed.connected && rextrust::untrusted(server).changed
                  && changed.reason.contains(QLatin1String("has changed")),
              "another certificate trusted: refused as changed", changed.reason);
        rextrust::trust(server, u.sha256);
        Outcome trusted = attempt(server);
        check(trusted.connected, "the certificate trusted by hand: connects", trusted.reason);
        check(rextrust::pinned(server) == u.sha256 && rextrust::untrusted(server).sha256.isEmpty(),
              "kept, and no longer noted as refused");
    }

    Outcome plain = attempt(server);
    check(plain.connected, "no account: connects", plain.reason);
    if (const QString with = rexssh::signedInWith(server); !with.isEmpty())
        std::printf("     (signed in with %s)\n", qPrintable(with));

    QUrl mine = server;
    mine.setUserName(me);
    Outcome own = attempt(mine);
    check(own.connected, "your own account: connects", own.reason);
    if (const QString who = rexoidc::signedInAs(server); !who.isEmpty())
        std::printf("     signed in as %s\n", qPrintable(who));

    // Who the server says the connection is, as the Servers menu shows it.
    {
        RexControl control;
        QJsonObject principal;
        QString error;
        QEventLoop loop;
        QTimer::singleShot(10000, &loop, &QEventLoop::quit);
        control.open(mine);
        control.request(QStringLiteral("server.whoami"), {}, [&](const QJsonObject &payload, const QJsonObject &e) {
            principal = payload.value(QLatin1String("principal")).toObject();
            error = e.value(QLatin1String("message")).toString();
            loop.quit();
        });
        loop.exec();
        const rexsignin::Identity id = rexsignin::describe(server, principal);
        std::printf("     whoami: %s · %s%s%s\n", qPrintable(id.who), qPrintable(id.how),
                    id.until.isEmpty() ? "" : " · ", qPrintable(id.until));
        check(!principal.isEmpty() && !id.who.isEmpty() && !id.how.isEmpty(), "who the connection is: described", error);
        const QString kind = principal.value(QLatin1String("kind")).toString();
        if (!rexoidc::signedInAs(server).isEmpty())
            check(kind == QLatin1String("oidc") && id.how.startsWith(QLatin1String("OIDC")) && !id.until.isEmpty()
                      && id.signedIn,
                  "signed in with OIDC: the provider, and until when", id.how + QLatin1String(" / ") + id.until);
        else if (!rexssh::token(server).isEmpty())
            check(kind.startsWith(QLatin1String("ssh")) && id.how.startsWith(QLatin1String("SSH")) && !id.until.isEmpty()
                      && id.signedIn,
                  "signed in with SSH: the key or certificate, and until when", id.how + QLatin1String(" / ") + id.until);
    }

    QUrl root = server;
    root.setUserName(QStringLiteral("root"));
    Outcome refused = attempt(root);
    // With an accounts file, "may not act as root"; without, "not served here".
    check(!refused.connected && refused.reason.contains(QLatin1String("root"))
              && (refused.reason.contains(QLatin1String("may not act as")) || refused.reason.contains(QLatin1String("not served here"))),
          "root: refused, with the server's reason", refused.reason);

    QUrl other = server;
    other.setUserName(QStringLiteral("no-such-account-x7"));
    Outcome unknown = attempt(other);
    check(!unknown.connected && unknown.reason.contains(QLatin1String("no-such-account-x7")),
          "an account that isn't there: refused, with the server's reason", unknown.reason);

    // As the app lists sessions: a call made before the welcome hears the
    // refusal's reason, not just "closed".
    {
        RexControl control;
        QString message;
        QEventLoop loop;
        QTimer::singleShot(10000, &loop, &QEventLoop::quit);
        control.open(root);
        control.request(QStringLiteral("session.list"), {}, [&](const QJsonObject &, const QJsonObject &error) {
            message = error.value(QLatin1String("message")).toString();
            loop.quit();
        });
        loop.exec();
        check(message == refused.reason, "a call waiting on a refused connection: the server's reason", message);
    }

    // Signed in with an identity provider, its ID token renewed once it
    // has expired (with the refresh token: no browser), if asked to wait.
    if (const int wait = qEnvironmentVariableIntValue("TEST_OIDC_RENEW_AFTER"); wait > 0 && !rexoidc::signedInAs(server).isEmpty()) {
        std::printf("     waiting %d s for the ID token to expire\n", wait);
        QEventLoop pause;
        QTimer::singleShot(wait * 1000, &pause, &QEventLoop::quit);
        pause.exec();
        check(rexoidc::idToken(server).isEmpty(), "the ID token has expired");
        Outcome again = attempt(server);
        check(again.connected && !rexoidc::idToken(server).isEmpty(), "connects again with a renewed ID token", again.reason);
    }

    // A saved server taken out: its sign-in goes, the keychain's too.
    if (qEnvironmentVariableIsSet("TEST_REMOVE_SAVED") && !rexoidc::signedInAs(server).isEmpty()) {
        const QString address = server.toString(QUrl::RemoveUserInfo);
        rexoidc::setSavedServers({QStringLiteral("other.example:7297"), address});
        rexoidc::setSavedServers({QStringLiteral("other.example:7297")});
        check(rexoidc::signedInAs(server).isEmpty(), "a saved server taken out: its sign-in forgotten");
    }

    // Signing out forgets every sign-in held for the server (unless asked
    // to keep it: the next run then finds it in the keychain).
    if (rexsignin::signedIn(server) && !qEnvironmentVariableIsSet("TEST_KEEP_SIGNIN")) {
        rexsignin::forget(server);
        check(!rexsignin::signedIn(server) && rexssh::token(server).isEmpty() && rexoidc::signedInAs(server).isEmpty(),
              "signed out: nothing kept for the server");
    }

    // What went to the keychain gets there before quitting.
    for (int i = 0; i < 100 && rexoidc::keychainPending() > 0; ++i) {
        QEventLoop pause;
        QTimer::singleShot(50, &pause, &QEventLoop::quit);
        pause.exec();
    }
    if (rexoidc::keychainPending() > 0)
        std::printf("     (keychain jobs still under way at exit)\n");

    std::printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
