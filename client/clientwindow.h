#ifndef CLIENTWINDOW_H
#define CLIENTWINDOW_H

#include <QAbstractSocket>
#include <QByteArray>
#include <QJsonObject>
#include <QMainWindow>
#include <QString>

class QTcpSocket;

QT_BEGIN_NAMESPACE
namespace Ui { class ClientWindow; }
QT_END_NAMESPACE

class ClientWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit ClientWindow(QWidget *parent = nullptr);
    ~ClientWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onLoginClicked();
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void onSocketError(QAbstractSocket::SocketError error);
    void onSendClicked();
    void onQuitClicked();

private:
    void processLine(const QByteArray &line);
    void processJson(const QJsonObject &obj);
    void sendJson(const QJsonObject &obj);
    void appendText(const QString &text);

    Ui::ClientWindow *ui;
    QTcpSocket *m_socket = nullptr;
    QByteArray m_buffer;
    QString m_myName;
    bool m_quitting = false;
};

#endif // CLIENTWINDOW_H
