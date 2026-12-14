#ifndef LOGTHREAD_H
#define LOGTHREAD_H

#include <QMutex>
#include <QQueue>
#include <QString>
#include <QThread>
#include <QWaitCondition>

// 方法一：继承 QThread，在子线程里把服务器日志异步写入文件
class LogThread : public QThread
{
    Q_OBJECT
public:
    explicit LogThread(QObject *parent = nullptr);
    ~LogThread() override;

    void enqueue(const QString &line);   // 线程安全：主线程调用，子线程消费
    void stop();

signals:
    void logWritten(const QString &line);

protected:
    void run() override;

private:
    QMutex m_mutex;
    QWaitCondition m_cond;
    QQueue<QString> m_queue;
    bool m_running = true;
};

#endif // LOGTHREAD_H
