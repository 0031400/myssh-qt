#include "AppPaths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace AppPaths {

QString baseDirectory()
{
    return QCoreApplication::applicationDirPath();
}

QString expandHome(const QString &path)
{
    if (path.isEmpty())
        return path;
    const QString home = QDir::homePath();
    if (path == QLatin1String("~"))
        return home;
    if (path.startsWith(QLatin1String("~/")) || path.startsWith(QLatin1String("~\\")))
        return QDir(home).filePath(path.mid(2));
    return path;
}

QString dataDirectory()
{
    QString configured;
    const QString configPath = QDir(baseDirectory()).filePath(QStringLiteral("config.json"));
    QFile f(configPath);
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject())
            configured = doc.object().value(QStringLiteral("dataDirectory")).toString().trimmed();
    }

    QString directory = configured.isEmpty() ? QStringLiteral("data") : configured;
    directory = expandHome(directory);
    if (QDir::isRelativePath(directory))
        directory = QDir(baseDirectory()).filePath(directory);
    return QDir::cleanPath(QDir(directory).absolutePath());
}

QString profilesFile() { return QDir(dataDirectory()).filePath(QStringLiteral("profiles.json")); }
QString settingsFile() { return QDir(dataDirectory()).filePath(QStringLiteral("settings.json")); }
QString transfersFile() { return QDir(dataDirectory()).filePath(QStringLiteral("transfers.json")); }

QString knownHostsFile()
{
    return QDir::home().filePath(QStringLiteral(".ssh/known_hosts"));
}

bool writeAllTextAtomic(const QString &path, const QByteArray &content, QString *error)
{
    const QString dir = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(dir)) {
        if (error) *error = QStringLiteral("无法创建目录: %1").arg(dir);
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }
    file.write(content);
    if (!file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

QByteArray readAllFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

} // namespace AppPaths
