// 实验4 自动化测试：直接在本进程启动 ChatServer，再用 QTcpSocket 模拟多个客户端
#include "chatserver.h"

#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <QTcpSocket>
#include <QTextStream>
#include <functional>

static int g_pass = 0;
static int g_fail = 0;

static void check(bool ok, const QString &what)
{
    QTextStream out(stdout);
    if (ok) {
        ++g_pass;
        out << "PASS | " << what << "\n";
    } else {
        ++g_fail;
        out << "FAIL | " << what << "\n";
    }
}

static bool waitFor(const std::function<bool()> &pred, int timeoutMs = 4000)
{
    QElapsedTimer timer;
    timer.start();
    while (!pred()) {
        if (timer.elapsed() > timeoutMs)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(3);
    }
    return true;
}

struct TestClient
{
    QTcpSocket *socket = nullptr;
    QByteArray buffer;
    QList<QJsonObject> messages;

    explicit TestClient(QObject *parent = nullptr)
    {
        socket = new QTcpSocket(parent);
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [this]() {
            buffer.append(socket->readAll());
            for (;;) {
                const int idx = buffer.indexOf('\n');
                if (idx < 0)
                    break;
                const QByteArray line = buffer.left(idx).trimmed();
                buffer.remove(0, idx + 1);
                if (line.isEmpty())
                    continue;
                const QJsonDocument doc = QJsonDocument::fromJson(line);
                if (doc.isObject())
                    messages.append(doc.object());
            }
        });
    }

    void send(const QJsonObject &obj)
    {
        socket->write(QJsonDocument(obj).toJson(QJsonDocument::Compact) + "\n");
        socket->flush();
    }

    int countType(const QString &type) const
    {
        int n = 0;
        for (const QJsonObject &m : messages)
            if (m.value(QStringLiteral("type")).toString() == type)
                ++n;
        return n;
    }

    QJsonObject lastOfType(const QString &type) const
    {
        for (int i = messages.size() - 1; i >= 0; --i)
            if (messages.at(i).value(QStringLiteral("type")).toString() == type)
                return messages.at(i);
        return QJsonObject();
    }

    QStringList users() const
    {
        const QJsonObject obj = lastOfType(QStringLiteral("userlist"));
        QStringList list;
        for (const QJsonValue &v : obj.value(QStringLiteral("userlist")).toArray())
            list << v.toString();
        return list;
    }
};

static bool login(TestClient &c, const QString &name, quint16 port)
{
    c.socket->connectToHost(QStringLiteral("127.0.0.1"), port);
    if (!waitFor([&] { return c.socket->state() == QAbstractSocket::ConnectedState; }))
        return false;
    c.send(QJsonObject{{QStringLiteral("type"), QStringLiteral("login")},
                       {QStringLiteral("username"), name}});
    return waitFor([&] { return c.countType(QStringLiteral("login_ok")) > 0; });
}

static QList<QString> rapidTexts(const TestClient &c)
{
    QList<QString> out;
    for (const QJsonObject &m : c.messages) {
        if (m.value(QStringLiteral("type")).toString() == QLatin1String("message")
            && m.value(QStringLiteral("sender")).toString() == QLatin1String("alice")
            && m.value(QStringLiteral("text")).toString().startsWith(QStringLiteral("rapid-")))
            out << m.value(QStringLiteral("text")).toString();
    }
    return out;
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const quint16 port = 15555;

    ChatServer server;
    check(server.start(port), QStringLiteral("T01 服务器启动并监听端口 %1").arg(port));
    check(server.isListening(), QStringLiteral("T01 服务器状态为监听中"));

    TestClient a, b, c;
    check(login(a, QStringLiteral("alice"), port), QStringLiteral("T02 客户端 A(alice) 登录成功"));
    check(login(b, QStringLiteral("bob"), port), QStringLiteral("T02 客户端 B(bob) 登录成功"));
    check(login(c, QStringLiteral("carol"), port), QStringLiteral("T02 客户端 C(carol) 登录成功"));
    check(waitFor([&] { return server.onlineCount() == 3; }),
          QStringLiteral("T03 服务器在线人数为 3"));

    check(waitFor([&] {
              const QStringList want{QStringLiteral("alice"), QStringLiteral("bob"),
                                     QStringLiteral("carol")};
              return a.users() == want && b.users() == want && c.users() == want;
          }),
          QStringLiteral("T03 三个客户端看到的用户列表一致且为 3 人"));

    // 广播
    const int aMsgBefore = a.countType(QStringLiteral("message"));
    const int bMsgBefore = b.countType(QStringLiteral("message"));
    const int cMsgBefore = c.countType(QStringLiteral("message"));
    a.send(QJsonObject{{QStringLiteral("type"), QStringLiteral("message")},
                       {QStringLiteral("text"), QStringLiteral("hello everyone")}});
    check(waitFor([&] {
              return a.countType(QStringLiteral("message")) == aMsgBefore + 1
                  && b.countType(QStringLiteral("message")) == bMsgBefore + 1
                  && c.countType(QStringLiteral("message")) == cMsgBefore + 1;
          }),
          QStringLiteral("T04 广播消息每个客户端各收到 1 次"));
    check(waitFor([&] {
              const QJsonObject ma = a.lastOfType(QStringLiteral("message"));
              const QJsonObject mb = b.lastOfType(QStringLiteral("message"));
              const QJsonObject mc = c.lastOfType(QStringLiteral("message"));
              return ma.value(QStringLiteral("sender")).toString() == QLatin1String("alice")
                  && ma.value(QStringLiteral("text")).toString() == QLatin1String("hello everyone")
                  && mb.value(QStringLiteral("text")).toString() == QLatin1String("hello everyone")
                  && mc.value(QStringLiteral("text")).toString() == QLatin1String("hello everyone");
          }),
          QStringLiteral("T04 广播内容与发送者正确"));

    // 私聊
    const int aPrivBefore = a.countType(QStringLiteral("private"));
    const int bPrivBefore = b.countType(QStringLiteral("private"));
    const int cPrivBefore = c.countType(QStringLiteral("private"));
    a.send(QJsonObject{{QStringLiteral("type"), QStringLiteral("message")},
                       {QStringLiteral("to"), QStringLiteral("bob")},
                       {QStringLiteral("text"), QStringLiteral("secret")}});
    check(waitFor([&] {
              return a.countType(QStringLiteral("private")) == aPrivBefore + 1
                  && b.countType(QStringLiteral("private")) == bPrivBefore + 1;
          }),
          QStringLiteral("T05 私聊经服务器转发给目标和自己"));
    QThread::msleep(150);
    QCoreApplication::processEvents();
    check(c.countType(QStringLiteral("private")) == cPrivBefore,
          QStringLiteral("T05 私聊不会发给无关的客户端"));
    {
        const QJsonObject p = b.lastOfType(QStringLiteral("private"));
        check(p.value(QStringLiteral("sender")).toString() == QLatin1String("alice")
                  && p.value(QStringLiteral("to")).toString() == QLatin1String("bob")
                  && p.value(QStringLiteral("text")).toString() == QLatin1String("secret"),
              QStringLiteral("T05 私聊内容正确"));
    }

    // 重名登录
    TestClient d;
    d.socket->connectToHost(QStringLiteral("127.0.0.1"), port);
    check(waitFor([&] { return d.socket->state() == QAbstractSocket::ConnectedState; }),
          QStringLiteral("T06 第 4 个客户端已连接"));
    d.send(QJsonObject{{QStringLiteral("type"), QStringLiteral("login")},
                       {QStringLiteral("username"), QStringLiteral("alice")}});
    check(waitFor([&] { return d.countType(QStringLiteral("error")) == 1; }),
          QStringLiteral("T06 重名昵称 alice 被服务器拒绝"));
    check(server.onlineCount() == 3, QStringLiteral("T06 拒绝重名后在线人数仍为 3"));
    check(waitFor([&] {
              return a.users().size() == 3 && b.users().size() == 3;
          }),
          QStringLiteral("T06 拒绝重名后用户列表没有被污染"));
    d.socket->abort();

    // 快速连续发送
    const int bRapidBefore = rapidTexts(b).size();
    const int cRapidBefore = rapidTexts(c).size();
    const int aRapidBefore = rapidTexts(a).size();
    for (int i = 0; i < 20; ++i) {
        a.send(QJsonObject{{QStringLiteral("type"), QStringLiteral("message")},
                           {QStringLiteral("text"), QStringLiteral("rapid-%1").arg(i)}});
    }
    check(waitFor([&] {
              return rapidTexts(a).size() == aRapidBefore + 20
                  && rapidTexts(b).size() == bRapidBefore + 20
                  && rapidTexts(c).size() == cRapidBefore + 20;
          }, 8000),
          QStringLiteral("T07 连续快速发送 20 条，三方都收齐"));

    auto checkOrder = [](const QList<QString> &texts, int from) {
        if (texts.size() < from + 20)
            return false;
        for (int i = 0; i < 20; ++i) {
            if (texts.at(from + i) != QStringLiteral("rapid-%1").arg(i))
                return false;
        }
        return true;
    };
    check(checkOrder(rapidTexts(a), aRapidBefore), QStringLiteral("T07 A 收到的顺序正确"));
    check(checkOrder(rapidTexts(b), bRapidBefore), QStringLiteral("T07 B 收到的顺序正确且无重复"));
    check(checkOrder(rapidTexts(c), cRapidBefore), QStringLiteral("T07 C 收到的顺序正确且无重复"));

    // 客户端异常断开
    b.socket->abort();
    check(waitFor([&] { return server.onlineCount() == 2; }),
          QStringLiteral("T08 B 异常断开后在线人数变为 2"));
    check(waitFor([&] {
              return a.users() == QStringList({QStringLiteral("alice"), QStringLiteral("carol")})
                  && c.users() == QStringList({QStringLiteral("alice"), QStringLiteral("carol")});
          }),
          QStringLiteral("T08 其余客户端用户列表更新为 alice、carol"));
    check(server.isListening(), QStringLiteral("T08 B 异常断开后服务器仍然运行"));

    // 向离线用户发私聊应报错
    const int aErrBefore = a.countType(QStringLiteral("error"));
    a.send(QJsonObject{{QStringLiteral("type"), QStringLiteral("message")},
                       {QStringLiteral("to"), QStringLiteral("bob")},
                       {QStringLiteral("text"), QStringLiteral("are you there")}});
    check(waitFor([&] { return a.countType(QStringLiteral("error")) == aErrBefore + 1; }),
          QStringLiteral("T09 给离线用户发私聊会收到错误提示"));

    // 停止服务器
    server.stop();
    check(!server.isListening(), QStringLiteral("T10 服务器已停止监听"));
    check(server.onlineCount() == 0, QStringLiteral("T10 停止后在线人数清零"));
    check(waitFor([&] {
              return a.socket->state() == QAbstractSocket::UnconnectedState
                  && c.socket->state() == QAbstractSocket::UnconnectedState;
          }),
          QStringLiteral("T10 停止服务器后客户端连接断开"));

    // 重启并重连
    check(server.start(port), QStringLiteral("T11 服务器重新启动"));
    TestClient e;
    check(login(e, QStringLiteral("dave"), port), QStringLiteral("T11 停服后重连登录成功"));
    check(waitFor([&] { return server.onlineCount() == 1; }),
          QStringLiteral("T11 重连后在线人数为 1"));

    // 日志文件
    const QString logFile = QDir(QCoreApplication::applicationDirPath())
                                .filePath(QStringLiteral("logs/server_")
                                          + QDate::currentDate().toString(QStringLiteral("yyyyMMdd"))
                                          + QStringLiteral(".log"));
    check(waitFor([&] {
              QFile f(logFile);
              return f.exists() && f.size() > 0;
          }, 4000),
          QStringLiteral("T12 日志线程已生成日志文件"));
    {
        QFile f(logFile);
        f.open(QIODevice::ReadOnly | QIODevice::Text);
        const QString all = QString::fromUtf8(f.readAll());
        check(all.contains(QStringLiteral("用户 alice 登录成功"))
                  && all.contains(QStringLiteral("broadcast received"))
                  && all.contains(QStringLiteral("用户 bob 断开连接")),
              QStringLiteral("T12 日志中包含登录、广播与断开记录"));
    }

    QTextStream out(stdout);
    out << "---- 结果：通过 " << g_pass << " 项，失败 " << g_fail << " 项 ----\n";

    e.socket->abort();
    a.socket->abort();
    c.socket->abort();
    return g_fail == 0 ? 0 : 1;
}
