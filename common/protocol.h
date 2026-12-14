#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

// 客户端与服务端之间使用“一行一个 JSON”的文本协议（UTF-8，'\\n' 结尾）
namespace Protocol {

inline constexpr int kDefaultPort = 5555;

inline QJsonObject makeLogin(const QString &username)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("login")},
                       {QStringLiteral("username"), username}};
}

inline QJsonObject makeLogout(const QString &username)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("logout")},
                       {QStringLiteral("username"), username}};
}

inline QJsonObject makeMessage(const QString &text, const QString &to = QString())
{
    QJsonObject obj{{QStringLiteral("type"), QStringLiteral("message")},
                    {QStringLiteral("text"), text}};
    if (!to.isEmpty())
        obj.insert(QStringLiteral("to"), to);
    return obj;
}

inline QJsonObject makeError(const QString &text)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("error")},
                       {QStringLiteral("text"), text}};
}

inline QJsonObject makeUserList(const QStringList &users)
{
    QJsonArray arr;
    for (const QString &u : users)
        arr.append(u);
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("userlist")},
                       {QStringLiteral("userlist"), arr}};
}

} // namespace Protocol

#endif // PROTOCOL_H
