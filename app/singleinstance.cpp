#include "singleinstance.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>

namespace {
const QByteArray kActivateMessage("activate\n");
constexpr int kConnectTimeoutMs = 500;
}

SingleInstanceGuard::SingleInstanceGuard(QObject* parent)
    : QObject(parent)
{
}

QString SingleInstanceGuard::serverName()
{
    // Per user, so two signed-in users each get their own copy. The home path
    // is hashed to keep the name short and free of path characters.
    const QByteArray user = QCryptographicHash::hash(QDir::homePath().toUtf8(),
                                                     QCryptographicHash::Sha1).toHex().left(16);
    return QStringLiteral("yoloMoonlight-gui-") + QString::fromLatin1(user);
}

bool SingleInstanceGuard::notifyRunningInstance()
{
    const QString name = serverName();

    QLocalSocket socket;
    socket.connectToServer(name);
    if (socket.waitForConnected(kConnectTimeoutMs)) {
        socket.write(kActivateMessage);
        socket.waitForBytesWritten(kConnectTimeoutMs);
        socket.disconnectFromServer();
        return true;
    }

    m_Server = new QLocalServer(this);
    m_Server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_Server->listen(name)) {
        // A copy that crashed can leave a stale Unix socket behind. Nothing
        // answered above, so it is safe to remove it and try once more.
        QLocalServer::removeServer(name);
        if (!m_Server->listen(name)) {
            // Don't block startup if the guard itself can't run.
            qWarning() << "Single-instance guard unavailable:" << m_Server->errorString();
            return false;
        }
    }

    connect(m_Server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket* client = m_Server->nextPendingConnection()) {
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            connect(client, &QLocalSocket::readyRead, this, [this, client] {
                if (client->readAll().startsWith("activate")) {
                    emit activationRequested();
                }
            });
        }
    });
    return false;
}
