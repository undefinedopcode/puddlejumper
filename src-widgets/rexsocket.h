/*
 * puddlejumper — Qt Widgets port.
 *
 * Distributed under the terms of the GNU General Public License v2 or later.
 */

#pragma once

#include <QByteArray>
#include <QNetworkRequest>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>

class QLocalSocket;
class QSslCertificate;
class QSslError;
class QWebSocket;

/*
 * Rex server addresses. A server is reached over TCP, http(s)://host:port,
 * or over a Unix socket, unix:///path/to/server.sock. Rex's own local
 * server listens only on its socket, $XDG_RUNTIME_DIR/rex/server.sock;
 * "unix:" alone means that one, and a bare absolute path a socket.
 *
 * On Windows it listens on a named pipe, \\.\pipe\rex-<the account's SID>,
 * which Rex writes npipe:////./pipe/NAME. Kept as npipe:///NAME (QUrl won't
 * have a path starting // without a host); typed as Rex writes it, as
 * \\.\pipe\NAME, or "unix:" for the default one.
 *
 * An http(s) address may name the account to use on the server, as Rex's
 * login server has it: https://ACCOUNT@host. It is offered as a
 * rex.as.ACCOUNT subprotocol, never sent as credentials.
 */
namespace rexaddress {

// What was typed, as a server URL (http:// added to a bare host:port).
// Invalid when it can't be one.
QUrl parse(const QString &typed);
// A server URL that can be connected to: http(s) with a host, or unix with
// a socket path.
bool isValid(const QUrl &server);
// Whether it's a local server: a Unix socket, or a Windows named pipe.
bool isUnix(const QUrl &server);
// The socket's path, or the pipe's (\\.\pipe\NAME), for a local server.
QString socketPath(const QUrl &server);
// Rex's default local socket ("" when there's no runtime directory); on
// Windows its pipe, \\.\pipe\rex-<SID>.
QString defaultSocket();
// The account named in an http(s) address ("" when none).
QString account(const QUrl &server);
// For messages: [account@]host:port, or the socket's path.
QString displayName(const QUrl &server);

} // namespace rexaddress

/*
 * Certificates trusted by hand, as ssh's known_hosts has host keys: a server
 * whose https certificate isn't trusted by the system (a self-signed one,
 * say) is accepted when its SHA-256 matches the one trusted for its host
 * and port. Kept in QSettings, rex/trustedCertificates.
 */
namespace rextrust {

// host:port of an https address ("" for others).
QString key(const QUrl &server);
// The fingerprint trusted for it ("" when none).
QString pinned(const QUrl &server);
void trust(const QUrl &server, const QString &sha256);
// A certificate's SHA-256, as colon-separated hex pairs.
QString fingerprint(const QByteArray &der);

// The last certificate a connection to this server refused, if any: its
// fingerprint, why the system doesn't trust it, and whether it replaces one
// trusted by hand.
struct Untrusted {
    QString sha256;
    QString problem;
    bool changed = false;
};
Untrusted untrusted(const QUrl &server);
// Whether to go on despite these TLS errors: the certificate is the one
// trusted by hand. Otherwise it is noted, for untrusted(), and the reason
// given.
bool accept(const QUrl &server, const QList<QSslError> &errors, const QSslCertificate &peer, QString *reason);

} // namespace rextrust

/*
 * A WebSocket to a Rex server, over TCP (QWebSocket) or a Unix socket.
 * QWebSocket can't use a Unix socket, so for one this is a small RFC 6455
 * client of its own over QLocalSocket: the HTTP upgrade (with the
 * subprotocol), masked frames out, fragments put together, pings answered,
 * and the close handshake.
 */
class RexSocket : public QObject
{
    Q_OBJECT

public:
    explicit RexSocket(QObject *parent = nullptr);
    ~RexSocket() override;

    // `server` is the server's address; `path` the endpoint ("/api/control").
    void open(const QUrl &server, const QString &path, const QString &subprotocol);
    void setMaxAllowedIncomingMessageSize(qint64 bytes) { m_maxMessage = bytes; }
    void sendTextMessage(const QString &text);
    void sendBinaryMessage(const QByteArray &data);
    void abort();
    // A clean close (the close handshake).
    void close();
    // Why it closed or failed: the server's close reason, else the error.
    QString failureReason() const;
    // The close code the server sent (1000 normal, ...), or 1006 when the
    // connection went without one. Meaningful once disconnected.
    int closeCode() const { return m_closeCode; }
    // Bytes given to send*Message not yet written to the network: for
    // sending a lot without holding it all in memory (see bytesWritten).
    qint64 bytesToWrite() const;

signals:
    void connected();
    void textMessageReceived(const QString &text);
    void binaryMessageReceived(const QByteArray &data);
    // Closed or failed (once, whichever comes first).
    void disconnected();
    // Some of what was sent has been written (bytesToWrite went down).
    void bytesWritten();

private:
    // Unix socket.
    void onLocalConnected();
    void onLocalData();
    void onLocalGone();
    bool readHandshake();
    void readFrames();
    void sendFrame(quint8 opcode, const QByteArray &payload);
    void finish(const QString &reason);
    void askWhyRefused(const QString &fallback);
    void openWeb();
    void signIn(const QString &refusal);
    void proxySignIn(const QString &refusal);
    void oidcSignIn(const QString &refusal);
    void reopenWeb();

    QWebSocket *m_web = nullptr;
    QLocalSocket *m_local = nullptr;
    qint64 m_maxMessage = 16 << 20;
    QString m_path, m_subprotocol;
    QByteArray m_key;        // Sec-WebSocket-Key
    QByteArray m_buffer;     // read, not yet taken apart
    bool m_upgraded = false;
    QByteArray m_message;    // a fragmented message so far
    quint8 m_messageOpcode = 0;
    bool m_closing = false;  // our close frame sent
    bool m_done = false;
    QString m_reason;
    int m_closeCode = 1006;
    qint64 m_queued = 0;     // QWebSocket: sent, not yet written
    QNetworkRequest m_request;  // QWebSocket: what it opened, to ask why it was refused
    QStringList m_protocols;
    bool m_opened = false;   // QWebSocket: the handshake succeeded
    bool m_asking = false;   // asking why it was refused
    QString m_tlsReason;     // QWebSocket: why the server's certificate was refused
    QUrl m_server;
    bool m_signInTried = false;  // signed in (with an SSH key) after a refusal, once
    bool m_proxyTried = false;   // ran the server's sign-in command (an auth proxy), once
    bool m_oidcTried = false;    // signed in with an identity provider after a refusal, once
    bool m_offersOidc = false;   // the refusal offered that
};
