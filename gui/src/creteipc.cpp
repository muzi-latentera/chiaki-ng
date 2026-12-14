#include "creteipc.h"

#include <QCoreApplication>
#include <QIcon>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPixmap>
#include <QWindow>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")
#endif

namespace {
constexpr int kProtocol = 1;

QString argumentValue(const QStringList &arguments, const QString &name)
{
    const int at = arguments.indexOf(name);
    if (at >= 0 && at + 1 < arguments.size()) return arguments.at(at + 1);
    for (const auto &argument : arguments)
        if (argument.startsWith(name + QLatin1Char('='))) return argument.mid(name.size() + 1);
    return {};
}
}

CreteIpc *CreteIpc::instance()
{
    static CreteIpc *ipc = new CreteIpc(QCoreApplication::instance());
    return ipc;
}

bool CreteIpc::startFromArguments(const QStringList &arguments)
{
    const QString pipe = argumentValue(arguments, QStringLiteral("--crete-ipc"));
    if (pipe.isEmpty() || pipe.startsWith(QLatin1Char('-'))) return false;
    m_title = argumentValue(arguments, QStringLiteral("--crete-title")).left(120);
    m_iconPath = argumentValue(arguments, QStringLiteral("--crete-icon"));
    m_socket = new QLocalSocket(this);
    connect(m_socket, &QLocalSocket::readyRead, this, &CreteIpc::onReadyRead);
    m_socket->connectToServer(pipe);
    if (!m_socket->waitForConnected(3000)) {
        qWarning("CreteOS channel %s is not available; running as ordinary chiaki-ng", qUtf8Printable(pipe));
        m_socket->deleteLater();
        m_socket = nullptr;
        return false;
    }
    m_enabled = true;
    return true;
}

void CreteIpc::attachWindow(QWindow *window)
{
    if (!m_enabled || !window) return;
    m_window = window;
    if (!m_title.isEmpty()) window->setTitle(m_title);
#ifdef Q_OS_WIN
    const auto hwnd = reinterpret_cast<HWND>(window->winId());
    BOOL cloak = TRUE;
    m_cloaked = SUCCEEDED(DwmSetWindowAttribute(hwnd, DWMWA_CLOAK, &cloak, sizeof(cloak)));
    if (!m_iconPath.isEmpty()) {
        HICON iconLarge = nullptr;
        const std::wstring path = m_iconPath.toStdWString();
        if (ExtractIconExW(path.c_str(), 0, &iconLarge, nullptr, 1) > 0 && iconLarge) {
            window->setIcon(QIcon(QPixmap::fromImage(QImage::fromHICON(iconLarge))));
            DestroyIcon(iconLarge);
        }
    }
#endif
}

void CreteIpc::uncloak()
{
#ifdef Q_OS_WIN
    if (!m_cloaked || !m_window) return;
    BOOL cloak = FALSE;
    DwmSetWindowAttribute(reinterpret_cast<HWND>(m_window->winId()), DWMWA_CLOAK, &cloak, sizeof(cloak));
    m_cloaked = false;
    m_window->requestActivate();
#endif
}

void CreteIpc::send(const QJsonObject &message)
{
    if (!m_socket || m_socket->state() != QLocalSocket::ConnectedState) return;
    QByteArray line = QJsonDocument(message).toJson(QJsonDocument::Compact);
    line.append('\n');
    m_socket->write(line);
    m_socket->flush();
}

void CreteIpc::hello(const QJsonObject &settings)
{
    if (!m_enabled) return;
    QJsonArray list;
    for (auto it = settings.begin(); it != settings.end(); ++it)
        list.append(QJsonObject{{QStringLiteral("key"), it.key()}, {QStringLiteral("kind"), QStringLiteral("toggle")}, {QStringLiteral("value"), it.value()}});
    send({{QStringLiteral("type"), QStringLiteral("hello")}, {QStringLiteral("protocol"), kProtocol},
          {QStringLiteral("pid"), QCoreApplication::applicationPid()},
          {QStringLiteral("version"), QCoreApplication::applicationVersion()},
          {QStringLiteral("settings"), list}});
}

void CreteIpc::stage(const QString &name)
{
    if (m_enabled && !name.isEmpty()) send({{QStringLiteral("type"), QStringLiteral("stage")}, {QStringLiteral("name"), name}});
}

void CreteIpc::connected()
{
    if (m_enabled) send({{QStringLiteral("type"), QStringLiteral("connected")}});
}

void CreteIpc::firstFrame()
{
    if (!m_enabled || m_firstFrame) return;
    m_firstFrame = true;
    uncloak();
    send({{QStringLiteral("type"), QStringLiteral("first-frame")}});
}

void CreteIpc::attention(const QString &reason)
{
    if (!m_enabled) return;
    uncloak();
    send({{QStringLiteral("type"), QStringLiteral("attention")}, {QStringLiteral("reason"), reason}});
}

void CreteIpc::error(const QString &message)
{
    if (m_enabled && !message.isEmpty()) send({{QStringLiteral("type"), QStringLiteral("error")}, {QStringLiteral("message"), message.left(300)}});
}

void CreteIpc::stats(const QJsonObject &figures)
{
    if (!m_enabled) return;
    QJsonObject message = figures;
    message.insert(QStringLiteral("type"), QStringLiteral("stats"));
    send(message);
}

void CreteIpc::setting(const QString &key, const QVariant &value)
{
    if (m_enabled) send({{QStringLiteral("type"), QStringLiteral("setting")}, {QStringLiteral("key"), key}, {QStringLiteral("value"), QJsonValue::fromVariant(value)}});
}

void CreteIpc::ended(const QString &reason, const QString &message)
{
    if (!m_enabled || m_ended) return;
    m_ended = true;
    QJsonObject ending{{QStringLiteral("type"), QStringLiteral("ended")}, {QStringLiteral("reason"), reason}};
    if (!message.isEmpty()) ending.insert(QStringLiteral("message"), message.left(300));
    send(ending);
}

void CreteIpc::finish(const QString &fallbackReason)
{
    if (!m_enabled) return;
    ended(m_endingReason.isEmpty() ? fallbackReason : m_endingReason);
    if (m_socket && m_socket->state() == QLocalSocket::ConnectedState) m_socket->waitForBytesWritten(1000);
}

void CreteIpc::onReadyRead()
{
    m_readBuffer.append(m_socket->readAll());
    int newline;
    while ((newline = m_readBuffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_readBuffer.left(newline).trimmed();
        m_readBuffer.remove(0, newline + 1);
        const auto document = QJsonDocument::fromJson(line);
        if (!document.isObject()) continue;
        const auto command = document.object();
        const auto type = command.value(QStringLiteral("type")).toString();
        if (type == QStringLiteral("cancel")) emit cancelRequested();
        else if (type == QStringLiteral("disconnect")) emit disconnectRequested(command.value(QStringLiteral("quitHost")).toBool());
        else if (type == QStringLiteral("set")) emit setRequested(command.value(QStringLiteral("key")).toString(), command.value(QStringLiteral("value")).toVariant());
        else if (type == QStringLiteral("get")) emit settingsRequested();
    }
    if (m_readBuffer.size() > 64 * 1024) m_readBuffer.clear();
}
