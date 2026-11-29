/*
 * puddlejumper — Qt Widgets port.
 *
 * Distributed under the terms of the GNU General Public License v2 or later.
 */

#include "rexsshauth.h"
#include "rexsocket.h"

#include <QCryptographicHash>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSslError>
#include <QTimer>
#include <QtEndian>

namespace {

constexpr int kVersion = 1;
const QByteArray kNamespace = "rex-auth@atlantis";
constexpr int kMaxKeys = 8;

// ssh-agent messages.
constexpr char kFailure = 5, kRequestIdentities = 11, kIdentitiesAnswer = 12, kSignRequest = 13, kSignResponse = 14;
constexpr quint32 kRsaSha512 = 4;

QByteArray u32(quint32 v)
{
    QByteArray b(4, Qt::Uninitialized);
    qToBigEndian(v, b.data());
    return b;
}

// SSH's string: a length, then the bytes.
QByteArray sshString(const QByteArray &s)
{
    return u32(quint32(s.size())) + s;
}

// Reads an SSH string at *pos; false if there isn't one.
bool readString(const QByteArray &b, int *pos, QByteArray *out)
{
    if (*pos + 4 > b.size())
        return false;
    const quint32 n = qFromBigEndian<quint32>(b.constData() + *pos);
    if (n > quint32(b.size() - *pos - 4))
        return false;
    *out = b.mid(*pos + 4, int(n));
    *pos += 4 + int(n);
    return true;
}

struct Signin {
    QString token, with;
};

QHash<QString, Signin> &signIns()
{
    static QHash<QString, Signin> h;
    return h;
}

// host:port of a server, for the sign-ins.
QString signInKey(const QUrl &server)
{
    return server.host().toLower() + QLatin1Char(':')
        + QString::number(server.port(server.scheme() == QLatin1String("https") ? 443 : 80));
}

} // namespace

// ---- The format. ------------------------------------------------------------

namespace rexssh {

QString token(const QUrl &server)
{
    return signIns().value(signInKey(server)).token;
}

QString signedInWith(const QUrl &server)
{
    return signIns().value(signInKey(server)).with;
}

void forget(const QUrl &server)
{
    signIns().remove(signInKey(server));
}

QByteArray message(const QString &challenge, const QString &hostId)
{
    return "atlantis ssh sign-in v1\n" + hostId.toUtf8() + '\n' + challenge.toUtf8() + '\n';
}

QByteArray signedData(const QByteArray &nameSpace, const QByteArray &message)
{
    return "SSHSIG" + sshString(nameSpace) + sshString({}) + sshString("sha512")
        + sshString(QCryptographicHash::hash(message, QCryptographicHash::Sha512));
}

QByteArray sshsig(const QByteArray &keyBlob, const QByteArray &nameSpace, const QByteArray &signature)
{
    return "SSHSIG" + u32(1) + sshString(keyBlob) + sshString(nameSpace) + sshString({}) + sshString("sha512")
        + sshString(signature);
}

QString fingerprint(const QByteArray &keyBlob)
{
    QByteArray b64 = QCryptographicHash::hash(keyBlob, QCryptographicHash::Sha256).toBase64();
    while (b64.endsWith('='))
        b64.chop(1);
    return QLatin1String("SHA256:") + QString::fromLatin1(b64);
}

QByteArray keyType(const QByteArray &keyBlob)
{
    int pos = 0;
    QByteArray type;
    readString(keyBlob, &pos, &type);
    return type;
}

} // namespace rexssh

// ---- ssh-agent. -------------------------------------------------------------

SshAgent::SshAgent(QObject *parent)
    : QObject(parent)
{
}

QString SshAgent::address()
{
    const QString sock = qEnvironmentVariable("SSH_AUTH_SOCK");
#ifdef Q_OS_WIN
    if (sock.isEmpty())
        return QStringLiteral("\\\\.\\pipe\\openssh-ssh-agent");
#endif
    return sock;
}

void SshAgent::request(const QByteArray &body, std::function<void(const QByteArray &, const QString &)> done)
{
    const QString where = address();
    if (where.isEmpty()) {
        done({}, tr("no ssh-agent is running (SSH_AUTH_SOCK)"));
        return;
    }
    m_done = std::move(done);
    m_buffer.clear();
    if (!m_socket) {
        m_socket = new QLocalSocket(this);
        connect(m_socket, &QLocalSocket::readyRead, this, [this]() {
            m_buffer += m_socket->readAll();
            if (m_buffer.size() < 4)
                return;
            const quint32 n = qFromBigEndian<quint32>(m_buffer.constData());
            if (quint32(m_buffer.size() - 4) < n)
                return;
            const QByteArray reply = m_buffer.mid(4, int(n));
            m_buffer.remove(0, 4 + int(n));
            if (auto d = std::exchange(m_done, nullptr))
                d(reply, {});
        });
        connect(m_socket, &QLocalSocket::errorOccurred, this, [this]() {
            if (auto d = std::exchange(m_done, nullptr))
                d({}, tr("ssh-agent: %1").arg(m_socket->errorString()));
        });
    }
    const QByteArray framed = u32(quint32(body.size())) + body;
    if (m_socket->state() == QLocalSocket::ConnectedState) {
        m_socket->write(framed);
        return;
    }
    connect(m_socket, &QLocalSocket::connected, this, [this, framed]() { m_socket->write(framed); },
            Qt::SingleShotConnection);
    m_socket->connectToServer(where);
}

void SshAgent::list(std::function<void(const QList<Identity> &, const QString &)> done)
{
    request(QByteArray(1, kRequestIdentities), [done](const QByteArray &reply, const QString &error) {
        if (!error.isEmpty())
            return done({}, error);
        if (reply.isEmpty() || reply.at(0) != kIdentitiesAnswer || reply.size() < 5)
            return done({}, tr("ssh-agent would not list its keys"));
        const quint32 n = qFromBigEndian<quint32>(reply.constData() + 1);
        QList<Identity> keys;
        int pos = 5;
        for (quint32 i = 0; i < n; ++i) {
            QByteArray blob, comment;
            if (!readString(reply, &pos, &blob) || !readString(reply, &pos, &comment))
                break;
            keys.append({blob, QString::fromUtf8(comment)});
        }
        done(keys, {});
    });
}

void SshAgent::sign(const QByteArray &keyBlob, const QByteArray &data,
                    std::function<void(const QByteArray &, const QString &)> done)
{
    const QByteArray type = rexssh::keyType(keyBlob);
    const quint32 flags = type == "ssh-rsa" || type == "ssh-rsa-cert-v01@openssh.com" ? kRsaSha512 : 0;
    const QByteArray body = QByteArray(1, kSignRequest) + sshString(keyBlob) + sshString(data) + u32(flags);
    request(body, [done, keyBlob](const QByteArray &reply, const QString &error) {
        if (!error.isEmpty())
            return done({}, error);
        int pos = 1;
        QByteArray sig;
        if (reply.isEmpty() || reply.at(0) != kSignResponse || !readString(reply, &pos, &sig)) {
            Q_UNUSED(kFailure);
            return done({}, tr("ssh-agent would not sign with %1").arg(rexssh::fingerprint(keyBlob)));
        }
        done(sig, {});
    });
}

// ---- Signing in. ------------------------------------------------------------

RexSshSignIn::RexSshSignIn(const QUrl &server, QObject *parent)
    : QObject(parent)
    , m_original(server)
{
    m_server = server;
    m_server.setUserInfo(QString());
    m_server.setPath(QString());
    m_server.setQuery(QString());
    m_server.setFragment(QString());
    if (m_server.scheme() == QLatin1String("wss"))
        m_server.setScheme(QStringLiteral("https"));
    else if (m_server.scheme() == QLatin1String("ws"))
        m_server.setScheme(QStringLiteral("http"));
    m_agent = new SshAgent(this);
    m_nam = new QNetworkAccessManager(this);
}

void RexSshSignIn::start()
{
    m_agent->list([this](const QList<SshAgent::Identity> &keys, const QString &error) {
        if (!error.isEmpty())
            return fail(error);
        if (keys.isEmpty())
            return fail(tr("ssh-agent has no keys (add one with ssh-add)"));
        // Certificates first: a key's certificate says more than the key.
        QList<SshAgent::Identity> certs, plain;
        for (const SshAgent::Identity &k : keys)
            (rexssh::keyType(k.blob).endsWith("-cert-v01@openssh.com") ? certs : plain).append(k);
        m_keys = (certs + plain).mid(0, kMaxKeys);
        tryKey();
    });
}

void RexSshSignIn::fail(const QString &reason)
{
    emit failed(reason);
    deleteLater();
}

static QString refusalOf(const QByteArray &reply)
{
    return QJsonDocument::fromJson(reply).object().value(QLatin1String("error")).toString();
}

void RexSshSignIn::tryKey()
{
    if (m_next >= m_keys.size())
        return fail(tr("none of ssh-agent's keys may sign in: %1").arg(m_refusals.join(QLatin1String("; "))));
    const SshAgent::Identity key = m_keys.at(m_next++);
    post(QStringLiteral("/api/auth/ssh/challenge"), {}, [this, key](int status, const QByteArray &reply, const QString &error) {
        const QJsonObject ch = QJsonDocument::fromJson(reply).object();
        if (status != 200) {
            const QString why = refusalOf(reply);
            return fail(why.isEmpty() ? error : why);
        }
        if (ch.value(QLatin1String("version")).toInt() != kVersion
            || ch.value(QLatin1String("namespace")).toString().toUtf8() != kNamespace)
            return fail(tr("the server signs in another way (version %1)").arg(ch.value(QLatin1String("version")).toInt()));
        const QString challenge = ch.value(QLatin1String("challenge")).toString();
        const QByteArray data
            = rexssh::signedData(kNamespace, rexssh::message(challenge, ch.value(QLatin1String("host_id")).toString()));
        m_agent->sign(key.blob, data, [this, key, challenge](const QByteArray &sig, const QString &error) {
            if (!error.isEmpty()) {
                m_refusals << error;
                return tryKey();  // a key it won't sign with (a card removed, say): the next
            }
            const QJsonObject login{
                {QStringLiteral("version"), kVersion},
                {QStringLiteral("challenge"), challenge},
                {QStringLiteral("public_key"), QString::fromLatin1(rexssh::keyType(key.blob) + ' ' + key.blob.toBase64())},
                {QStringLiteral("signature"), QString::fromLatin1(rexssh::sshsig(key.blob, kNamespace, sig).toBase64())}};
            post(QStringLiteral("/api/auth/ssh/login"), QJsonDocument(login).toJson(QJsonDocument::Compact),
                 [this, key](int status, const QByteArray &reply, const QString &error) {
                     const QJsonObject o = QJsonDocument::fromJson(reply).object();
                     if (status == 200 && !o.value(QLatin1String("token")).toString().isEmpty()) {
                         const QString token = o.value(QLatin1String("token")).toString();
                         QString with = rexssh::fingerprint(key.blob);
                         if (!key.comment.isEmpty())
                             with += QLatin1String("  ") + key.comment;
                         // A certificate: who it says you are, and until when.
                         const QJsonObject cert = o.value(QLatin1String("certificate")).toObject();
                         if (!cert.isEmpty()) {
                             QStringList principals;
                             for (const QJsonValue &p : cert.value(QLatin1String("principals")).toArray())
                                 principals << p.toString();
                             with = tr("certificate \"%1\" (%2)")
                                        .arg(cert.value(QLatin1String("key_id")).toString(), principals.join(QLatin1String(", ")));
                             if (const QString until = cert.value(QLatin1String("valid_before")).toString(); !until.isEmpty())
                                 with += tr(", valid until %1").arg(until);
                         }
                         signIns().insert(signInKey(m_server), {token, with});
                         emit signedIn(token);
                         deleteLater();
                         return;
                     }
                     const QString why = refusalOf(reply);
                     if (o.value(QLatin1String("code")).toString() == QLatin1String("key_not_authorized")) {
                         m_refusals << why;
                         return tryKey();
                     }
                     fail(why.isEmpty() ? error : why);
                 });
        });
    });
}

void RexSshSignIn::post(const QString &path, const QByteArray &body,
                        std::function<void(int, const QByteArray &, const QString &)> done)
{
    QUrl url = m_server;
    url.setPath(path);
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setTransferTimeout(10000);
    QNetworkReply *reply = m_nam->post(request, body);
    const QUrl server = m_server;
    connect(reply, &QNetworkReply::sslErrors, this, [reply, server](const QList<QSslError> &errors) {
        if (rextrust::accept(server, errors, reply->sslConfiguration().peerCertificate(), nullptr))
            reply->ignoreSslErrors();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, done]() {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray data = reply->readAll();
        const QString error = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        reply->deleteLater();
        done(status, data, error);
    });
}

// ---- Sign-in commands, for an auth proxy. -----------------------------------

namespace {

struct ProxyState {
    QHash<QString, QString> commands;           // by signInKey
    QHash<QString, rexproxy::Headers> headers;  // by signInKey
};

ProxyState &proxyState()
{
    static ProxyState s;
    return s;
}

// A saved address as a server URL (as RexSocket gets it).
QUrl serverUrl(QString address)
{
    address = address.trimmed();
    if (!address.contains(QLatin1String("://")))
        address.prepend(QLatin1String("http://"));
    return QUrl(address);
}

} // namespace

namespace rexproxy {

QString command(const QUrl &server)
{
    const QString saved = proxyState().commands.value(signInKey(server));
    return saved.isEmpty() ? qEnvironmentVariable("PUDDLEJUMPER_AUTH_COMMAND") : saved;
}

void setCommands(const QHash<QString, QString> &byAddress)
{
    QHash<QString, QString> commands;
    for (auto it = byAddress.cbegin(); it != byAddress.cend(); ++it) {
        const QUrl url = serverUrl(it.key());
        if (url.isValid() && !url.host().isEmpty() && !it.value().trimmed().isEmpty())
            commands.insert(signInKey(url), it.value().trimmed());
    }
    // A changed command: what the old one printed is no use.
    for (auto it = proxyState().commands.cbegin(); it != proxyState().commands.cend(); ++it)
        if (commands.value(it.key()) != it.value())
            proxyState().headers.remove(it.key());
    proxyState().commands = commands;
}

Headers headers(const QUrl &server)
{
    return proxyState().headers.value(signInKey(server));
}

void setHeaders(const QUrl &server, const Headers &headers)
{
    proxyState().headers.insert(signInKey(server), headers);
}

void forget(const QUrl &server)
{
    proxyState().headers.remove(signInKey(server));
}

bool parseHeaders(const QByteArray &output, Headers *headers, QString *error)
{
    Headers out;
    for (QByteArray line : output.split('\n')) {
        line = line.trimmed();
        if (line.isEmpty())
            continue;
        const int colon = line.indexOf(':');
        const QByteArray name = colon > 0 ? line.left(colon) : QByteArray();
        if (name.isEmpty() || name.contains(' ') || name.contains('\t')) {
            if (line.contains(' ') || line.contains('\t')) {
                *error = QObject::tr("it printed \u201c%1\u201d: want Name: value lines, or a token")
                             .arg(QString::fromUtf8(line.left(40)));
                return false;
            }
            out << qMakePair(QByteArray("Authorization"), "Bearer " + line);
            continue;
        }
        const QByteArray value = line.mid(colon + 1).trimmed();
        if (value.isEmpty()) {
            *error = QObject::tr("it printed no value for %1").arg(QString::fromUtf8(name));
            return false;
        }
        out << qMakePair(name, value);
    }
    if (out.isEmpty()) {
        *error = QObject::tr("it printed nothing");
        return false;
    }
    *headers = out;
    return true;
}

} // namespace rexproxy

RexProxySignIn::RexProxySignIn(const QUrl &server, QObject *parent)
    : QObject(parent)
    , m_server(server)
{
}

void RexProxySignIn::start()
{
    const QString command = rexproxy::command(m_server);
    m_process = new QProcess(this);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    QUrl base = m_server;
    base.setPath(QString());
    base.setQuery(QString());
    base.setFragment(QString());
    base.setUserInfo(QString());
    env.insert(QStringLiteral("ATLANTIS_SERVER"), base.toString());
    m_process->setProcessEnvironment(env);
#ifdef Q_OS_WIN
    m_process->setProgram(QStringLiteral("cmd.exe"));
    m_process->setNativeArguments(QStringLiteral("/d /s /c \"") + command + QLatin1Char('"'));
#else
    m_process->setProgram(QStringLiteral("/bin/sh"));
    m_process->setArguments({QStringLiteral("-c"), command});
#endif
    // Time for a sign-in in the browser.
    auto *timer = new QTimer(this);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, this, [this]() {
        m_process->disconnect(this);
        m_process->kill();
        emit failed(tr("the sign-in command took longer than two minutes"));
        deleteLater();
    });
    connect(m_process, &QProcess::errorOccurred, this, [this, timer](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        timer->stop();
        m_process->disconnect(this);
        emit failed(tr("the sign-in command didn't start: %1").arg(m_process->errorString()));
        deleteLater();
    });
    connect(m_process, &QProcess::finished, this, [this, timer](int code, QProcess::ExitStatus status) {
        timer->stop();
        const QByteArray out = m_process->readAllStandardOutput();
        if (status != QProcess::NormalExit || code != 0) {
            QString err = QString::fromUtf8(m_process->readAllStandardError()).trimmed();
            err = err.section(QLatin1Char('\n'), -1);
            emit failed(err.isEmpty() ? tr("the sign-in command failed (exit status %1)").arg(code)
                                      : tr("the sign-in command failed: %1").arg(err));
        } else {
            rexproxy::Headers headers;
            QString why;
            if (rexproxy::parseHeaders(out, &headers, &why)) {
                rexproxy::setHeaders(m_server, headers);
                emit signedIn();
            } else {
                emit failed(tr("the sign-in command: %1").arg(why));
            }
        }
        deleteLater();
    });
    timer->start(120000);
    m_process->start();
    m_process->closeWriteChannel();
}
