#include "messageworker.h"

#include <QJsonDocument>

MessageWorker::MessageWorker(QObject *parent)
    : QObject(parent)
{
}

void MessageWorker::encode(const QString &peerId, const QJsonObject &obj)
{
    QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    data.append('\n');
    emit encoded(peerId, data);
}
