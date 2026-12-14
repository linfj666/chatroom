#include "chatserver.h"
#include "logthread.h"
#include "messageworker.h"
#include "protocol.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QMetaObject>
#include <QMetaType>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>

// ---------------------------------------------------------------------------
// 线程池任务：只做 JSON 解析，不碰 Socket。
// 解析完成后通过 QueuedConnection 把结果投递回主线程，由主线程按序号处理。
// ---------------------------------------------------------------------------
class ParseTask : public QRunnable
{
public:
    ParseTask(ChatServer *server, const QString &peerId, int seq, const QByteArray &line)
        : m_server(server), m_peerId(peerId), m_seq(seq), m_line(line)
    {
        setAutoDelete(true);
    }

    void run() override
    {
        QJsonParseError err{};
        const QJsonDocument doc = QJsonDocument::fromJson(m_line, &err);
        const bool ok = (err.error == QJsonParseError::NoError && doc.isObject());
        const QJsonObject obj = ok ? doc.object() : QJsonObject();
        if (m_server) {
            QMetaObject::invokeMethod(m_server.data(), "onParsed", Qt::QueuedConnection,
                                      Q_ARG(QString, m_peerId),
                                      Q_ARG(int, m_seq),
                                      Q_ARG(QJsonObject, obj),
                                      Q_ARG(bool, ok),
                                      Q_ARG(QString, err.errorString()));
        }
    }

private:
    QPointer<ChatServer> m_server;
    QString m_peerId;
    int m_seq = 0;
    QByteArray m_line;
};

// ---------------------------------------------------------------------------

ChatServer::ChatServer(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<QJsonObject>("QJsonObject");

    // 方法一：继承 QThread 的日志线程
    m_logThread = new LogThread(this);
    m_logThread->start();

    // 方法二：QObject + moveToThread 的编码线程
    m_workerThread = new QThread(this);
    m_worker = new MessageWorker();
    m_worker->moveToThread(m_workerThread);
    connect(m_workerThread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(this, &ChatServer::requestEncode, m_worker,
            &MessageWorker::encode, Qt::QueuedConnection);
    connect(m_worker, &MessageWorker::encoded,
            this, &ChatServer::onEncoded, Qt::QueuedConnection);
    m_workerThread->start();

    connect(&m_server, &QTcpServer::newConnection, this, &ChatServer::onNewConnection);
}

ChatServer::~ChatServer()
{
    stop();
    if (m_workerThread) {
        m_workerThread->quit();
        m_workerThread->wait(3000);
        m_worker = nullptr;
    }
    if (m_logThread) {
        m_logThread->stop();
        m_logThread->wait(3000);
    }
}

bool ChatServer::start(quint16 port)
{
    if (m_server.isListening())
        return true;
    if (!m_server.listen(QHostAddress::Any, port)) {
        log(QStringLiteral("监听失败：%1").arg(m_server.errorString()));
        return false;
    }
    log(QStringLiteral("服务器已启动，端口 %1").arg(port));
    return true;
}

void ChatServer::stop()
{
    if (!m_server.isListening() && m_clients.isEmpty())
        return;
    m_server.close();
    const QList<Client *> clients = m_clients.values();
    for (Client *c : clients) {
        if (c->socket) {
            c->socket->disconnect(this);   // 防止 disconnected 信号回调
            c->socket->abort();
            c->socket->deleteLater();
        }
        delete c;
    }
    m_clients.clear();
    m_socketIds.clear();
    emit onlineCountChanged(0);
    log(QStringLiteral("服务器已停止"));
}

bool ChatServer::isListening() const
{
    return m_server.isListening();
}

int ChatServer::onlineCount() const
{
    int n = 0;
    for (Client *c : m_clients) {
        if (!c->username.isEmpty())
            ++n;
    }
    return n;
}

QString ChatServer::errorString() const
{
    return m_server.errorString();
}

void ChatServer::onNewConnection()
{
    while (m_server.hasPendingConnections()) {
        QTcpSocket *socket = m_server.nextPendingConnection();
        socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);

        Client *c = new Client;
        c->peerId = QString::number(reinterpret_cast<quintptr>(socket));
        c->socket = socket;
        m_clients.insert(c->peerId, c);
        m_socketIds.insert(socket, c->peerId);

        connect(socket, &QTcpSocket::readyRead, this, &ChatServer::onReadyRead);
        connect(socket, &QTcpSocket::disconnected, this, &ChatServer::onDisconnected);
        log(QStringLiteral("新的用户连接上了"));
    }
}

void ChatServer::onReadyRead()
{
    auto *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket)
        return;
    const QString peerId = m_socketIds.value(socket);
    Client *c = findClientByPeerId(peerId);
    if (!c)
        return;

    c->buffer.append(socket->readAll());
    for (;;) {
        const int idx = c->buffer.indexOf('\n');
        if (idx < 0)
            break;
        const QByteArray line = c->buffer.left(idx).trimmed();
        c->buffer.remove(0, idx + 1);
        if (line.isEmpty())
            continue;
        ++c->recvSeq;
        // 交给线程池解析；主线程只负责接收与发送
        QThreadPool::globalInstance()->start(new ParseTask(this, peerId, c->recvSeq, line));
    }
}

void ChatServer::onDisconnected()
{
    auto *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket)
        return;
    Client *c = findClientByPeerId(m_socketIds.value(socket));
    if (c)
        handleDisconnect(c);
}

void ChatServer::onParsed(const QString &peerId, int seq, const QJsonObject &obj,
                          bool ok, const QString &error)
{
    Client *c = findClientByPeerId(peerId);
    if (!c)
        return;                       // 客户端已经断开，丢弃迟到的解析结果
    if (!ok) {
        log(QStringLiteral("JSON 解析失败：%1").arg(error));
        return;
    }

    c->pending.insert(seq, obj);
    // 线程池并行解析可能乱序，这里按序号还原同一客户端的处理顺序
    while (c->pending.contains(c->nextSeq)) {
        const QJsonObject o = c->pending.take(c->nextSeq);
        ++c->nextSeq;
        processJson(c, o);
    }
}

void ChatServer::onEncoded(const QString &peerId, const QByteArray &data)
{
    Client *c = findClientByPeerId(peerId);
    if (!c || !c->socket)
        return;
    if (c->socket->state() == QAbstractSocket::ConnectedState) {
        c->socket->write(data);       // 跨线程结果回到主线程后才写 Socket
        c->socket->flush();
    }
}

ChatServer::Client *ChatServer::findClientByPeerId(const QString &peerId) const
{
    return m_clients.value(peerId, nullptr);
}

ChatServer::Client *ChatServer::findClientByUsername(const QString &username) const
{
    if (username.isEmpty())
        return nullptr;
    for (Client *c : m_clients) {
        if (c->username == username)
            return c;
    }
    return nullptr;
}

void ChatServer::processJson(Client *client, const QJsonObject &obj)
{
    const QString type = obj.value(QStringLiteral("type")).toString();
    log(QStringLiteral("JSON received: %1")
            .arg(QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact))));

    if (type == QLatin1String("login")) {
        handleLogin(client, obj);
    } else if (type == QLatin1String("message")) {
        handleMessage(client, obj);
    } else if (type == QLatin1String("logout")) {
        client->socket->disconnectFromHost();
    } else {
        log(QStringLiteral("未知的 JSON 类型：%1").arg(type));
    }
}

void ChatServer::handleLogin(Client *client, const QJsonObject &obj)
{
    const QString name = obj.value(QStringLiteral("username")).toString().trimmed();
    if (name.isEmpty() || name.length() > 20) {
        sendJson(client->peerId, Protocol::makeError(QStringLiteral("昵称不能为空且不超过 20 个字符")));
        return;
    }
    if (!client->username.isEmpty()) {
        sendJson(client->peerId, Protocol::makeError(QStringLiteral("你已经在聊天室里了")));
        return;
    }
    if (findClientByUsername(name)) {
        log(QStringLiteral("登录失败：昵称 %1 已被占用").arg(name));
        sendJson(client->peerId, Protocol::makeError(QStringLiteral("昵称 %1 已被占用").arg(name)));
        return;
    }

    client->username = name;
    sendJson(client->peerId, QJsonObject{{QStringLiteral("type"), QStringLiteral("login_ok")},
                                         {QStringLiteral("username"), name}});
    log(QStringLiteral("用户 %1 登录成功").arg(name));
    broadcastJson(QJsonObject{{QStringLiteral("type"), QStringLiteral("newuser")},
                              {QStringLiteral("username"), name}});
    broadcastUserList();
    emit onlineCountChanged(onlineCount());
}

void ChatServer::handleMessage(Client *client, const QJsonObject &obj)
{
    if (client->username.isEmpty()) {
        sendJson(client->peerId, Protocol::makeError(QStringLiteral("请先登录")));
        return;
    }
    const QString text = obj.value(QStringLiteral("text")).toString();
    if (text.isEmpty())
        return;
    const QString to = obj.value(QStringLiteral("to")).toString().trimmed();

    if (!to.isEmpty()) {                    // 私聊：由服务器中转，只发给目标和自己
        Client *target = findClientByUsername(to);
        if (!target) {
            sendJson(client->peerId,
                     Protocol::makeError(QStringLiteral("用户 %1 不在线").arg(to)));
            log(QStringLiteral("私聊失败：%1 不在线").arg(to));
            return;
        }
        const QJsonObject msg{{QStringLiteral("type"), QStringLiteral("private")},
                              {QStringLiteral("sender"), client->username},
                              {QStringLiteral("to"), to},
                              {QStringLiteral("text"), text}};
        sendJson(target->peerId, msg);
        if (target != client)
            sendJson(client->peerId, msg);
        log(QStringLiteral("private %1 -> %2 : %3").arg(client->username, to, text));
        return;
    }

    const QJsonObject msg{{QStringLiteral("type"), QStringLiteral("message")},
                          {QStringLiteral("sender"), client->username},
                          {QStringLiteral("text"), text}};
    log(QStringLiteral("broadcast received"));
    for (Client *c : m_clients) {
        if (c->username.isEmpty())
            continue;
        sendJson(c->peerId, msg);
        log(QStringLiteral("Sending to %1 - %2")
                .arg(c->username, QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact))));
    }
}

void ChatServer::handleDisconnect(Client *client)
{
    const QString name = client->username;
    const QString peerId = client->peerId;
    m_clients.remove(peerId);
    if (client->socket) {
        m_socketIds.remove(client->socket);
        client->socket->disconnect(this);
        client->socket->deleteLater();
    }
    delete client;

    if (!name.isEmpty()) {
        log(QStringLiteral("用户 %1 断开连接").arg(name));
        broadcastJson(QJsonObject{{QStringLiteral("type"), QStringLiteral("leave")},
                                  {QStringLiteral("username"), name}});
        broadcastUserList();
        emit onlineCountChanged(onlineCount());
    }
}

void ChatServer::sendJson(const QString &peerId, const QJsonObject &obj)
{
    emit requestEncode(peerId, obj);
}

void ChatServer::broadcastJson(const QJsonObject &obj, const QString &exceptUsername)
{
    for (Client *c : m_clients) {
        if (c->username.isEmpty())
            continue;
        if (!exceptUsername.isEmpty() && c->username == exceptUsername)
            continue;
        sendJson(c->peerId, obj);
    }
}

void ChatServer::broadcastUserList()
{
    QStringList users;
    for (Client *c : m_clients) {
        if (!c->username.isEmpty())
            users << c->username;
    }
    users.sort();
    broadcastJson(Protocol::makeUserList(users));
}

void ChatServer::log(const QString &line)
{
    emit logMessage(line);
    if (m_logThread)
        m_logThread->enqueue(line);
}
