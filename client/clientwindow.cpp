#include "clientwindow.h"
#include "ui_clientwindow.h"
#include "protocol.h"

#include <QCloseEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTcpSocket>

ClientWindow::ClientWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::ClientWindow)
{
    ui->setupUi(this);
    ui->stackedWidget->setCurrentWidget(ui->pageLogin);
    ui->lblLoginStatus->setText(QStringLiteral("未连接"));

    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected, this, &ClientWindow::onConnected);
    connect(m_socket, &QTcpSocket::disconnected, this, &ClientWindow::onDisconnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &ClientWindow::onReadyRead);
    connect(m_socket, &QAbstractSocket::errorOccurred, this, &ClientWindow::onSocketError);

    connect(ui->btnLogin, &QPushButton::clicked, this, &ClientWindow::onLoginClicked);
    connect(ui->btnSend, &QPushButton::clicked, this, &ClientWindow::onSendClicked);
    connect(ui->btnQuit, &QPushButton::clicked, this, &ClientWindow::onQuitClicked);
    connect(ui->inputEdit, &QLineEdit::returnPressed, this, &ClientWindow::onSendClicked);
}

ClientWindow::~ClientWindow()
{
    delete ui;
}

void ClientWindow::onLoginClicked()
{
    const QString name = ui->nameEdit->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("提示"), QStringLiteral("昵称不能为空"));
        return;
    }
    const QString host = ui->ipEdit->text().trimmed().isEmpty()
        ? QStringLiteral("127.0.0.1") : ui->ipEdit->text().trimmed();
    const quint16 port = static_cast<quint16>(ui->portSpin->value());

    if (m_socket->state() != QAbstractSocket::UnconnectedState)
        m_socket->abort();

    m_myName = name;
    m_buffer.clear();
    m_quitting = false;
    ui->btnLogin->setEnabled(false);
    ui->lblLoginStatus->setText(QStringLiteral("正在连接 %1:%2 ...").arg(host).arg(port));
    m_socket->connectToHost(host, port);
}

void ClientWindow::onConnected()
{
    ui->lblLoginStatus->setText(QStringLiteral("已连接，正在登录..."));
    sendJson(Protocol::makeLogin(m_myName));
}

void ClientWindow::onDisconnected()
{
    if (!m_quitting)
        appendText(QStringLiteral("系统：与服务器断开连接"));
    else
        appendText(QStringLiteral("系统：已退出聊天室"));

    m_quitting = false;
    ui->btnLogin->setEnabled(true);
    ui->lblLoginStatus->setText(QStringLiteral("连接已断开"));
    ui->userList->clear();
    ui->stackedWidget->setCurrentWidget(ui->pageLogin);
}

void ClientWindow::onSocketError(QAbstractSocket::SocketError)
{
    if (m_quitting)
        return;
    if (ui->stackedWidget->currentWidget() != ui->pageLogin)
        return;                       // 聊天中断线由 onDisconnected 统一提示

    ui->btnLogin->setEnabled(true);
    ui->lblLoginStatus->setText(QStringLiteral("连接失败：%1").arg(m_socket->errorString()));
    QMessageBox::warning(this, QStringLiteral("连接失败"), m_socket->errorString());
}

void ClientWindow::onReadyRead()
{
    m_buffer.append(m_socket->readAll());
    for (;;) {
        const int idx = m_buffer.indexOf('\n');
        if (idx < 0)
            break;
        const QByteArray line = m_buffer.left(idx).trimmed();
        m_buffer.remove(0, idx + 1);
        if (!line.isEmpty())
            processLine(line);
    }
}

void ClientWindow::processLine(const QByteArray &line)
{
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        appendText(QStringLiteral("系统：收到无法解析的数据"));
        return;
    }
    processJson(doc.object());
}

void ClientWindow::processJson(const QJsonObject &obj)
{
    const QString type = obj.value(QStringLiteral("type")).toString();

    if (type == QLatin1String("login_ok")) {
        m_myName = obj.value(QStringLiteral("username")).toString();
        ui->msgView->clear();
        ui->userList->clear();
        ui->inputEdit->clear();
        ui->stackedWidget->setCurrentWidget(ui->pageChat);
        appendText(QStringLiteral("系统：登录成功，你的昵称是 %1").arg(m_myName));
        ui->inputEdit->setFocus();
    } else if (type == QLatin1String("error")) {
        const QString text = obj.value(QStringLiteral("text")).toString();
        appendText(QStringLiteral("服务器：%1").arg(text));
        QMessageBox::warning(this, QStringLiteral("服务器提示"), text);
        if (ui->stackedWidget->currentWidget() == ui->pageLogin) {
            m_quitting = true;
            m_socket->disconnectFromHost();
        }
    } else if (type == QLatin1String("userlist")) {
        ui->userList->clear();
        const QJsonArray arr = obj.value(QStringLiteral("userlist")).toArray();
        for (const QJsonValue &v : arr) {
            const QString u = v.toString();
            ui->userList->addItem(u == m_myName ? u + QStringLiteral("*") : u);
        }
    } else if (type == QLatin1String("newuser")) {
        appendText(QStringLiteral("系统：%1 加入了聊天室")
                       .arg(obj.value(QStringLiteral("username")).toString()));
    } else if (type == QLatin1String("leave")) {
        appendText(QStringLiteral("系统：%1 离开了聊天室")
                       .arg(obj.value(QStringLiteral("username")).toString()));
    } else if (type == QLatin1String("message")) {
        appendText(QStringLiteral("%1 : %2")
                       .arg(obj.value(QStringLiteral("sender")).toString(),
                            obj.value(QStringLiteral("text")).toString()));
    } else if (type == QLatin1String("private")) {
        const QString sender = obj.value(QStringLiteral("sender")).toString();
        const QString to = obj.value(QStringLiteral("to")).toString();
        const QString text = obj.value(QStringLiteral("text")).toString();
        if (sender == m_myName)
            appendText(QStringLiteral("我 -> %1 : %2").arg(to, text));
        else
            appendText(QStringLiteral("【私聊】%1 -> 我 : %2").arg(sender, text));
    }
}

void ClientWindow::onSendClicked()
{
    if (ui->stackedWidget->currentWidget() != ui->pageChat)
        return;
    const QString text = ui->inputEdit->text().trimmed();
    if (text.isEmpty())
        return;
    if (m_socket->state() != QAbstractSocket::ConnectedState)
        return;

    QString to;
    if (ui->chkPrivate->isChecked()) {
        QListWidgetItem *item = ui->userList->currentItem();
        if (!item) {
            QMessageBox::information(this, QStringLiteral("提示"),
                                     QStringLiteral("请先在右侧选择要私聊的用户"));
            return;
        }
        to = item->text();
        if (to.endsWith(QLatin1Char('*')))
            to.chop(1);
        if (to == m_myName) {
            QMessageBox::warning(this, QStringLiteral("提示"), QStringLiteral("不能私聊自己"));
            return;
        }
    }

    sendJson(Protocol::makeMessage(text, to));
    ui->inputEdit->clear();
    ui->inputEdit->setFocus();
}

void ClientWindow::onQuitClicked()
{
    m_quitting = true;
    if (m_socket->state() == QAbstractSocket::ConnectedState)
        sendJson(Protocol::makeLogout(m_myName));
    m_socket->disconnectFromHost();
}

void ClientWindow::closeEvent(QCloseEvent *event)
{
    if (m_socket->state() == QAbstractSocket::ConnectedState) {
        sendJson(Protocol::makeLogout(m_myName));
        m_socket->disconnectFromHost();
        m_socket->waitForDisconnected(300);
    }
    QMainWindow::closeEvent(event);
}

void ClientWindow::sendJson(const QJsonObject &obj)
{
    QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    data.append('\n');
    m_socket->write(data);
}

void ClientWindow::appendText(const QString &text)
{
    ui->msgView->appendPlainText(text);
}
