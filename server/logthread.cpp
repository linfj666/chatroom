#include "logthread.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutexLocker>
#include <QTextStream>

LogThread::LogThread(QObject *parent)
    : QThread(parent)
{
}

LogThread::~LogThread()
{
    stop();
}

void LogThread::enqueue(const QString &line)
{
    QMutexLocker locker(&m_mutex);
    m_queue.enqueue(line);
    m_cond.wakeOne();
}

void LogThread::stop()
{
    {
        QMutexLocker locker(&m_mutex);
        m_running = false;
        m_cond.wakeAll();
    }
    if (isRunning())
        wait();
}

void LogThread::run()
{
    QDir dir(QCoreApplication::applicationDirPath() + QStringLiteral("/logs"));
    dir.mkpath(QStringLiteral("."));
    const QString path = dir.filePath(
        QStringLiteral("server_") + QDate::currentDate().toString(QStringLiteral("yyyyMMdd"))
        + QStringLiteral(".log"));

    QFile file(path);
    file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
    QTextStream out(&file);

    for (;;) {
        QString line;
        {
            QMutexLocker locker(&m_mutex);
            while (m_queue.isEmpty() && m_running)
                m_cond.wait(&m_mutex);
            if (m_queue.isEmpty() && !m_running)
                break;
            line = m_queue.dequeue();
        }
        out << QDateTime::currentDateTime().toString(QStringLiteral("hh:mm:ss.zzz "))
            << line << '\n';
        out.flush();
        emit logWritten(line);
    }
    file.close();
}
