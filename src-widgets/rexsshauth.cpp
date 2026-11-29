/*
 * puddlejumper — Qt Widgets port.
 *
 * Distributed under the terms of the GNU General Public License v2 or later.
 */

#include "rexsshauth.h"
#include "rexsocket.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QCoreApplication>
#include <QFile>
#include <QDir>
#include <QLocale>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRandomGenerator>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrlQuery>
#include <QProcessEnvironment>
#include <QSslError>
#include <QTimer>
#include <QtEndian>

#include <cstdio>
#include <limits>
#include <algorithm>

#ifdef PUDDLEJUMPER_KEYCHAIN
#include <qt6keychain/keychain.h>
#endif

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

// Runs a command for a sign-in (below).
void runCommand(const QString &command, const QUrl &server, int timeoutMs, const QString &what, QObject *context,
                std::function<void(const QByteArray &out, const QString &error)> done);

// Reads a big-endian integer at *pos; false if it isn't all there.
bool readU32(const QByteArray &b, int *pos, quint32 *out)
{
    if (*pos + 4 > b.size())
        return false;
    *out = qFromBigEndian<quint32>(b.constData() + *pos);
    *pos += 4;
    return true;
}

bool readU64(const QByteArray &b, int *pos, quint64 *out)
{
    if (*pos + 8 > b.size())
        return false;
    *out = qFromBigEndian<quint64>(b.constData() + *pos);
    *pos += 8;
    return true;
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
    qint64 expires = 0;
    bool cert = false;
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

qint64 expires(const QUrl &server)
{
    return signIns().value(signInKey(server)).expires;
}

bool withCertificate(const QUrl &server)
{
    return signIns().value(signInKey(server)).cert;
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
        m_blobs.clear();
        for (const SshAgent::Identity &k : keys)
            m_blobs << k.blob;
        if (keys.isEmpty())
            return refused(tr("ssh-agent has no keys (add one with ssh-add)"));
        // Certificates first: a key's certificate says more than the key.
        QList<SshAgent::Identity> certs, plain;
        for (const SshAgent::Identity &k : keys)
            (rexssh::keyType(k.blob).endsWith("-cert-v01@openssh.com") ? certs : plain).append(k);
        m_keys = (certs + plain).mid(0, kMaxKeys);
        tryKey();
    });
}

void RexSshSignIn::refused(const QString &reason)
{
    if (!m_certsKnown) {  // no key was tried: ask whether certificates would do
        post(QStringLiteral("/api/auth/ssh/challenge"), {}, [this, reason](int status, const QByteArray &reply, const QString &) {
            m_certsKnown = true;
            m_takesCerts = status == 200 && QJsonDocument::fromJson(reply).object().value(QLatin1String("certificates")).toBool();
            refused(reason);
        });
        return;
    }
    if (!m_takesCerts)
        return fail(reason);
    const QString command = rexcert::command(m_server);
    if (command.isEmpty() || m_ranCertLogin) {
        const QString setting = tr("the server's Certificate login command (Settings \u203a Servers)");
        const QString why = reason + QLatin1String("; ")
            + rexcert::hint(rexcert::diskCertificates(QDir::homePath()), m_blobs, QDateTime::currentSecsSinceEpoch(), setting);
        return fail(m_ranCertLogin ? tr("%1 (after the certificate login command)").arg(reason) : why);
    }
    // A new certificate, then the agent's keys again.
    m_ranCertLogin = true;
    qInfo("no SSH key may sign in to %s: running its certificate login command", qPrintable(m_server.toString()));
    runCommand(command, m_server, 5 * 60 * 1000, tr("certificate login command"), this,
               [this, reason](const QByteArray &, const QString &error) {
        if (!error.isEmpty())
            return fail(tr("%1; %2").arg(reason, error));
        m_keys.clear();
        m_next = 0;
        m_refusals.clear();
        start();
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
        return refused(tr("none of ssh-agent's keys may sign in: %1").arg(m_refusals.join(QLatin1String("; "))));
    const SshAgent::Identity key = m_keys.at(m_next++);
    post(QStringLiteral("/api/auth/ssh/challenge"), {}, [this, key](int status, const QByteArray &reply, const QString &error) {
        const QJsonObject ch = QJsonDocument::fromJson(reply).object();
        if (status != 200) {
            const QString why = refusalOf(reply);
            return fail(why.isEmpty() ? error : why);
        }
        m_certsKnown = true;
        m_takesCerts = ch.value(QLatin1String("certificates")).toBool();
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
                         const int life = o.value(QLatin1String("expires_in")).toInt();
                         signIns().insert(signInKey(m_server),
                                          {token, with, life > 0 ? QDateTime::currentSecsSinceEpoch() + life : 0,
                                           !cert.isEmpty()});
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

namespace {

// Runs a command by the shell (cmd.exe on Windows) with ATLANTIS_SERVER set
// to the server's address; done(stdout, "") or done({}, why it failed).
void runCommand(const QString &command, const QUrl &server, int timeoutMs, const QString &what, QObject *context,
                std::function<void(const QByteArray &out, const QString &error)> done)
{
    auto *process = new QProcess(context);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    QUrl base = server;
    base.setPath(QString());
    base.setQuery(QString());
    base.setFragment(QString());
    base.setUserInfo(QString());
    if (base.scheme() == QLatin1String("wss"))
        base.setScheme(QStringLiteral("https"));
    else if (base.scheme() == QLatin1String("ws"))
        base.setScheme(QStringLiteral("http"));
    env.insert(QStringLiteral("ATLANTIS_SERVER"), base.toString());
    process->setProcessEnvironment(env);
#ifdef Q_OS_WIN
    process->setProgram(QStringLiteral("cmd.exe"));
    process->setNativeArguments(QStringLiteral("/d /s /c \"") + command + QLatin1Char('"'));
#else
    process->setProgram(QStringLiteral("/bin/sh"));
    process->setArguments({QStringLiteral("-c"), command});
#endif
    auto *timer = new QTimer(process);
    timer->setSingleShot(true);
    auto finish = [process, done](const QByteArray &out, const QString &error) {
        process->disconnect();
        done(out, error);
        process->deleteLater();
    };
    QObject::connect(timer, &QTimer::timeout, process, [process, finish, what, timeoutMs]() {
        process->kill();
        finish({}, QCoreApplication::translate("RexSignIn", "the %1 took longer than %2 minutes")
                       .arg(what).arg(timeoutMs / 60000));
    });
    QObject::connect(process, &QProcess::errorOccurred, process, [process, timer, finish, what](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        timer->stop();
        finish({}, QCoreApplication::translate("RexSignIn", "the %1 didn't start: %2").arg(what, process->errorString()));
    });
    QObject::connect(process, &QProcess::finished, process, [process, timer, finish, what](int code, QProcess::ExitStatus status) {
        timer->stop();
        const QByteArray out = process->readAllStandardOutput();
        if (status != QProcess::NormalExit || code != 0) {
            QString err = QString::fromUtf8(process->readAllStandardError()).trimmed();
            err = err.section(QLatin1Char('\n'), -1);
            finish({}, err.isEmpty() ? QCoreApplication::translate("RexSignIn", "the %1 failed (exit status %2)").arg(what).arg(code)
                                     : QCoreApplication::translate("RexSignIn", "the %1 failed: %2").arg(what, err));
            return;
        }
        finish(out, {});
    });
    timer->start(timeoutMs);
    process->start();
    process->closeWriteChannel();
}

QHash<QString, QString> &certCommands()
{
    static QHash<QString, QString> h;  // by signInKey
    return h;
}

} // namespace

namespace rexcert {

QString command(const QUrl &server)
{
    const QString saved = certCommands().value(signInKey(server));
    return saved.isEmpty() ? qEnvironmentVariable("PUDDLEJUMPER_CERT_LOGIN_COMMAND") : saved;
}

void setCommands(const QHash<QString, QString> &byAddress)
{
    QHash<QString, QString> commands;
    for (auto it = byAddress.begin(); it != byAddress.end(); ++it)
        if (!it.value().trimmed().isEmpty())
            commands.insert(signInKey(serverUrl(it.key())), it.value().trimmed());
    certCommands() = commands;
}

bool parseCertificate(const QByteArray &blob, DiskCert *out)
{
    int pos = 0;
    QByteArray type, skip;
    if (!readString(blob, &pos, &type) || !type.endsWith("-cert-v01@openssh.com") || !readString(blob, &pos, &skip))
        return false;  // the type, then the nonce
    // The key's own fields, by type.
    int fields = 0;
    if (type.startsWith("ssh-ed25519-"))
        fields = 1;
    else if (type.startsWith("sk-ssh-ed25519@") || type.startsWith("sk-ssh-ed25519-"))
        fields = 2;
    else if (type.startsWith("ecdsa-sha2-") || type.startsWith("ssh-rsa-"))
        fields = 2;
    else if (type.startsWith("sk-ecdsa-sha2-"))
        fields = 3;
    else if (type.startsWith("ssh-dss-"))
        fields = 4;
    else
        return false;
    for (int i = 0; i < fields; ++i)
        if (!readString(blob, &pos, &skip))
            return false;
    quint64 serial = 0, after = 0, before = 0;
    quint32 certType = 0;
    QByteArray keyId, principals;
    if (!readU64(blob, &pos, &serial) || !readU32(blob, &pos, &certType) || !readString(blob, &pos, &keyId)
        || !readString(blob, &pos, &principals) || !readU64(blob, &pos, &after) || !readU64(blob, &pos, &before))
        return false;
    if (certType != 1)
        return false;  // a host certificate
    out->keyId = QString::fromUtf8(keyId);
    out->validBefore = before == ~quint64(0) ? 0 : qint64(before);
    out->blob = blob;
    return true;
}

QList<DiskCert> diskCertificates(const QString &home)
{
    QList<DiskCert> out;
    if (home.isEmpty())
        return out;
    const QDir dir(home + QStringLiteral("/.ssh"));
    for (const QString &name : dir.entryList({QStringLiteral("*-cert.pub")}, QDir::Files)) {
        QFile f(dir.filePath(name));
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QList<QByteArray> parts = f.read(64 * 1024).simplified().split(' ');
        DiskCert c;
        if (parts.size() >= 2 && parseCertificate(QByteArray::fromBase64(parts.at(1)), &c)) {
            c.path = dir.filePath(name);
            out << c;
        }
    }
    return out;
}

QString hint(QList<DiskCert> certs, const QList<QByteArray> &agentBlobs, qint64 now, const QString &setting)
{
    QString what = QCoreApplication::translate("RexSignIn", "this server takes SSH certificates, and ssh-agent holds none it accepts");
    // The newest first: the one that matters.
    std::sort(certs.begin(), certs.end(), [](const DiskCert &a, const DiskCert &b) {
        const qint64 ea = a.validBefore ? a.validBefore : std::numeric_limits<qint64>::max();
        const qint64 eb = b.validBefore ? b.validBefore : std::numeric_limits<qint64>::max();
        return ea > eb;
    });
    const QString home = QDir::homePath();
    for (const DiskCert &c : std::as_const(certs)) {
        QString name = c.path;
        if (!home.isEmpty() && name.startsWith(home + QLatin1Char('/')))
            name = QLatin1Char('~') + name.mid(home.size());
        if (c.validBefore && now >= c.validBefore) {
            what += QCoreApplication::translate("RexSignIn", "; %1 (\"%2\") expired %3")
                        .arg(name, c.keyId, QDateTime::fromSecsSinceEpoch(c.validBefore).date() == QDate::currentDate()
                                                ? QCoreApplication::translate("RexSignIn", "at %1").arg(rexsignin::when(c.validBefore))
                                                : QCoreApplication::translate("RexSignIn", "on %1").arg(rexsignin::when(c.validBefore)));
            break;
        }
        if (!agentBlobs.contains(c.blob)) {
            QString key = name;
            key.chop(int(qstrlen("-cert.pub")));
            what += QCoreApplication::translate("RexSignIn", "; %1 (\"%2\") is valid but not in ssh-agent (ssh-add %3)")
                        .arg(name, c.keyId, key);
            break;
        }
    }
    return what + QCoreApplication::translate("RexSignIn", ": get a new one from your CA (step ssh login, tsh login), or set %1 to the command that does")
                      .arg(setting);
}

} // namespace rexcert

RexProxySignIn::RexProxySignIn(const QUrl &server, QObject *parent)
    : QObject(parent)
    , m_server(server)
{
}

void RexProxySignIn::start()
{
    // Time for a sign-in in the browser.
    runCommand(rexproxy::command(m_server), m_server, 120000, tr("sign-in command"), this,
               [this](const QByteArray &out, const QString &error) {
        if (!error.isEmpty()) {
            emit failed(error);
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
}

// ---- OIDC sign-in. ----------------------------------------------------------

namespace {

// The refresh tokens kept in the keychain: service "PuddleJumper", key
// "oidc host:port", the secret {"issuer", "refresh_token"} as JSON.
const QString kKeychainService = QStringLiteral("PuddleJumper");
int pendingJobs = 0;

QString keychainKey(const QUrl &server)
{
    return QStringLiteral("oidc ") + signInKey(server);
}

void keychainWrite(const QUrl &server, const QString &issuer, const QString &refreshToken)
{
#ifdef PUDDLEJUMPER_KEYCHAIN
    auto *job = new QKeychain::WritePasswordJob(kKeychainService);
    job->setAutoDelete(true);
    job->setInsecureFallback(false);  // the keychain, or nowhere
    job->setKey(keychainKey(server));
    job->setTextData(QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("issuer"), issuer},
                                                                 {QStringLiteral("refresh_token"), refreshToken}})
                                           .toJson(QJsonDocument::Compact)));
    const QString key = job->key();
    ++pendingJobs;
    QObject::connect(job, &QKeychain::Job::finished, job, [key](QKeychain::Job *j) {
        --pendingJobs;
        if (j->error() != QKeychain::NoError)
            qInfo("sign-in for %s kept in memory only: the keychain said: %s", qPrintable(key), qPrintable(j->errorString()));
    });
    job->start();
#else
    Q_UNUSED(server) Q_UNUSED(issuer) Q_UNUSED(refreshToken)
#endif
}

void keychainDelete(const QUrl &server)
{
#ifdef PUDDLEJUMPER_KEYCHAIN
    auto *job = new QKeychain::DeletePasswordJob(kKeychainService);
    job->setAutoDelete(true);
    job->setInsecureFallback(false);
    job->setKey(keychainKey(server));
    ++pendingJobs;
    QObject::connect(job, &QKeychain::Job::finished, job, [](QKeychain::Job *) { --pendingJobs; });
    job->start();
#else
    Q_UNUSED(server)
#endif
}

// What the keychain has for a server: done(issuer, refresh token), both ""
// when nothing (or no keychain).
void keychainRead(const QUrl &server, QObject *context, std::function<void(const QString &, const QString &)> done)
{
#ifdef PUDDLEJUMPER_KEYCHAIN
    auto *job = new QKeychain::ReadPasswordJob(kKeychainService);
    job->setAutoDelete(true);
    job->setInsecureFallback(false);
    job->setKey(keychainKey(server));
    QObject::connect(job, &QKeychain::Job::finished, context, [done](QKeychain::Job *j) {
        const auto *read = static_cast<QKeychain::ReadPasswordJob *>(j);
        if (read->error() != QKeychain::NoError) {
            if (read->error() != QKeychain::EntryNotFound)
                qInfo("no sign-in from the keychain: %s", qPrintable(read->errorString()));
            done({}, {});
            return;
        }
        const QJsonObject o = QJsonDocument::fromJson(read->textData().toUtf8()).object();
        done(o.value(QLatin1String("issuer")).toString(), o.value(QLatin1String("refresh_token")).toString());
    });
    job->start();
#else
    Q_UNUSED(server) Q_UNUSED(context)
    done({}, {});
#endif
}

struct OidcSignIn {
    QString idToken, refreshToken, issuer, who;
    qint64 expires = 0;  // seconds since the epoch
};

QHash<QString, OidcSignIn> &oidcSignIns()
{
    static QHash<QString, OidcSignIn> h;
    return h;
}

std::function<bool(const QUrl &)> &browser()
{
    static std::function<bool(const QUrl &)> open = [](const QUrl &url) {
        std::fprintf(stderr, "Sign in at: %s\n", url.toString(QUrl::FullyEncoded).toUtf8().constData());
        return true;
    };
    return open;
}

QByteArray randomUrlSafe(int bytes)
{
    QByteArray b(bytes, Qt::Uninitialized);
    for (int i = 0; i < bytes; ++i)
        b[i] = char(QRandomGenerator::system()->bounded(256));
    return b.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

// A JWT's claims, unverified (the server checks it; this is only to know
// when it ends and whom it names).
QJsonObject jwtClaims(const QString &token)
{
    const QStringList parts = token.split(QLatin1Char('.'));
    if (parts.size() != 3)
        return {};
    return QJsonDocument::fromJson(QByteArray::fromBase64(parts.at(1).toLatin1(), QByteArray::Base64UrlEncoding)).object();
}

QString oneLine(const QByteArray &body)
{
    const QJsonObject o = QJsonDocument::fromJson(body).object();
    QString why = o.value(QLatin1String("error_description")).toString();
    if (why.isEmpty())
        why = o.value(QLatin1String("error")).toString();
    if (why.isEmpty())
        why = QString::fromUtf8(body.left(120)).simplified();
    return why;
}

} // namespace

namespace rexoidc {

QString idToken(const QUrl &server)
{
    const OidcSignIn in = oidcSignIns().value(signInKey(server));
    if (in.idToken.isEmpty() || QDateTime::currentSecsSinceEpoch() > in.expires - 30)
        return {};
    return in.idToken;
}

QString signedInAs(const QUrl &server)
{
    return oidcSignIns().value(signInKey(server)).who;
}

qint64 expires(const QUrl &server)
{
    return oidcSignIns().value(signInKey(server)).expires;
}

bool renews(const QUrl &server)
{
    return !oidcSignIns().value(signInKey(server)).refreshToken.isEmpty();
}

void forget(const QUrl &server)
{
    oidcSignIns().remove(signInKey(server));
    keychainDelete(server);
}

int keychainPending()
{
    return pendingJobs;
}

bool keychain()
{
#ifdef PUDDLEJUMPER_KEYCHAIN
    return true;
#else
    return false;
#endif
}

void setSavedServers(const QStringList &addresses)
{
    // The first call is the app starting: what was saved then. After, a
    // server no longer listed has been taken out.
    static QSet<QString> saved;
    static bool known = false;
    QSet<QString> now;
    for (const QString &a : addresses)
        now.insert(signInKey(serverUrl(a)));
    if (known) {
        for (const QString &key : saved) {
            if (now.contains(key))
                continue;
            const QUrl gone = serverUrl(key);
            oidcSignIns().remove(key);
            keychainDelete(gone);
        }
    }
    saved = now;
    known = true;
}

void setBrowser(std::function<bool(const QUrl &)> open)
{
    browser() = std::move(open);
}

QByteArray codeChallenge(const QByteArray &verifier)
{
    return QCryptographicHash::hash(verifier, QCryptographicHash::Sha256)
        .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

} // namespace rexoidc

RexOidcSignIn::RexOidcSignIn(const QUrl &server, QObject *parent)
    : QObject(parent)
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
    m_nam = new QNetworkAccessManager(this);
}

void RexOidcSignIn::fail(const QString &reason)
{
    if (m_done)
        return;
    m_done = true;
    emit failed(reason);
    deleteLater();
}

void RexOidcSignIn::get(const QUrl &url, bool server, std::function<void(int, const QByteArray &, const QString &)> done)
{
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(15000);
    QNetworkReply *reply = m_nam->get(request);
    if (server) {  // the atlantis server: its certificate may be one trusted by hand
        const QUrl s = m_server;
        connect(reply, &QNetworkReply::sslErrors, this, [reply, s](const QList<QSslError> &errors) {
            if (rextrust::accept(s, errors, reply->sslConfiguration().peerCertificate(), nullptr))
                reply->ignoreSslErrors();
        });
    }
    connect(reply, &QNetworkReply::finished, this, [reply, done]() {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray data = reply->readAll();
        const QString error = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        reply->deleteLater();
        done(status, data, error);
    });
}

void RexOidcSignIn::start()
{
    QUrl info = m_server;
    info.setPath(QStringLiteral("/api/auth/oidc"));
    get(info, true, [this](int status, const QByteArray &body, const QString &error) {
        const QJsonArray issuers = QJsonDocument::fromJson(body).object().value(QLatin1String("issuers")).toArray();
        if (status != 200 || issuers.isEmpty()) {
            fail(error.isEmpty() ? tr("the server names no identity provider (HTTP %1)").arg(status)
                                 : tr("asking the server whom to sign in with: %1").arg(error));
            return;
        }
        discover(issuers.first().toObject());
    });
}

void RexOidcSignIn::discover(const QJsonObject &issuer)
{
    m_issuer = issuer.value(QLatin1String("issuer")).toString();
    m_clientId = issuer.value(QLatin1String("client_id")).toString();
    m_clientSecret = issuer.value(QLatin1String("client_secret")).toString();
    QStringList scopes;
    for (const QJsonValue &v : issuer.value(QLatin1String("scopes")).toArray())
        scopes << v.toString();
    if (scopes.isEmpty())
        scopes = {QStringLiteral("openid"), QStringLiteral("email"), QStringLiteral("profile")};
    m_scopes = scopes.join(QLatin1Char(' '));
    const QUrl issuerUrl(m_issuer);
    const bool loopback = issuerUrl.host() == QLatin1String("127.0.0.1") || issuerUrl.host() == QLatin1String("localhost");
    if (m_clientId.isEmpty() || (issuerUrl.scheme() != QLatin1String("https") && !loopback)) {
        fail(tr("the server's identity provider %1 isn't an https issuer with a client ID").arg(m_issuer));
        return;
    }
    QUrl well(m_issuer + QStringLiteral("/.well-known/openid-configuration"));
    if (m_issuer.endsWith(QLatin1Char('/')))
        well = QUrl(m_issuer + QStringLiteral(".well-known/openid-configuration"));
    get(well, false, [this](int status, const QByteArray &body, const QString &error) {
        const QJsonObject d = QJsonDocument::fromJson(body).object();
        m_authorize = QUrl(d.value(QLatin1String("authorization_endpoint")).toString());
        m_token = QUrl(d.value(QLatin1String("token_endpoint")).toString());
        if (status != 200 || !m_authorize.isValid() || !m_token.isValid() || m_authorize.isEmpty() || m_token.isEmpty()) {
            fail(error.isEmpty() ? tr("%1's OpenID configuration: HTTP %2").arg(m_issuer).arg(status)
                                 : tr("%1's OpenID configuration: %2").arg(m_issuer, error));
            return;
        }
        // Renewed without the browser, if it can be: with the refresh
        // token from this run, else the one the keychain kept.
        const OidcSignIn old = oidcSignIns().value(signInKey(m_server));
        if (!old.refreshToken.isEmpty() && old.issuer == m_issuer) {
            refresh(old.refreshToken);
            return;
        }
        keychainRead(m_server, this, [this](const QString &issuer, const QString &refreshToken) {
            if (m_done)
                return;
            if (!refreshToken.isEmpty() && issuer == m_issuer) {
                m_fromKeychain = true;
                refresh(refreshToken);
                return;
            }
            browse();
        });
    });
}

void RexOidcSignIn::refresh(const QString &refreshToken)
{
    m_refreshToken = refreshToken;
    exchange({{QStringLiteral("grant_type"), QStringLiteral("refresh_token")},
              {QStringLiteral("refresh_token"), refreshToken}});
}

void RexOidcSignIn::browse()
{
    m_listener = new QTcpServer(this);
    if (!m_listener->listen(QHostAddress::LocalHost, 0)) {
        fail(tr("no loopback port for the sign-in to come back to: %1").arg(m_listener->errorString()));
        return;
    }
    connect(m_listener, &QTcpServer::newConnection, this, &RexOidcSignIn::onCallback);
    m_redirect = QStringLiteral("http://127.0.0.1:%1/callback").arg(m_listener->serverPort());
    m_verifier = randomUrlSafe(48);
    m_state = randomUrlSafe(16);
    QUrl url = m_authorize;
    QUrlQuery q(url);
    q.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
    q.addQueryItem(QStringLiteral("client_id"), m_clientId);
    q.addQueryItem(QStringLiteral("redirect_uri"), m_redirect);
    q.addQueryItem(QStringLiteral("scope"), m_scopes);
    q.addQueryItem(QStringLiteral("state"), QString::fromLatin1(m_state));
    q.addQueryItem(QStringLiteral("code_challenge"), QString::fromLatin1(rexoidc::codeChallenge(m_verifier)));
    q.addQueryItem(QStringLiteral("code_challenge_method"), QStringLiteral("S256"));
    url.setQuery(q);
    QTimer::singleShot(5 * 60 * 1000, this, [this]() { fail(tr("the sign-in in the browser took longer than five minutes")); });
    if (!browser()(url))
        fail(tr("couldn't open the browser to sign in at %1").arg(url.toString()));
}

void RexOidcSignIn::onCallback()
{
    while (QTcpSocket *sock = m_listener->nextPendingConnection()) {
        connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        connect(sock, &QTcpSocket::readyRead, this, [this, sock]() {
            const QByteArray head = sock->peek(8192);
            if (!head.contains("\r\n"))
                return;  // the request line isn't all here yet
            const QList<QByteArray> line = head.left(head.indexOf("\r\n")).split(' ');
            sock->readAll();
            const QUrl target(QString::fromLatin1(line.value(1)));
            const QUrlQuery q(target);
            auto answer = [sock](const QByteArray &status, const QString &text) {
                const QByteArray body = "<!doctype html><meta charset=utf-8><title>PuddleJumper</title>"
                                        "<body style=\"font: 16px system-ui; margin: 3em\"><p>"
                    + text.toHtmlEscaped().toUtf8() + "</p></body>";
                sock->write("HTTP/1.1 " + status + "\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: "
                            + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                sock->disconnectFromHost();
            };
            if (line.value(0) != "GET" || target.path() != QLatin1String("/callback")) {
                answer("404 Not Found", tr("Nothing here."));
                return;
            }
            if (q.queryItemValue(QStringLiteral("state")).toLatin1() != m_state) {
                answer("400 Bad Request", tr("This sign-in wasn't started by PuddleJumper."));
                return;  // someone else's: keep waiting for ours
            }
            if (const QString error = q.queryItemValue(QStringLiteral("error"), QUrl::FullyDecoded); !error.isEmpty()) {
                const QString why = q.queryItemValue(QStringLiteral("error_description"), QUrl::FullyDecoded);
                answer("200 OK", tr("Not signed in: %1").arg(why.isEmpty() ? error : why));
                fail(tr("the identity provider said: %1").arg(why.isEmpty() ? error : why));
                return;
            }
            answer("200 OK", tr("Signed in. You can close this tab and go back to PuddleJumper."));
            m_listener->close();
            exchange({{QStringLiteral("grant_type"), QStringLiteral("authorization_code")},
                      {QStringLiteral("code"), q.queryItemValue(QStringLiteral("code"), QUrl::FullyDecoded)},
                      {QStringLiteral("redirect_uri"), m_redirect},
                      {QStringLiteral("code_verifier"), QString::fromLatin1(m_verifier)}});
        });
    }
}

void RexOidcSignIn::exchange(const QList<QPair<QString, QString>> &form)
{
    QList<QPair<QString, QString>> all = form;
    all << qMakePair(QStringLiteral("client_id"), m_clientId);
    if (!m_clientSecret.isEmpty())
        all << qMakePair(QStringLiteral("client_secret"), m_clientSecret);
    QByteArray body;
    for (const auto &[k, v] : all)
        body += (body.isEmpty() ? "" : "&") + QUrl::toPercentEncoding(k) + '=' + QUrl::toPercentEncoding(v);
    QNetworkRequest request(m_token);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(15000);
    const bool refreshing = form.value(0).second == QLatin1String("refresh_token");
    QNetworkReply *reply = m_nam->post(request, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, refreshing]() {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray data = reply->readAll();
        const QString netError = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        reply->deleteLater();
        const QJsonObject o = QJsonDocument::fromJson(data).object();
        const QString id = o.value(QLatin1String("id_token")).toString();
        if (status != 200 || id.isEmpty()) {
            if (refreshing) {  // the refresh token is no good now: the browser, then
                oidcSignIns().remove(signInKey(m_server));
                keychainDelete(m_server);
                browse();
                return;
            }
            fail(status == 200 ? tr("the identity provider gave no ID token")
                               : tr("the identity provider refused the sign-in: %1")
                                     .arg(netError.isEmpty() || !data.isEmpty() ? oneLine(data) : netError));
            return;
        }
        OidcSignIn in = oidcSignIns().value(signInKey(m_server));
        const QJsonObject claims = jwtClaims(id);
        in.idToken = id;
        const QString newRefresh = o.value(QLatin1String("refresh_token")).toString();
        if (!newRefresh.isEmpty())
            in.refreshToken = newRefresh;
        else if (in.refreshToken.isEmpty())
            in.refreshToken = m_refreshToken;  // renewed with the keychain's, which stays good
        in.issuer = m_issuer;
        in.expires = qint64(claims.value(QLatin1String("exp")).toDouble());
        if (in.expires == 0)
            in.expires = QDateTime::currentSecsSinceEpoch() + o.value(QLatin1String("expires_in")).toInt(3600);
        QString name = claims.value(QLatin1String("email")).toString();
        if (name.isEmpty())
            name = claims.value(QLatin1String("preferred_username")).toString();
        if (name.isEmpty())
            name = claims.value(QLatin1String("sub")).toString();
        in.who = tr("%1 (%2)").arg(name, m_issuer);
        oidcSignIns().insert(signInKey(m_server), in);
        // Kept for the next run: a new refresh token (some providers send
        // one with every renewal), or the first.
        if (!newRefresh.isEmpty())
            keychainWrite(m_server, m_issuer, newRefresh);
        m_done = true;
        emit signedIn();
        deleteLater();
    });
}

// ---- Who a connection is. ---------------------------------------------------

namespace rexsignin {

QString when(qint64 secs)
{
    const QDateTime t = QDateTime::fromSecsSinceEpoch(secs);
    const QLocale locale;
    if (t.date() == QDate::currentDate())
        return locale.toString(t.time(), QLocale::ShortFormat);
    if (t.daysTo(QDateTime::currentDateTime()) > -7 && t > QDateTime::currentDateTime())
        return locale.toString(t, QStringLiteral("ddd ")) + locale.toString(t.time(), QLocale::ShortFormat);
    return locale.toString(t, QLocale::ShortFormat);
}

bool signedIn(const QUrl &server)
{
    return !rexssh::token(server).isEmpty() || !rexoidc::signedInAs(server).isEmpty()
        || !rexproxy::headers(server).isEmpty();
}

void forget(const QUrl &server)
{
    rexssh::forget(server);
    rexoidc::forget(server);
    rexproxy::forget(server);
}

Identity describe(const QUrl &server, const QJsonObject &p)
{
    Identity id;
    auto field = [&p](const char *key) { return p.value(QLatin1String(key)).toString(); };
    auto list = [&p](const char *key) {
        QStringList out;
        for (const QJsonValue &v : p.value(QLatin1String(key)).toArray())
            out << v.toString();
        return out;
    };
    const QString kind = field("kind");
    id.who = field("display");
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (kind == QLatin1String("peer") || kind == QLatin1String("unix")) {
        id.how = server.scheme() == QLatin1String("ssh") ? QObject::tr("ssh login") : QObject::tr("this machine's user");
    } else if (kind == QLatin1String("tailscale")) {
        const QStringList tags = list("tags");
        id.how = tags.isEmpty() ? QObject::tr("Tailscale") : QObject::tr("Tailscale, tagged %1").arg(tags.join(QLatin1String(", ")));
    } else if (kind == QLatin1String("ssh") || kind == QLatin1String("ssh-cert")) {
        if (kind == QLatin1String("ssh")) {
            id.how = QObject::tr("SSH key %1").arg(field("fingerprint"));
        } else {
            id.how = QObject::tr("SSH certificate for %1").arg(list("cert_principals").join(QLatin1String(", ")));
            if (const QString ca = field("ca"); !ca.isEmpty())
                id.how += QObject::tr(", from CA %1").arg(ca.left(19) + (ca.size() > 19 ? QStringLiteral("…") : QString()));
        }
        if (const qint64 end = rexssh::expires(server); end > now)
            id.until = rexssh::withCertificate(server)
                ? QObject::tr("until %1, then a new certificate is needed").arg(when(end))
                : QObject::tr("until %1, then signs in again with the key").arg(when(end));
    } else if (kind == QLatin1String("oidc")) {
        const QString issuer = field("issuer");
        const QString host = QUrl(issuer).host().isEmpty() ? issuer : QUrl(issuer).host();
        if (!rexoidc::signedInAs(server).isEmpty()) {
            id.how = QObject::tr("OIDC, %1").arg(host);
            if (const qint64 end = rexoidc::expires(server); end > 0)
                id.until = rexoidc::renews(server)
                    ? QObject::tr("until %1, renewed by itself").arg(when(end))
                    : QObject::tr("until %1, then signs in again in the browser").arg(when(end));
        } else {
            id.how = QObject::tr("auth proxy, %1").arg(host);
        }
    } else if (kind == QLatin1String("anonymous") || id.who == QLatin1String("anonymous")) {
        id.who = QObject::tr("anonymous");
        id.how = QObject::tr("not signed in");
    } else {
        id.how = kind;
    }
    if (id.who.isEmpty())
        id.who = field("subject").isEmpty() ? kind : field("subject");

    QStringList lines;
    for (auto it = p.begin(); it != p.end(); ++it) {
        QString v;
        if (it->isArray()) {
            QStringList parts;
            for (const QJsonValue &e : it->toArray())
                parts << e.toVariant().toString();
            v = parts.join(QLatin1String(", "));
        } else {
            v = it->toVariant().toString();
        }
        if (!v.isEmpty())
            lines << it.key() + QLatin1String(": ") + v;
    }
    if (!id.until.isEmpty())
        lines << QObject::tr("sign-in: %1").arg(id.until);
    id.details = lines.join(QLatin1Char('\n'));
    id.signedIn = signedIn(server);
    return id;
}

} // namespace rexsignin
