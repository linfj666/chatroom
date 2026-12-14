// 客户端 GUI 联调测试：真实 ClientWindow + 真实 ChatServer（offscreen 运行）
#include "chatserver.h"
#include "clientwindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTextStream>
#include <QThread>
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
    QElapsedTimer t;
    t.start();
    while (!pred()) {
        if (t.elapsed() > timeoutMs)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(3);
    }
    return true;
}

struct ClientUi {
    ClientWindow window;
    QLineEdit *ip = nullptr, *name = nullptr, *input = nullptr;
    QSpinBox *port = nullptr;
    QPushButton *login = nullptr, *send = nullptr, *quit = nullptr;
    QCheckBox *priv = nullptr;
    QStackedWidget *stack = nullptr;
    QPlainTextEdit *msg = nullptr;
    QListWidget *users = nullptr;

    ClientUi()
    {
        window.resize(820, 640);
        ip = window.findChild<QLineEdit *>(QStringLiteral("ipEdit"));
        name = window.findChild<QLineEdit *>(QStringLiteral("nameEdit"));
        input = window.findChild<QLineEdit *>(QStringLiteral("inputEdit"));
        port = window.findChild<QSpinBox *>(QStringLiteral("portSpin"));
        login = window.findChild<QPushButton *>(QStringLiteral("btnLogin"));
        send = window.findChild<QPushButton *>(QStringLiteral("btnSend"));
        quit = window.findChild<QPushButton *>(QStringLiteral("btnQuit"));
        priv = window.findChild<QCheckBox *>(QStringLiteral("chkPrivate"));
        stack = window.findChild<QStackedWidget *>(QStringLiteral("stackedWidget"));
        msg = window.findChild<QPlainTextEdit *>(QStringLiteral("msgView"));
        users = window.findChild<QListWidget *>(QStringLiteral("userList"));
        window.show();
    }

    bool onChatPage() const
    {
        return stack && stack->currentWidget()
            && stack->currentWidget()->objectName() == QLatin1String("pageChat");
    }

    QStringList userNames() const
    {
        QStringList out;
        for (int i = 0; i < users->count(); ++i)
            out << users->item(i)->text();
        return out;
    }
};

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    const quint16 port = 15556;

    ChatServer server;
    check(server.start(port), QStringLiteral("G01 服务器启动"));

    ClientUi a;
    check(a.ip && a.name && a.login && a.stack && a.msg && a.users && a.input
              && a.send && a.quit && a.priv && a.port,
          QStringLiteral("G01 客户端控件都能找到"));

    a.ip->setText(QStringLiteral("127.0.0.1"));
    a.port->setValue(port);
    a.name->setText(QStringLiteral("alice"));
    a.login->click();
    check(waitFor([&] { return a.onChatPage(); }), QStringLiteral("G02 alice 登录后切到聊天页"));
    check(waitFor([&] { return a.userNames() == QStringList({QStringLiteral("alice*")}); }),
          QStringLiteral("G02 alice 用户列表显示 alice*"));

    ClientUi b;
    b.ip->setText(QStringLiteral("127.0.0.1"));
    b.port->setValue(port);
    b.name->setText(QStringLiteral("bob"));
    b.login->click();
    check(waitFor([&] { return b.onChatPage(); }), QStringLiteral("G03 bob 登录成功"));
    check(waitFor([&] {
              return a.userNames() == QStringList({QStringLiteral("alice*"), QStringLiteral("bob")})
                  && b.userNames() == QStringList({QStringLiteral("alice"), QStringLiteral("bob*")});
          }),
          QStringLiteral("G03 两端用户列表都更新为 alice、bob"));

    // 广播
    a.input->setText(QStringLiteral("hello from alice"));
    a.send->click();
    check(waitFor([&] {
              return a.msg->toPlainText().contains(QStringLiteral("alice : hello from alice"))
                  && b.msg->toPlainText().contains(QStringLiteral("alice : hello from alice"));
          }),
          QStringLiteral("G04 广播消息在 alice、bob 聊天区显示"));

    // 私聊：alice 选中 bob，勾选私聊
    for (int i = 0; i < a.users->count(); ++i) {
        if (a.users->item(i)->text() == QStringLiteral("bob"))
            a.users->setCurrentRow(i);
    }
    a.priv->setChecked(true);
    a.input->setText(QStringLiteral("secret for bob"));
    a.send->click();
    check(waitFor([&] {
              return b.msg->toPlainText().contains(QStringLiteral("secret for bob"))
                  && a.msg->toPlainText().contains(QStringLiteral("我 -> bob : secret for bob"));
          }),
          QStringLiteral("G05 私聊在 bob 与 alice 聊天区正确显示"));

    // bob 主动退出
    b.quit->click();
    check(waitFor([&] { return b.stack->currentWidget()
                               && b.stack->currentWidget()->objectName() == QLatin1String("pageLogin"); }),
          QStringLiteral("G06 bob 退出后回到登录页"));
    check(waitFor([&] {
              return a.userNames() == QStringList({QStringLiteral("alice*")})
                  && a.msg->toPlainText().contains(QStringLiteral("bob 离开了聊天室"));
          }),
          QStringLiteral("G06 bob 退出后 alice 用户列表与系统消息更新"));

    // 服务器停止
    server.stop();
    check(waitFor([&] {
              return a.stack->currentWidget()
                       && a.stack->currentWidget()->objectName() == QLatin1String("pageLogin")
                  && a.msg->toPlainText().contains(QStringLiteral("与服务器断开连接"));
          }),
          QStringLiteral("G07 服务器停止后 alice 回到登录页并收到断线提示"));
    check(waitFor([&] { return a.login->isEnabled(); }),
          QStringLiteral("G07 断线后登录按钮恢复可用"));

    QTextStream out(stdout);
    out << "---- GUI 测试：通过 " << g_pass << " 项，失败 " << g_fail << " 项 ----\n";
    return g_fail == 0 ? 0 : 1;
}
