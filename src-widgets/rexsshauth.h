/*
 * puddlejumper — Qt Widgets port.
 *
 * Distributed under the terms of the GNU General Public License v2 or later.
 */

#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>

class QLocalSocket;
class QNetworkAccessManager;

/*
 * Signing in to an atlantis server with an SSH key, over https (or from this
 * machine): the server hands out a one-time challenge, ssh-agent signs it
 * (OpenSSH's SSHSIG, namespace rex-auth@atlantis), and an allowed key gets a
 * token that the connections carry (Authorization: Bearer). A server asks
 * for it by refusing a connection with "methods": ["ssh"]. atlantis's own
 * format, version 1, until Rex publishes one (atlantis internal/sshauth).
 */
namespace rexssh {

// The sign-in token for a server ("" when not signed in), and the key it
// was made with ("SHA256:…  comment", or the certificate's key ID,
// principals and end).
QString token(const QUrl &server);
QString signedInWith(const QUrl &server);
void forget(const QUrl &server);

// What is signed: the challenge, for the server.
QByteArray message(const QString &challenge, const QString &hostId);
// What an SSHSIG signature covers, for a message hashed with SHA-512.
QByteArray signedData(const QByteArray &nameSpace, const QByteArray &message);
// An SSHSIG blob from an agent's signature over signedData().
QByteArray sshsig(const QByteArray &keyBlob, const QByteArray &nameSpace, const QByteArray &signature);
// A public key's fingerprint, as ssh-keygen -l prints it (SHA256:…).
QString fingerprint(const QByteArray &keyBlob);
// A key's type ("ssh-ed25519", ...), its blob's first string.
QByteArray keyType(const QByteArray &keyBlob);

} // namespace rexssh

/*
 * A small ssh-agent client ($SSH_AUTH_SOCK; on Windows, OpenSSH's agent
 * pipe): list the keys, sign with one. One request at a time.
 */
class SshAgent : public QObject
{
    Q_OBJECT

public:
    struct Identity {
        QByteArray blob;
        QString comment;
    };
    explicit SshAgent(QObject *parent = nullptr);
    // Where the agent is ("" when there's none).
    static QString address();

    void list(std::function<void(const QList<Identity> &, const QString &error)> done);
    // Signs data with a key (RSA keys with SHA-512); gives the signature
    // (format and blob, as SSH encodes one).
    void sign(const QByteArray &keyBlob, const QByteArray &data,
              std::function<void(const QByteArray &signature, const QString &error)> done);

private:
    void request(const QByteArray &body, std::function<void(const QByteArray &reply, const QString &error)> done);

    QLocalSocket *m_socket = nullptr;
    QByteArray m_buffer;
    std::function<void(const QByteArray &, const QString &)> m_done;
};

/*
 * One sign-in: each of the agent's keys in turn, certificates first (up to
 * 8, as ssh), until one is let in.
 */
class RexSshSignIn : public QObject
{
    Q_OBJECT

public:
    explicit RexSshSignIn(const QUrl &server, QObject *parent = nullptr);
    void start();

signals:
    void signedIn(const QString &token);
    void failed(const QString &reason);

private:
    void tryKey();
    void post(const QString &path, const QByteArray &body,
              std::function<void(int status, const QByteArray &reply, const QString &error)> done);
    void fail(const QString &reason);

    QUrl m_server;  // http(s)://host:port
    QUrl m_original;
    SshAgent *m_agent = nullptr;
    QNetworkAccessManager *m_nam = nullptr;
    QList<SshAgent::Identity> m_keys;
    int m_next = 0;
    QStringList m_refusals;  // why each key tried was refused
};
