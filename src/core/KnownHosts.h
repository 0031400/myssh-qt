#pragma once

#include <QByteArray>
#include <QString>

enum class HostKeyVerdict { Unknown, Match, Mismatch };

// 读写 ~/.ssh/known_hosts：支持明文主机名、通配符（*.example.com）；hashed hostname 不校验。
class KnownHostsStore
{
public:
    explicit KnownHostsStore(QString path = {});

    HostKeyVerdict check(const QString &host, int port, const QString &keyType, const QByteArray &blob) const;
    bool append(const QString &host, int port, const QString &keyType, const QByteArray &blob, QString *error = nullptr) const;

private:
    static bool hostMatches(const QString &pattern, const QString &host, int port);
    QString m_path;
};
