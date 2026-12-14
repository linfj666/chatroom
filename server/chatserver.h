#ifndef CHATSERVER_H
#define CHATSERVER_H

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

class MessageWorker;
class LogThread;

// 多用户聊天室服务器：
//   - QTcpServer / QTcpSocket 全部在主线程（创建线程）使用，网络 I/O 是异步的
//   - 线程池负责并行解析客户端发来的 JSON，再按序号在主线程还原顺序
//   - MessageWorker（moveToThread）负责 JSON 编码
//   - LogThread（QThread 子类）负责异步写日志文件
class ChatServer : public QObject
{
    Q_OBJECT
public:
    explicit ChatServer(QObject *parent = nullptr);
    ~ChatServer() override;

    bool start(quint16 port);
    void stop();
    bool isListening() const;
    int onlineCount() const;
    QString errorString() const;

signals:
    void logMessage(const QString &line);
    void onlineCountChanged(int count);
    void requestEncode(const QString &peerId, const QJsonObject &obj);

private slots:
    void onNewConnection();
    void onReadyRead();
    void onDisconnected();
    void onEncoded(const QString &peerId, const QByteArray &data);
    void onParsed(const QString &peerId, int seq, const QJsonObject &obj,
                  bool ok, const QString &error);

private:
    struct Client {
        QString peerId;
        QTcpSocket *socket = nullptr;
        QString username;
        QByteArray buffer;
        int recvSeq = 0;      // 收到并交给线程池解析的序号
        int nextSeq = 1;      // 下一次要按顺序处理的序号
        QMap<int, QJsonObject> pending;
    };

    Client *findClientByPeerId(const QString &peerId) const;
    Client *findClientByUsername(const QString &username) const;

    void processJson(Client *client, const QJsonObject &obj);
    void handleLogin(Client *client, const QJsonObject &obj);
    void handleMessage(Client *client, const QJsonObject &obj);
    void handleDisconnect(Client *client);

    void sendJson(const QString &peerId, const QJsonObject &obj);
    void broadcastJson(const QJsonObject &obj, const QString &exceptUsername = QString());
    void broadcastUserList();
    void log(const QString &line);

    QTcpServer m_server;
    QHash<QString, Client *> m_clients;      // peerId -> Client
    QHash<QTcpSocket *, QString> m_socketIds;

    QThread *m_workerThread = nullptr;
    MessageWorker *m_worker = nullptr;
    LogThread *m_logThread = nullptr;
};

#endif // CHATSERVER_H
