#pragma once

#include <QString>

namespace AppPaths {

QString baseDirectory();
QString dataDirectory();
QString profilesFile();
QString settingsFile();
QString transfersFile();
QString knownHostsFile();
QString expandHome(const QString &path);
bool writeAllTextAtomic(const QString &path, const QByteArray &content, QString *error = nullptr);
QByteArray readAllFile(const QString &path);

} // namespace AppPaths
