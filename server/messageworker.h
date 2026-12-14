#ifndef MESSAGEWORKER_H
#define MESSAGEWORKER_H

#include <QByteArray>
#include <QJsonObject>
#include <QObject>

// 方法二：QObject + moveToThread，在独立线程中做 JSON 编码
// 注意：它只处理数据，不碰任何 Socket（Socket 只能在它所属的线程使用）
class MessageWorker : public QObject
{
    Q_OBJECT
public:
    explicit MessageWorker(QObject *parent = nullptr);

public slots:
    void encode(const QString &peerId, const QJsonObject &obj);

signals:
    void encoded(const QString &peerId, const QByteArray &data);
};

#endif // MESSAGEWORKER_H
