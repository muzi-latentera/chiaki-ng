#pragma once

// CreteOS mode (`chiaki stream <nickname> <host> … --crete-ipc <pipe>`): PS5/PS4 Remote Play built
// into CreteOS on Windows, as the CreteOS builds of moonlight-qt and OpenNOW are (see CRETE.md).
// The stream window is cloaked until the first frame (CreteOS's launch cover shows until then),
// chiaki-ng's own stream menu is off (CreteOS's game menu replaces it), and newline-delimited JSON
// goes over the named pipe CreteOS creates. Same envelope as the other clients (protocol 1).
//
// Client -> CreteOS
//   {"type":"hello","protocol":1,"pid":N,"version":"…","settings":[{"key","value"}…]}
//   {"type":"stage","name":"…"}  {"type":"connected"}  {"type":"first-frame"}
//   {"type":"attention","reason":"passcode"}   the console wants its login passcode: window shown
//   {"type":"error","message":"…"}  {"type":"setting","key":"…","value":…}
//   {"type":"ended","reason":"ended|cancelled|disconnected|rest|error|exited","message":"…"}
// CreteOS -> client
//   {"type":"cancel"}
//   {"type":"disconnect","quitHost":bool}   true: put the console in rest mode; false: just end
//   {"type":"set","key":"stats"|"mute","value":bool}  {"type":"get"}
//   {"type":"set","key":"psButton","value":true}    taps the PS button (the Guide button is Windows')
// Without --crete-ipc nothing here runs and chiaki-ng behaves as upstream.

#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QString>
#include <QVariant>

class QWindow;

class CreteIpc : public QObject
{
    Q_OBJECT

public:
    static CreteIpc *instance();
    bool startFromArguments(const QStringList &arguments);
    bool enabled() const { return m_enabled; }

    void attachWindow(QWindow *window);
    void hello(const QJsonObject &settings);
    void stage(const QString &name);
    void connected();
    void firstFrame();
    void attention(const QString &reason);
    void error(const QString &message);
    void setting(const QString &key, const QVariant &value);
    /** The stream's own figures every few seconds (CreteOS keeps the last ones as the game's last stream). */
    void stats(const QJsonObject &figures);
    void ended(const QString &reason, const QString &message = {});
    void finish(const QString &fallbackReason);
    void setEndingReason(const QString &reason) { m_endingReason = reason; }
    QString endingReason() const { return m_endingReason; }

signals:
    void cancelRequested();
    void disconnectRequested(bool restMode);
    void setRequested(const QString &key, const QVariant &value);
    void settingsRequested();

private:
    explicit CreteIpc(QObject *parent = nullptr) : QObject(parent) {}
    void send(const QJsonObject &message);
    void uncloak();
    void onReadyRead();

    bool m_enabled = false;
    bool m_ended = false;
    bool m_firstFrame = false;
    bool m_cloaked = false;
    QLocalSocket *m_socket = nullptr;
    QByteArray m_readBuffer;
    QWindow *m_window = nullptr;
    QString m_title;
    QString m_iconPath;
    QString m_endingReason;
};
