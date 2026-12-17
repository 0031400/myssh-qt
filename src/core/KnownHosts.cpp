#include "KnownHosts.h"
#include "AppPaths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>

KnownHostsStore::KnownHostsStore(QString path)
    : m_path(path.isEmpty() ? AppPaths::knownHostsFile() : std::move(path))
{
}

HostKeyVerdict KnownHostsStore::check(const QString &host, int port, const QString &keyType, const QByteArray &blob) const
{
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return HostKeyVerdict::Unknown;

    const QString expected = QString::fromLatin1(blob.toBase64());
    bool sameHostAndType = false;

    QTextStream in(&f);
    while (!in.atEnd()) {
        const QString trimmed = in.readLine().trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#')))
            continue;
        const QStringList parts = trimmed.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.size() < 3)
            continue;
        if (!hostMatches(parts[0], host, port))
            continue;
        if (parts[1] != keyType)
            continue;
        sameHostAndType = true;
        if (parts[2] == expected)
            return HostKeyVerdict::Match;
    }
    return sameHostAndType ? HostKeyVerdict::Mismatch : HostKeyVerdict::Unknown;
}

bool KnownHostsStore::append(const QString &host, int port, const QString &keyType, const QByteArray &blob, QString *error) const
{
    const QString dir = QFileInfo(m_path).absolutePath();
    if (!QDir().mkpath(dir)) {
        if (error) *error = QStringLiteral("无法创建目录 %1").arg(dir);
        return false;
    }
    QFile f(m_path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        if (error) *error = f.errorString();
        return false;
    }
    const QString hostField = port == 22 ? host : QStringLiteral("[%1]:%2").arg(host).arg(port);
    const QString entry = QStringLiteral("%1 %2 %3\n").arg(hostField, keyType, QString::fromLatin1(blob.toBase64()));
    f.write(entry.toUtf8());
    return true;
}

bool KnownHostsStore::hostMatches(const QString &pattern, const QString &host, int port)
{
    if (pattern.startsWith(QLatin1Char('|')))
        return false;
    const QString hostWithPort = port == 22 ? host : QStringLiteral("[%1]:%2").arg(host).arg(port);
    const QStringList candidates = pattern.split(QLatin1Char(','));
    for (const QString &candidate : candidates) {
        if (candidate.compare(host, Qt::CaseInsensitive) == 0)
            return true;
        if (candidate.compare(hostWithPort, Qt::CaseInsensitive) == 0)
            return true;
        if (candidate.startsWith(QLatin1String("*."))) {
            const QString suffix = candidate.mid(1); // ".example.com"
            if (host.endsWith(suffix, Qt::CaseInsensitive) && host.size() > suffix.size())
                return true;
        }
    }
    return false;
}
