#include "Stores.h"
#include "AppPaths.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

// ---------------- ProfileStore ----------------

ProfileStore::ProfileStore(QString filePath)
    : m_filePath(filePath.isEmpty() ? AppPaths::profilesFile() : std::move(filePath))
{
}

void ProfileStore::load()
{
    m_profiles.clear();
    QFile f(m_filePath);
    if (!f.exists())
        return;
    if (!f.open(QIODevice::ReadOnly))
        return;

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        f.close();
        const QString backup = QStringLiteral("%1.corrupt-%2")
            .arg(m_filePath, QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
        QFile::rename(m_filePath, backup);
        return;
    }

    const QJsonArray arr = doc.object().value(QStringLiteral("profiles")).toArray();
    QSet<QString> seen;
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        SshProfile p;
        p.id = o.value(QStringLiteral("id")).toString();
        if (p.id.isEmpty() || seen.contains(p.id))
            p.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        seen.insert(p.id);
        p.host = o.value(QStringLiteral("host")).toString().trimmed();
        p.user = o.value(QStringLiteral("user")).toString().trimmed();
        p.name = o.value(QStringLiteral("name")).toString().trimmed();
        if (p.name.isEmpty())
            p.name = p.host.isEmpty() ? QStringLiteral("未命名会话")
                                      : QStringLiteral("%1@%2").arg(p.user, p.host);
        p.port = o.value(QStringLiteral("port")).toInt(22);
        if (p.port <= 0 || p.port > 65535)
            p.port = 22;
        p.keyPath = o.value(QStringLiteral("keyPath")).toString().trimmed();
        p.keyPassphrase = o.value(QStringLiteral("keyPassphrase")).toString();
        p.password = o.value(QStringLiteral("password")).toString();
        p.authMethods.clear();
        for (const QJsonValue &av : o.value(QStringLiteral("authMethods")).toArray()) {
            AuthType t;
            if (authTypeFromString(av.toString(), &t) && !p.authMethods.contains(t))
                p.authMethods << t;
        }
        if (p.authMethods.isEmpty())
            p.authMethods << AuthType::PrivateKey;
        m_profiles << p;
    }
}

bool ProfileStore::save(QString *error) const
{
    QJsonArray arr;
    for (const SshProfile &p : m_profiles) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), p.id);
        o.insert(QStringLiteral("name"), p.name);
        o.insert(QStringLiteral("host"), p.host);
        o.insert(QStringLiteral("port"), p.port);
        o.insert(QStringLiteral("user"), p.user);
        QJsonArray methods;
        for (AuthType t : p.authMethods)
            methods.append(authTypeToString(t));
        o.insert(QStringLiteral("authMethods"), methods);
        o.insert(QStringLiteral("keyPath"), p.keyPath);
        o.insert(QStringLiteral("keyPassphrase"), p.keyPassphrase);
        o.insert(QStringLiteral("password"), p.password);
        arr.append(o);
    }
    QJsonObject root;
    root.insert(QStringLiteral("profiles"), arr);
    return AppPaths::writeAllTextAtomic(m_filePath, QJsonDocument(root).toJson(QJsonDocument::Indented), error);
}

const SshProfile *ProfileStore::find(const QString &id) const
{
    for (const SshProfile &p : m_profiles)
        if (p.id == id)
            return &p;
    return nullptr;
}

SshProfile *ProfileStore::findMutable(const QString &id)
{
    for (SshProfile &p : m_profiles)
        if (p.id == id)
            return &p;
    return nullptr;
}

void ProfileStore::upsert(const SshProfile &profile)
{
    for (SshProfile &p : m_profiles) {
        if (p.id == profile.id) {
            p = profile;
            save();
            return;
        }
    }
    m_profiles.prepend(profile);
    save();
}

bool ProfileStore::move(const QString &id, int offset)
{
    int index = -1;
    for (int i = 0; i < m_profiles.size(); ++i)
        if (m_profiles[i].id == id) { index = i; break; }
    const int target = index + offset;
    if (index < 0 || offset == 0 || target < 0 || target >= m_profiles.size())
        return false;
    const SshProfile p = m_profiles.takeAt(index);
    m_profiles.insert(target, p);
    save();
    return true;
}

bool ProfileStore::remove(const QString &id)
{
    for (int i = 0; i < m_profiles.size(); ++i) {
        if (m_profiles[i].id == id) {
            m_profiles.removeAt(i);
            save();
            return true;
        }
    }
    return false;
}

// ---------------- SettingsStore ----------------

SettingsStore::SettingsStore(QString filePath)
    : m_filePath(filePath.isEmpty() ? AppPaths::settingsFile() : std::move(filePath))
{
}

void SettingsStore::load()
{
    m_theme = AppTheme::System;
    QFile f(m_filePath);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (doc.isObject())
        m_theme = themeFromString(doc.object().value(QStringLiteral("theme")).toString());
}

void SettingsStore::save() const
{
    QJsonObject o;
    o.insert(QStringLiteral("theme"), themeToString(m_theme));
    AppPaths::writeAllTextAtomic(m_filePath, QJsonDocument(o).toJson(QJsonDocument::Indented));
}

// ---------------- TransferStore ----------------

TransferStore::TransferStore(QString filePath)
    : m_filePath(filePath.isEmpty() ? AppPaths::transfersFile() : std::move(filePath))
{
}

void TransferStore::load()
{
    m_tasks.clear();
    QFile f(m_filePath);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return;
    const QJsonArray arr = doc.object().value(QStringLiteral("tasks")).toArray();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        TransferTask t;
        t.id = o.value(QStringLiteral("id")).toString();
        if (t.id.isEmpty())
            t.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        t.profileId = o.value(QStringLiteral("profileId")).toString();
        t.profileName = o.value(QStringLiteral("profileName")).toString();
        t.direction = o.value(QStringLiteral("direction")).toString() == QLatin1String("download")
            ? TransferDirection::Download : TransferDirection::Upload;
        t.localPath = o.value(QStringLiteral("localPath")).toString();
        t.remotePath = o.value(QStringLiteral("remotePath")).toString();
        t.totalBytes = static_cast<long long>(o.value(QStringLiteral("totalBytes")).toDouble());
        t.bytesTransferred = static_cast<long long>(o.value(QStringLiteral("bytesTransferred")).toDouble());
        t.status = transferStatusFromString(o.value(QStringLiteral("status")).toString());
        t.createdAt = QDateTime::fromString(o.value(QStringLiteral("createdAt")).toString(), Qt::ISODate);
        t.updatedAt = QDateTime::fromString(o.value(QStringLiteral("updatedAt")).toString(), Qt::ISODate);
        if (t.status == TransferStatus::Completed || t.status == TransferStatus::Cancelled)
            continue;
        if (t.status == TransferStatus::Running)
            t.status = TransferStatus::Paused;
        t.error.clear();
        m_tasks << t;
    }
}

void TransferStore::save() const
{
    QJsonArray arr;
    for (const TransferTask &t : m_tasks) {
        if (t.status == TransferStatus::Completed || t.status == TransferStatus::Cancelled)
            continue;
        QJsonObject o;
        o.insert(QStringLiteral("id"), t.id);
        o.insert(QStringLiteral("profileId"), t.profileId);
        o.insert(QStringLiteral("profileName"), t.profileName);
        o.insert(QStringLiteral("direction"), t.direction == TransferDirection::Download ? QStringLiteral("download") : QStringLiteral("upload"));
        o.insert(QStringLiteral("localPath"), t.localPath);
        o.insert(QStringLiteral("remotePath"), t.remotePath);
        o.insert(QStringLiteral("totalBytes"), static_cast<double>(t.totalBytes));
        o.insert(QStringLiteral("bytesTransferred"), static_cast<double>(t.bytesTransferred));
        o.insert(QStringLiteral("status"), transferStatusToString(t.status));
        o.insert(QStringLiteral("createdAt"), t.createdAt.toString(Qt::ISODate));
        o.insert(QStringLiteral("updatedAt"), t.updatedAt.toString(Qt::ISODate));
        arr.append(o);
    }
    QJsonObject root;
    root.insert(QStringLiteral("tasks"), arr);
    AppPaths::writeAllTextAtomic(m_filePath, QJsonDocument(root).toJson(QJsonDocument::Indented));
}
