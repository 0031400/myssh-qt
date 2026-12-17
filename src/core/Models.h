#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QUuid>

enum class AuthType {
    PrivateKey,
    Password,
    KeyboardInteractive,
};

inline QString authTypeToString(AuthType t)
{
    switch (t) {
    case AuthType::PrivateKey: return QStringLiteral("privateKey");
    case AuthType::Password: return QStringLiteral("password");
    case AuthType::KeyboardInteractive: return QStringLiteral("keyboardInteractive");
    }
    return QStringLiteral("privateKey");
}

inline bool authTypeFromString(const QString &s, AuthType *out)
{
    if (s == QLatin1String("privateKey")) { *out = AuthType::PrivateKey; return true; }
    if (s == QLatin1String("password")) { *out = AuthType::Password; return true; }
    if (s == QLatin1String("keyboardInteractive")) { *out = AuthType::KeyboardInteractive; return true; }
    if (s == QLatin1String("0")) { *out = AuthType::PrivateKey; return true; }
    if (s == QLatin1String("1")) { *out = AuthType::Password; return true; }
    if (s == QLatin1String("2")) { *out = AuthType::KeyboardInteractive; return true; }
    return false;
}

inline QString authTypeLabel(AuthType t)
{
    switch (t) {
    case AuthType::PrivateKey: return QStringLiteral("私钥");
    case AuthType::Password: return QStringLiteral("密码");
    case AuthType::KeyboardInteractive: return QStringLiteral("键盘交互");
    }
    return {};
}

struct SshProfile {
    QString id;
    QString name;
    QString host;
    int port = 22;
    QString user;
    QList<AuthType> authMethods{ AuthType::PrivateKey };
    QString keyPath;
    QString keyPassphrase; // 明文保存
    QString password;      // 明文保存

    static SshProfile createNew()
    {
        SshProfile p;
        p.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        return p;
    }

    QString subtitle() const { return QStringLiteral("%1@%2:%3").arg(user, host).arg(port); }

    QString authSummary() const
    {
        QStringList parts;
        for (AuthType t : authMethods)
            parts << authTypeLabel(t);
        return parts.join(QStringLiteral(" + "));
    }
};

enum class AppTheme { System, Light, Dark };

inline QString themeToString(AppTheme t)
{
    switch (t) {
    case AppTheme::System: return QStringLiteral("system");
    case AppTheme::Light: return QStringLiteral("light");
    case AppTheme::Dark: return QStringLiteral("dark");
    }
    return QStringLiteral("system");
}

inline AppTheme themeFromString(const QString &s)
{
    if (s.compare(QLatin1String("light"), Qt::CaseInsensitive) == 0) return AppTheme::Light;
    if (s.compare(QLatin1String("dark"), Qt::CaseInsensitive) == 0) return AppTheme::Dark;
    return AppTheme::System;
}

enum class TransferDirection { Upload, Download };

enum class TransferStatus { Pending, Running, Paused, Completed, Failed, Cancelled };

inline QString transferStatusToString(TransferStatus s)
{
    switch (s) {
    case TransferStatus::Pending: return QStringLiteral("pending");
    case TransferStatus::Running: return QStringLiteral("running");
    case TransferStatus::Paused: return QStringLiteral("paused");
    case TransferStatus::Completed: return QStringLiteral("completed");
    case TransferStatus::Failed: return QStringLiteral("failed");
    case TransferStatus::Cancelled: return QStringLiteral("cancelled");
    }
    return QStringLiteral("pending");
}

inline TransferStatus transferStatusFromString(const QString &s)
{
    if (s == QLatin1String("running")) return TransferStatus::Running;
    if (s == QLatin1String("paused")) return TransferStatus::Paused;
    if (s == QLatin1String("completed")) return TransferStatus::Completed;
    if (s == QLatin1String("failed")) return TransferStatus::Failed;
    if (s == QLatin1String("cancelled")) return TransferStatus::Cancelled;
    return TransferStatus::Pending;
}

struct TransferTask {
    QString id;
    QString profileId;
    QString profileName;
    TransferDirection direction = TransferDirection::Upload;
    QString localPath;
    QString remotePath;
    long long totalBytes = 0;
    long long bytesTransferred = 0;
    TransferStatus status = TransferStatus::Pending;
    QString error;
    QDateTime createdAt;
    QDateTime updatedAt;

    static TransferTask createNew()
    {
        TransferTask t;
        t.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        t.createdAt = t.updatedAt = QDateTime::currentDateTime();
        return t;
    }

    QString fileName() const
    {
        const QString &path = direction == TransferDirection::Upload ? localPath : remotePath;
        const int slash = path.lastIndexOf(QLatin1Char('/'));
        const int bslash = path.lastIndexOf(QLatin1Char('\\'));
        const int pos = qMax(slash, bslash);
        const QString name = pos >= 0 ? path.mid(pos + 1) : path;
        return name.isEmpty() ? path : name;
    }
};
