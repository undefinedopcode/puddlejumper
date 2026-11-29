/*
 * puddlejumper — Qt Widgets port.
 *
 * Distributed under the terms of the GNU General Public License v2 or later.
 */

#include "rexsocket.h"
#include "rexsshauth.h"

#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QHash>
#include <QRandomGenerator>
#include <QSettings>
#include <QSslCertificate>
#include <QSslError>
#include <QTimer>
#include <QWebSocket>
#include <QWebSocketHandshakeOptions>
#include <QtEndian>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sddl.h>
#include <system_error>
#endif

// ---- Addresses. -------------------------------------------------------------

namespace rexaddress {

#ifdef Q_OS_WIN
namespace {
// The account's SID, S-1-5-21-..., as Rex names its pipe by.
QString userSid()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return {};
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    QByteArray buffer(int(size), 0);
    QString sid;
    if (size && GetTokenInformation(token, TokenUser, buffer.data(), size, &size)) {
        LPWSTR text = nullptr;
        if (ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER *>(buffer.data())->User.Sid, &text)) {
            sid = QString::fromWCharArray(text);
            LocalFree(text);
        }
    }
    CloseHandle(token);
    return sid;
}

const QString kPipePrefix = QStringLiteral("\\\\.\\pipe\\");
} // namespace
#endif

QString defaultSocket()
{
#ifdef Q_OS_WIN
    const QString sid = userSid();
    return sid.isEmpty() ? QString() : kPipePrefix + QStringLiteral("rex-") + sid;
#endif
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (runtime.isEmpty())
        return {};
    return QDir(runtime).filePath(QStringLiteral("rex/server.sock"));
}

QUrl parse(const QString &typed)
{
    QString t = typed.trimmed();
    if (t.isEmpty())
        return {};
#ifdef Q_OS_WIN
    if (t == QLatin1String("unix:") || t == QLatin1String("unix://") || t == QLatin1String("npipe:")
        || t == QLatin1String("npipe://"))
        t = defaultSocket();
    // A pipe, as Windows writes it or as Rex does.
    for (const QString &prefix : {kPipePrefix, QStringLiteral("//./pipe/"), QStringLiteral("npipe:////./pipe/"),
                                  QStringLiteral("npipe://./pipe/")}) {
        if (t.startsWith(prefix, Qt::CaseInsensitive)) {
            const QString name = t.mid(prefix.size());
            if (name.isEmpty() || name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')))
                return {};
            QUrl url;
            url.setScheme(QStringLiteral("npipe"));
            url.setPath(QLatin1Char('/') + name);
            return url;
        }
    }
#endif
    if (t.startsWith(QLatin1Char('/')))
        t.prepend(QLatin1String("unix://"));
    if (t == QLatin1String("unix:") || t == QLatin1String("unix://")) {
        const QString path = defaultSocket();
        if (path.isEmpty())
            return {};
        t = QLatin1String("unix://") + path;
    }
    if (!t.contains(QLatin1String("://")))
        t.prepend(QLatin1String("http://"));
    const QUrl url(t);
    return isValid(url) ? url : QUrl();
}

bool isUnix(const QUrl &server)
{
    return server.scheme() == QLatin1String("unix") || server.scheme() == QLatin1String("npipe");
}

QString socketPath(const QUrl &server)
{
    if (server.scheme() == QLatin1String("npipe"))
        return QStringLiteral("\\\\.\\pipe\\") + server.path().mid(1);
    return isUnix(server) ? server.path() : QString();
}

bool isValid(const QUrl &server)
{
    if (!server.isValid())
        return false;
    if (server.scheme() == QLatin1String("npipe"))
        return server.path().size() > 1 && server.path().indexOf(QLatin1Char('/'), 1) < 0;
    if (isUnix(server))
        return server.path().startsWith(QLatin1Char('/'));
    const QString scheme = server.scheme();
    return (scheme == QLatin1String("http") || scheme == QLatin1String("https")) && !server.host().isEmpty();
}

QString account(const QUrl &server)
{
    return isUnix(server) ? QString() : server.userName();
}

QString displayName(const QUrl &server)
{
    if (!isUnix(server))
        return server.authority();
    QString path = socketPath(server);
    const QString home = QDir::homePath();
    if (path.startsWith(home + QLatin1Char('/')))
        path = QLatin1Char('~') + path.mid(home.size());
    return path;
}

} // namespace rexaddress

// ---- Certificates trusted by hand. ------------------------------------------

namespace rextrust {

namespace {
const QString kSetting = QStringLiteral("rex/trustedCertificates");
QHash<QString, Untrusted> &refused()
{
    static QHash<QString, Untrusted> seen;
    return seen;
}
} // namespace

QString key(const QUrl &server)
{
    if (server.scheme() != QLatin1String("https") && server.scheme() != QLatin1String("wss"))
        return {};
    return server.host().toLower() + QLatin1Char(':') + QString::number(server.port(443));
}

QString pinned(const QUrl &server)
{
    const QString k = key(server);
    return k.isEmpty() ? QString() : QSettings().value(kSetting).toMap().value(k).toString();
}

void trust(const QUrl &server, const QString &sha256)
{
    const QString k = key(server);
    if (k.isEmpty())
        return;
    QSettings settings;
    QVariantMap map = settings.value(kSetting).toMap();
    map.insert(k, sha256);
    settings.setValue(kSetting, map);
    refused().remove(k);
}

QString fingerprint(const QByteArray &der)
{
    const QByteArray hex = QCryptographicHash::hash(der, QCryptographicHash::Sha256).toHex().toUpper();
    QString out;
    for (qsizetype i = 0; i < hex.size(); i += 2) {
        if (i)
            out += QLatin1Char(':');
        out += QString::fromLatin1(hex.mid(i, 2));
    }
    return out;
}

Untrusted untrusted(const QUrl &server)
{
    return refused().value(key(server));
}

// Whether to go on despite these errors: the certificate is the one trusted
// by hand. Otherwise it is noted, for untrusted(), and the reason given.
bool accept(const QUrl &server, const QList<QSslError> &errors, const QSslCertificate &peer, QString *reason)
{
    QSslCertificate cert = peer;
    if (cert.isNull() && !errors.isEmpty())
        cert = errors.first().certificate();
    const QString sha = cert.isNull() ? QString() : fingerprint(cert.toDer());
    const QString pin = pinned(server);
    if (!sha.isEmpty() && sha == pin)
        return true;
    QStringList problems;
    for (const QSslError &e : errors)
        if (!problems.contains(e.errorString()))
            problems << e.errorString();
    Untrusted u{sha, problems.join(QLatin1String("; ")), !pin.isEmpty()};
    if (const QString k = key(server); !k.isEmpty() && !sha.isEmpty())
        refused().insert(k, u);
    if (reason) {
        *reason = u.changed ? QObject::tr("the server's certificate has changed since you trusted it (now SHA-256 %1)").arg(sha)
                            : QObject::tr("%1 (certificate SHA-256 %2)").arg(u.problem, sha);
    }
    return false;
}

} // namespace rextrust

// ---- The socket. ------------------------------------------------------------

namespace {

constexpr quint8 kContinuation = 0x0, kText = 0x1, kBinary = 0x2, kClose = 0x8, kPing = 0x9, kPong = 0xA;

QByteArray acceptFor(const QByteArray &key)
{
    return QCryptographicHash::hash(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", QCryptographicHash::Sha1)
        .toBase64();
}

// Why a server refused a connection, from its reply's body: Rex answers
// {"error": "...", "code": "..."} (an account it won't serve, say).
QString refusalMessage(const QByteArray &body)
{
    const QJsonObject o = QJsonDocument::fromJson(body).object();
    return o.value(QLatin1String("error")).toString();
}

// A header's value from an HTTP response head ("" when absent).
QByteArray header(const QByteArray &head, const QByteArray &name)
{
    for (const QByteArray &line : head.split('\n')) {
        const int colon = line.indexOf(':');
        if (colon > 0 && line.left(colon).trimmed().toLower() == name.toLower())
            return line.mid(colon + 1).trimmed();
    }
    return {};
}

} // namespace

RexSocket::RexSocket(QObject *parent)
    : QObject(parent)
{
}

RexSocket::~RexSocket()
{
    if (m_local)
        m_local->disconnect(this);
    if (m_web)
        m_web->disconnect(this);
}

void RexSocket::open(const QUrl &server, const QString &path, const QString &subprotocol)
{
    m_path = path;
    m_subprotocol = subprotocol;
    m_server = server;
    if (!rexaddress::isUnix(server)) {
        openWeb();
        return;
    }
    m_local = new QLocalSocket(this);
    connect(m_local, &QLocalSocket::connected, this, &RexSocket::onLocalConnected);
    connect(m_local, &QLocalSocket::readyRead, this, &RexSocket::onLocalData);
    connect(m_local, &QLocalSocket::bytesWritten, this, &RexSocket::bytesWritten);
    connect(m_local, &QLocalSocket::disconnected, this, &RexSocket::onLocalGone);
    connect(m_local, &QLocalSocket::errorOccurred, this, &RexSocket::onLocalGone);
    // From the event loop: a Unix socket can connect inside the call, before
    // the caller has connected to connected().
    const QString socket = rexaddress::socketPath(server);
#ifdef Q_OS_WIN
    // A named pipe. QLocalSocket opens one anonymously (so the server can't
    // act as us), but Rex tells who is calling by the pipe's client, and
    // refuses one it can't: opened here at the identification level, which
    // lets the server see who we are and nothing more.
    QTimer::singleShot(0, this, [this, socket]() {
        if (!m_local || m_done)
            return;
        const std::wstring name = socket.toStdWString();
        HANDLE pipe = INVALID_HANDLE_VALUE;
        for (int tries = 0; tries < 50; ++tries) {
            pipe = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                               FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
            if (pipe != INVALID_HANDLE_VALUE || GetLastError() != ERROR_PIPE_BUSY)
                break;
            WaitNamedPipeW(name.c_str(), 100);  // every instance taken: wait for one
        }
        if (pipe == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            finish(error == ERROR_FILE_NOT_FOUND ? tr("no server is listening there")
                                               : QString::fromStdString(std::system_category().message(int(error))).trimmed());
            return;
        }
        if (!m_local->setSocketDescriptor(qintptr(pipe))) {
            CloseHandle(pipe);
            finish(m_local->errorString());
            return;
        }
        onLocalConnected();
    });
#else
    QTimer::singleShot(0, this, [this, socket]() {
        if (m_local && !m_done)
            m_local->connectToServer(socket);
    });
#endif
}

void RexSocket::openWeb()
{
    // Behind an auth proxy: its sign-in first, unless it's been done.
    if (!m_proxyTried && !rexproxy::command(m_server).isEmpty() && rexproxy::headers(m_server).isEmpty()) {
        proxySignIn(QString());
        return;
    }
    const QUrl server = m_server;
    const QString path = m_path, subprotocol = m_subprotocol;
    // The account to use (https://ACCOUNT@host), offered as Rex's
    // clients do: a rex.as.ACCOUNT subprotocol beside the protocol.
    QStringList protocols{subprotocol};
    if (const QString account = rexaddress::account(server); !account.isEmpty())
        protocols << QLatin1String("rex.as.") + account;
    // An empty origin: no Origin header (a Rex server refuses Origins
    // it doesn't allow).
    m_web = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    m_web->setMaxAllowedIncomingMessageSize(m_maxMessage);
    connect(m_web, &QWebSocket::connected, this, &RexSocket::connected);
    connect(m_web, &QWebSocket::textMessageReceived, this, &RexSocket::textMessageReceived);
    connect(m_web, &QWebSocket::binaryMessageReceived, this, &RexSocket::binaryMessageReceived);
    connect(m_web, &QWebSocket::bytesWritten, this, [this](qint64 n) {
        m_queued = std::max<qint64>(0, m_queued - n);
        emit bytesWritten();
    });
    auto gone = [this](bool error) {
        if (m_done || m_asking)
            return;
        QString reason = m_web->closeReason();
        if (reason.isEmpty() && m_web->error() != QAbstractSocket::UnknownSocketError)
            reason = m_web->errorString();
        // A connection lost without a close frame: QWebSocket still
        // says 1000 then, so the error says so instead.
        m_closeCode = error ? 1006 : int(m_web->closeCode());
        // https:// to a server that answers in plain http: OpenSSL says
        // "wrong version number" (or "packet length too long").
        const bool plain = m_web->error() == QAbstractSocket::SslHandshakeFailedError
            && (reason.contains(QLatin1String("wrong version number")) || reason.contains(QLatin1String("packet length too long"))
                || reason.contains(QLatin1String("http request")));
        if (plain) {
            QUrl http = m_server;
            http.setScheme(QStringLiteral("http"));
            http.setPath(QString());
            reason = tr("%1 answered without TLS: it isn't an https endpoint. Try %2")
                         .arg(rexaddress::displayName(m_server), http.toString(QUrl::RemoveUserInfo));
        }
        if (!m_tlsReason.isEmpty())
            reason = m_tlsReason;  // the certificate: no point asking again
        else if (error && !m_opened && !m_asking && !plain) {
            askWhyRefused(reason);
            return;
        }
        finish(reason);
    };
    connect(m_web, &QWebSocket::connected, this, [this]() { m_opened = true; });
    connect(m_web, &QWebSocket::sslErrors, this, [this, server](const QList<QSslError> &errors) {
        if (rextrust::accept(server, errors, m_web->sslConfiguration().peerCertificate(), &m_tlsReason))
            m_web->ignoreSslErrors();
    });
    connect(m_web, &QWebSocket::disconnected, this, [gone]() { gone(false); });
    connect(m_web, &QWebSocket::errorOccurred, this, [gone]() { gone(true); });
    QUrl url = server;
    url.setScheme(server.scheme() == QLatin1String("https") ? QStringLiteral("wss") : QStringLiteral("ws"));
    url.setPath(path);
    url.setQuery(QString());
    url.setFragment(QString());
    url.setUserInfo(QString());  // an account, not credentials
    m_request = QNetworkRequest(url);
    // What gets through an auth proxy, as its sign-in command said.
    bool authorization = false;
    for (const auto &h : rexproxy::headers(server)) {
        m_request.setRawHeader(h.first, h.second);
        authorization = authorization || h.first.compare("Authorization", Qt::CaseInsensitive) == 0;
    }
    // Signed in with an identity provider, or an SSH key: the token goes
    // with every connection.
    if (const QString id = rexoidc::idToken(server); !id.isEmpty() && !authorization) {
        m_request.setRawHeader("Authorization", "Bearer " + id.toUtf8());
        authorization = true;
    }
    if (const QString token = rexssh::token(server); !token.isEmpty() && !authorization)
        m_request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    m_protocols = protocols;
    QWebSocketHandshakeOptions options;
    options.setSubprotocols(protocols);
    m_web->open(m_request, options);
}

// QWebSocket doesn't tell what a refused handshake's reply said. Asking
// again over plain HTTP, with the same protocols, gets the same refusal
// with its reason ({"error": ...}); a server that would have accepted
// answers otherwise (426), and the WebSocket's own error stands.
void RexSocket::askWhyRefused(const QString &fallback)
{
    m_asking = true;
    auto *nam = new QNetworkAccessManager(this);
    QNetworkRequest request = m_request;
    QUrl url = request.url();
    url.setScheme(url.scheme() == QLatin1String("wss") ? QStringLiteral("https") : QStringLiteral("http"));
    request.setUrl(url);
    request.setRawHeader("Sec-WebSocket-Protocol", m_protocols.join(QLatin1String(", ")).toUtf8());
    request.setTransferTimeout(5000);
    // A proxy's redirect to its sign-in page is the answer, not a page to get.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    QNetworkReply *reply = nam->get(request);
    const QUrl server = url;
    connect(reply, &QNetworkReply::sslErrors, this, [reply, server](const QList<QSslError> &errors) {
        if (rextrust::accept(server, errors, reply->sslConfiguration().peerCertificate(), nullptr))
            reply->ignoreSslErrors();
    });
    connect(reply, &QNetworkReply::finished, this, [this, nam, reply, fallback]() {
        const QJsonObject refusal = QJsonDocument::fromJson(reply->readAll()).object();
        const QString why = refusal.value(QLatin1String("error")).toString();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QUrl location = reply->url().resolved(QUrl::fromEncoded(reply->rawHeader("Location")));
        reply->deleteLater();
        nam->deleteLater();
        // Not the server's refusal (it says why): a sign-in page in front
        // of it, sent to or refused by.
        if (why.isEmpty() && (status / 100 == 3 || status == 401 || status == 403)) {
            location.setQuery(QString());
            location.setFragment(QString());
            const QString page = status / 100 == 3 && location.isValid()
                ? tr("HTTP %1 to %2").arg(status).arg(location.toString())
                : tr("HTTP %1").arg(status);
            if (rexproxy::command(m_server).isEmpty()) {
                finish(tr("%1: a sign-in page in front of the server, it seems; give the server a sign-in "
                          "command (Settings \u203a Servers) to get through it").arg(page));
            } else if (!m_proxyTried) {
                proxySignIn(page);  // what it printed may have expired
            } else {
                finish(tr("%1: the sign-in page in front of the server didn't take what the sign-in "
                          "command printed").arg(page));
            }
            return;
        }
        // Refused, and told that signing in might help: with an SSH key,
        // then with an identity provider.
        const QJsonArray methods = refusal.value(QLatin1String("methods")).toArray();
        m_offersOidc = methods.contains(QLatin1String("oidc"));
        if (methods.contains(QLatin1String("ssh")) && !m_signInTried) {
            signIn(why);
            return;
        }
        if (m_offersOidc && !m_oidcTried) {
            oidcSignIn(why);
            return;
        }
        finish(why.isEmpty() ? fallback : why);
    });
}

void RexSocket::signIn(const QString &refusal)
{
    m_signInTried = true;
    rexssh::forget(m_server);  // a token it no longer takes
    auto *signIn = new RexSshSignIn(m_server, this);
    connect(signIn, &RexSshSignIn::signedIn, this, [this]() {
        if (!m_done)
            reopenWeb();
    });
    connect(signIn, &RexSshSignIn::failed, this, [this, refusal](const QString &why) {
        if (m_offersOidc && !m_oidcTried) {
            oidcSignIn(refusal);  // no key would do: an identity provider might
            return;
        }
        finish(refusal.isEmpty() ? tr("signing in: %1").arg(why) : tr("%1; signing in: %2").arg(refusal, why));
    });
    signIn->start();
}

void RexSocket::proxySignIn(const QString &refusal)
{
    m_proxyTried = true;
    rexproxy::forget(m_server);
    auto *run = new RexProxySignIn(m_server, this);
    connect(run, &RexProxySignIn::signedIn, this, [this]() {
        if (!m_done)
            reopenWeb();
    });
    connect(run, &RexProxySignIn::failed, this, [this, refusal](const QString &why) {
        finish(refusal.isEmpty() ? why : tr("%1; %2").arg(refusal, why));
    });
    run->start();
}

void RexSocket::oidcSignIn(const QString &refusal)
{
    m_oidcTried = true;
    auto *run = new RexOidcSignIn(m_server, this);
    connect(run, &RexOidcSignIn::signedIn, this, [this]() {
        if (!m_done)
            reopenWeb();
    });
    connect(run, &RexOidcSignIn::failed, this, [this, refusal](const QString &why) {
        finish(refusal.isEmpty() ? tr("signing in: %1").arg(why) : tr("%1; signing in: %2").arg(refusal, why));
    });
    run->start();
}

void RexSocket::reopenWeb()
{
    if (m_web) {
        m_web->disconnect(this);
        m_web->deleteLater();
        m_web = nullptr;
    }
    m_opened = m_asking = false;
    m_tlsReason.clear();
    openWeb();
}

void RexSocket::sendTextMessage(const QString &text)
{
    if (m_web)
        m_web->sendTextMessage(text);
    else if (m_upgraded && !m_closing)
        sendFrame(kText, text.toUtf8());
}

qint64 RexSocket::bytesToWrite() const
{
    if (m_web)
        return m_queued;
    return m_local ? m_local->bytesToWrite() : 0;
}

void RexSocket::sendBinaryMessage(const QByteArray &data)
{
    if (m_web) {
        m_queued += data.size();
        m_web->sendBinaryMessage(data);
    } else if (m_upgraded && !m_closing) {
        sendFrame(kBinary, data);
    }
}

void RexSocket::abort()
{
    if (!m_web && !m_local)
        finish(tr("cancelled"));  // still signing in
    if (m_web)
        m_web->abort();
    if (m_local)
        m_local->abort();
}

void RexSocket::close()
{
    if (!m_web && !m_local)
        finish(tr("cancelled"));  // still signing in
    if (m_web)
        m_web->close();
    if (m_local) {
        if (m_upgraded && !m_closing) {
            QByteArray normal(2, Qt::Uninitialized);
            qToBigEndian<quint16>(1000, reinterpret_cast<uchar *>(normal.data()));
            sendFrame(kClose, normal);
            m_closing = true;
        }
        m_local->disconnectFromServer();
    }
}

QString RexSocket::failureReason() const
{
    return m_reason;
}

void RexSocket::finish(const QString &reason)
{
    if (m_done)
        return;
    m_done = true;
    m_reason = reason;
    emit disconnected();
}

// ---- Over a Unix socket. ----------------------------------------------------

void RexSocket::onLocalConnected()
{
    QByteArray nonce(16, Qt::Uninitialized);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(nonce.data()), 4);
    m_key = nonce.toBase64();
    QByteArray request = "GET " + m_path.toUtf8() + " HTTP/1.1\r\n"
                         "Host: localhost\r\n"
                         "Upgrade: websocket\r\n"
                         "Connection: Upgrade\r\n"
                         "Sec-WebSocket-Version: 13\r\n"
                         "Sec-WebSocket-Key: " + m_key + "\r\n";
    if (!m_subprotocol.isEmpty())
        request += "Sec-WebSocket-Protocol: " + m_subprotocol.toUtf8() + "\r\n";
    request += "\r\n";
    m_local->write(request);
}

void RexSocket::onLocalData()
{
    m_buffer += m_local->readAll();
    if (!m_upgraded && !readHandshake())
        return;
    readFrames();
}

void RexSocket::onLocalGone()
{
    QString reason = m_reason;
    if (reason.isEmpty() && m_local && m_local->error() != QLocalSocket::UnknownSocketError
        && m_local->error() != QLocalSocket::PeerClosedError)
        reason = m_local->errorString();
    finish(reason);
}

bool RexSocket::readHandshake()
{
    const qsizetype end = m_buffer.indexOf("\r\n\r\n");
    if (end < 0) {
        if (m_buffer.size() > 16384)
            m_local->abort();
        return false;
    }
    const QByteArray head = m_buffer.left(end);
    m_buffer.remove(0, end + 4);
    const QByteArray status = head.left(head.indexOf('\r'));
    const QList<QByteArray> parts = status.split(' ');
    if (parts.size() < 2 || parts.at(1) != "101") {
        // Refused: the status line says why (a 4xx with a message, say),
        // or Rex's {"error": ...} reply.
        m_reason = QString::fromUtf8(status.mid(status.indexOf(' ') + 1));
        if (const QString why = refusalMessage(m_buffer); !why.isEmpty())
            m_reason = why;
        else if (!m_buffer.isEmpty())
            m_reason += QLatin1String(": ") + QString::fromUtf8(m_buffer.left(200)).trimmed();
        m_local->abort();
        return false;
    }
    if (header(head, "Sec-WebSocket-Accept") != acceptFor(m_key)) {
        m_reason = tr("the server's WebSocket handshake didn't match");
        m_local->abort();
        return false;
    }
    if (!m_subprotocol.isEmpty() && header(head, "Sec-WebSocket-Protocol") != m_subprotocol.toUtf8()) {
        m_reason = tr("the server doesn't speak %1").arg(m_subprotocol);
        m_local->abort();
        return false;
    }
    m_upgraded = true;
    emit connected();
    return m_local != nullptr;  // still here (a slot may have closed it)
}

void RexSocket::readFrames()
{
    while (m_local && !m_done) {
        if (m_buffer.size() < 2)
            return;
        const auto *b = reinterpret_cast<const uchar *>(m_buffer.constData());
        const bool fin = b[0] & 0x80;
        const quint8 opcode = b[0] & 0x0F;
        const bool masked = b[1] & 0x80;
        quint64 length = b[1] & 0x7F;
        qsizetype at = 2;
        if (length == 126) {
            if (m_buffer.size() < 4)
                return;
            length = qFromBigEndian<quint16>(b + 2);
            at = 4;
        } else if (length == 127) {
            if (m_buffer.size() < 10)
                return;
            length = qFromBigEndian<quint64>(b + 2);
            at = 10;
        }
        if (length > quint64(m_maxMessage)) {
            m_reason = tr("a message from the server was too large");
            m_local->abort();
            return;
        }
        uchar mask[4] = {0, 0, 0, 0};
        if (masked) {
            if (m_buffer.size() < at + 4)
                return;
            memcpy(mask, b + at, 4);
            at += 4;
        }
        if (quint64(m_buffer.size() - at) < length)
            return;
        QByteArray payload = m_buffer.mid(at, qsizetype(length));
        m_buffer.remove(0, at + qsizetype(length));
        if (masked)
            for (qsizetype i = 0; i < payload.size(); ++i)
                payload[i] = char(payload[i] ^ mask[i % 4]);

        switch (opcode) {
        case kPing:
            sendFrame(kPong, payload);
            break;
        case kPong:
            break;
        case kClose:
            m_closeCode = payload.size() >= 2 ? qFromBigEndian<quint16>(reinterpret_cast<const uchar *>(payload.constData()))
                                              : 1005;
            if (payload.size() > 2 && m_reason.isEmpty())
                m_reason = QString::fromUtf8(payload.mid(2));
            if (!m_closing) {
                sendFrame(kClose, payload.left(2));
                m_closing = true;
            }
            m_local->disconnectFromServer();
            return;
        case kText:
        case kBinary:
        case kContinuation: {
            if (opcode != kContinuation) {
                m_messageOpcode = opcode;
                m_message = payload;
            } else {
                m_message += payload;
            }
            if (m_message.size() > m_maxMessage) {
                m_reason = tr("a message from the server was too large");
                m_local->abort();
                return;
            }
            if (!fin)
                break;
            const QByteArray message = std::exchange(m_message, QByteArray());
            if (m_messageOpcode == kText)
                emit textMessageReceived(QString::fromUtf8(message));
            else
                emit binaryMessageReceived(message);
            break;
        }
        default:
            m_reason = tr("the server sent a frame this client doesn't know");
            m_local->abort();
            return;
        }
    }
}

void RexSocket::sendFrame(quint8 opcode, const QByteArray &payload)
{
    if (!m_local)
        return;
    // A client's frames are masked (RFC 6455 5.3), whole (FIN), unfragmented.
    QByteArray frame;
    frame.reserve(payload.size() + 14);
    frame.append(char(0x80 | opcode));
    const qsizetype n = payload.size();
    if (n < 126) {
        frame.append(char(0x80 | n));
    } else if (n <= 0xFFFF) {
        frame.append(char(0x80 | 126));
        uchar len[2];
        qToBigEndian<quint16>(quint16(n), len);
        frame.append(reinterpret_cast<const char *>(len), 2);
    } else {
        frame.append(char(0x80 | 127));
        uchar len[8];
        qToBigEndian<quint64>(quint64(n), len);
        frame.append(reinterpret_cast<const char *>(len), 8);
    }
    const quint32 key = QRandomGenerator::global()->generate();
    uchar mask[4];
    memcpy(mask, &key, 4);
    frame.append(reinterpret_cast<const char *>(mask), 4);
    const qsizetype start = frame.size();
    frame.append(payload);
    char *p = frame.data() + start;
    for (qsizetype i = 0; i < n; ++i)
        p[i] = char(p[i] ^ mask[i % 4]);
    m_local->write(frame);
}
