/*
 * puddlejumper — Qt Widgets port.
 *
 * Distributed under the terms of the GNU General Public License v2 or later.
 */

#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>

class QLocalSocket;
class QNetworkAccessManager;
class QProcess;
class QTcpServer;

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
// When the token ends (seconds since the epoch; 0: not known), and
// whether a certificate made it (then a new one is needed after).
qint64 expires(const QUrl &server);
bool withCertificate(const QUrl &server);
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
 * Getting through an identity-aware proxy in front of a server (Cloudflare
 * Access, Pomerium, oauth2-proxy), which sends a program without its
 * browser cookie to a sign-in page. A sign-in command, run by the shell with
 * ATLANTIS_SERVER set to the server's http(s)://host:port, prints the
 * headers that get through, one "Name: value" per line (a line that is only
 * a token is "Authorization: Bearer TOKEN"). For Cloudflare Access:
 *
 *   echo "cf-access-token: $(cloudflared access token -app=$ATLANTIS_SERVER)"
 *
 * Every connection to the server carries them; a refusal runs it again,
 * once. The command is a saved server's, else $PUDDLEJUMPER_AUTH_COMMAND.
 */
namespace rexproxy {

using Headers = QList<QPair<QByteArray, QByteArray>>;

QString command(const QUrl &server);
// The saved servers' commands, by address as saved.
void setCommands(const QHash<QString, QString> &byAddress);
// What the command last printed for this server (empty: not run yet).
Headers headers(const QUrl &server);
void setHeaders(const QUrl &server, const Headers &headers);
void forget(const QUrl &server);
// Reads a command's output; false (and why) if it isn't headers.
bool parseHeaders(const QByteArray &output, Headers *headers, QString *error);

} // namespace rexproxy

/*
 * Getting a new SSH certificate when the old one has expired: a server that
 * takes certificates (its challenge says "certificates": true) refusing
 * every key in the agent. The saved server's certificate login command
 * (else $PUDDLEJUMPER_CERT_LOGIN_COMMAND), run by the shell with
 * ATLANTIS_SERVER set, puts a new one in the agent (step ssh login, tsh
 * login); the keys are tried again, once. Without one, the refusal says
 * what the certificates in ~/.ssh show (expired at ..., not in the agent).
 */
namespace rexcert {

QString command(const QUrl &server);
// The saved servers' commands, by address as saved.
void setCommands(const QHash<QString, QString> &byAddress);

// A certificate in ~/.ssh (NAME-cert.pub).
struct DiskCert {
    QString path;
    QString keyId;
    qint64 validBefore = 0;  // seconds since the epoch; 0: forever
    QByteArray blob;
};
QList<DiskCert> diskCertificates(const QString &home);
// A certificate's key ID and end, from its blob; false if it isn't one.
bool parseCertificate(const QByteArray &blob, DiskCert *out);
// Why no certificate got in, and how to get one: from those on disk and
// the agent's keys (blobs). `setting` names where the command is set.
QString hint(QList<DiskCert> certs, const QList<QByteArray> &agentBlobs, qint64 now, const QString &setting);

} // namespace rexcert

/*
 * Runs a server's sign-in command (rexproxy), and keeps what it printed.
 */
class RexProxySignIn : public QObject
{
    Q_OBJECT

public:
    explicit RexProxySignIn(const QUrl &server, QObject *parent = nullptr);
    void start();

signals:
    void signedIn();
    void failed(const QString &reason);

private:
    QUrl m_server;
};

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
    // No key got in: a new certificate, if the server takes them and a
    // command gets one, else the reason (with what ~/.ssh shows).
    void refused(const QString &reason);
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
    QList<QByteArray> m_blobs;  // the agent's keys, all of them
    bool m_certsKnown = false, m_takesCerts = false;  // the challenge's "certificates"
    bool m_ranCertLogin = false;
};

/*
 * Signing in to an atlantis server with an identity provider (Google, Entra
 * ID, Okta, any OpenID Connect issuer): the server says which provider, and
 * the app registered with it (GET /api/auth/oidc); the system browser signs
 * in there (authorization code with PKCE, redirected back to a loopback
 * port); and the ID token goes with every connection, as Authorization:
 * Bearer. A server asks for it by refusing a connection with "methods":
 * ["oidc"]. The refresh token renews it, for as long as the app runs.
 */
namespace rexoidc {

// The ID token for a server ("" when none, or it has expired), and who it
// names ("alice@example.com (https://accounts.google.com)").
QString idToken(const QUrl &server);
QString signedInAs(const QUrl &server);
// When the ID token ends (seconds since the epoch; 0: not signed in), and
// whether a refresh token renews it without the browser.
qint64 expires(const QUrl &server);
bool renews(const QUrl &server);
void forget(const QUrl &server);
// How the browser is opened: the app sets QDesktopServices::openUrl; by
// default the address is printed on stderr. False: it couldn't be.
void setBrowser(std::function<bool(const QUrl &)> open);
// PKCE's S256 challenge for a verifier (RFC 7636).
QByteArray codeChallenge(const QByteArray &verifier);
// Whether refresh tokens are kept in the system keychain (built with
// QtKeychain), so a sign-in survives the app quitting. Without it, or with
// no keychain to reach, they are kept in memory only, never in a file.
bool keychain();
// Keychain writes and deletes still under way (a program quitting at once
// waits for them).
int keychainPending();
// The servers saved in the app, by address: a refresh token kept for one
// taken out is deleted.
void setSavedServers(const QStringList &addresses);

} // namespace rexoidc

/*
 * Who a connection to a server is, for people: the principal the server
 * reports (server.whoami), with what this app knows of the sign-in behind
 * it (when it ends, whether it renews).
 */
namespace rexsignin {

struct Identity {
    QString who;      // "alice@example.com", "april", "anonymous"
    QString how;      // "OIDC, accounts.google.com"; "SSH key SHA256:…"
    QString until;    // "until 18:40, renewed by itself"; "" when not known
    QString details;  // every field, a line each (a tooltip)
    bool signedIn = false;  // this app holds a sign-in for it (sign out forgets it)
};
Identity describe(const QUrl &server, const QJsonObject &principal);
// Forgets every sign-in this app holds for the server: SSH, OIDC (its
// refresh token too) and a sign-in command's headers.
void forget(const QUrl &server);
bool signedIn(const QUrl &server);
// "18:40", or "Tue 18:40" when not today, from seconds since the epoch.
QString when(qint64 secs);

} // namespace rexsignin

/*
 * One OIDC sign-in: renewed with the refresh token if there is one, else in
 * the browser (given five minutes).
 */
class RexOidcSignIn : public QObject
{
    Q_OBJECT

public:
    explicit RexOidcSignIn(const QUrl &server, QObject *parent = nullptr);
    void start();

signals:
    void signedIn();
    void failed(const QString &reason);

private:
    void discover(const QJsonObject &issuer);
    void browse();
    void refresh(const QString &refreshToken);
    void onCallback();
    void exchange(const QList<QPair<QString, QString>> &form);
    void get(const QUrl &url, bool server, std::function<void(int, const QByteArray &, const QString &)> done);
    void fail(const QString &reason);

    QUrl m_server;  // http(s)://host:port
    QNetworkAccessManager *m_nam = nullptr;
    QTcpServer *m_listener = nullptr;
    QString m_issuer, m_clientId, m_clientSecret, m_scopes;
    QUrl m_authorize, m_token;
    QByteArray m_verifier, m_state;
    QString m_redirect;
    bool m_done = false;
    bool m_fromKeychain = false;  // renewing with the keychain's refresh token
    QString m_refreshToken;       // the one being renewed with
};
