#pragma once

#include <QByteArray>
#include <QString>

// 远端纯文本的 UTF-8 解码/编码，保留 BOM 和换行风格。
namespace RemoteTextFile {

constexpr int MaxBytes = 2 * 1024 * 1024;

bool tryDecode(const QByteArray &bytes, QString *text, bool *bom, bool *crlf, QString *error);
QByteArray encode(const QString &text, bool bom, bool crlf);

} // namespace RemoteTextFile
