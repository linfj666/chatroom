#include "serverwindow.h"
#include "ui_serverwindow.h"
#include "chatserver.h"

#include <QMessageBox>
#include <QPushButton>

ServerWindow::ServerWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::ServerWindow)
{
    ui->setupUi(this);
    m_server = new ChatServer(this);

    connect(ui->btnStart, &QPushButton::clicked, this, &ServerWindow::onStartStopClicked);
    connect(m_server, &ChatServer::logMessage, this, &ServerWindow::onLogMessage);
    connect(m_server, &ChatServer::onlineCountChanged,
            this, &ServerWindow::onOnlineCountChanged);

    ui->lblStatus->setText(QStringLiteral("未启动"));
    ui->lblOnline->setText(QStringLiteral("在线人数：0"));
}

ServerWindow::~ServerWindow()
{
    delete ui;
}

void ServerWindow::onStartStopClicked()
{
    if (m_server->isListening()) {
        m_server->stop();
        ui->btnStart->setText(QStringLiteral("启动服务器"));
        ui->lblStatus->setText(QStringLiteral("已停止"));
        ui->portSpin->setEnabled(true);
        return;
    }

    const quint16 port = static_cast<quint16>(ui->portSpin->value());
    if (!m_server->start(port)) {
        QMessageBox::warning(this, QStringLiteral("启动失败"),
                             QStringLiteral("无法监听端口：%1").arg(m_server->errorString()));
        return;
    }
    ui->btnStart->setText(QStringLiteral("停止服务器"));
    ui->lblStatus->setText(QStringLiteral("运行中（端口 %1）").arg(port));
    ui->portSpin->setEnabled(false);
}

void ServerWindow::onLogMessage(const QString &line)
{
    ui->logEdit->appendPlainText(line);
}

void ServerWindow::onOnlineCountChanged(int count)
{
    ui->lblOnline->setText(QStringLiteral("在线人数：%1").arg(count));
}
