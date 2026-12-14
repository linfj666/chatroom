#ifndef SERVERWINDOW_H
#define SERVERWINDOW_H

#include <QMainWindow>

class ChatServer;

QT_BEGIN_NAMESPACE
namespace Ui { class ServerWindow; }
QT_END_NAMESPACE

class ServerWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit ServerWindow(QWidget *parent = nullptr);
    ~ServerWindow() override;

private slots:
    void onStartStopClicked();
    void onLogMessage(const QString &line);
    void onOnlineCountChanged(int count);

private:
    Ui::ServerWindow *ui;
    ChatServer *m_server = nullptr;
};

#endif // SERVERWINDOW_H
