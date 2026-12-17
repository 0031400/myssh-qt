#include "RemoteTextFile.h"

namespace RemoteTextFile {

static bool looksBinary(const QByteArray &bytes)
{
    const int count = qMin(bytes.size(), 8192);
    for (int i = 0; i < count; ++i)
        if (bytes[i] == 0)
            return true;
    return false;
}

bool tryDecode(const QByteArray &bytes, QString *text, bool *bom, bool *crlf, QString *error)
{
    text->clear();
    *bom = false;
    *crlf = false;
    error->clear();

    if (bytes.size() > MaxBytes) {
        *error = QStringLiteral("文件超过 %1 MB，暂不支持编辑").arg(MaxBytes / 1024 / 1024);
        return false;
    }
    if (looksBinary(bytes)) {
        *error = QStringLiteral("二进制文件，不支持纯文本编辑");
        return false;
    }

    int offset = 0;
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF
        && static_cast<unsigned char>(bytes[1]) == 0xBB && static_cast<unsigned char>(bytes[2]) == 0xBF) {
        *bom = true;
        offset = 3;
    }

    // 严格 UTF-8 校验
    const unsigned char *p = reinterpret_cast<const unsigned char *>(bytes.constData()) + offset;
    const int n = bytes.size() - offset;
    int i = 0;
    QString out;
    out.reserve(n);
    while (i < n) {
        const unsigned char c = p[i];
        uint cp = 0;
        int extra = 0;
        if (c < 0x80) { cp = c; extra = 0; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
        else { *error = QStringLiteral("不是 UTF-8 文本，暂不支持编辑"); return false; }
        if (i + extra >= n && extra > 0) { *error = QStringLiteral("不是 UTF-8 文本，暂不支持编辑"); return false; }
        for (int k = 1; k <= extra; ++k) {
            const unsigned char cc = p[i + k];
            if ((cc & 0xC0) != 0x80) { *error = QStringLiteral("不是 UTF-8 文本，暂不支持编辑"); return false; }
            cp = (cp << 6) | (cc & 0x3F);
        }
        // 拒绝过长编码、代理区和越界
        if ((extra == 1 && cp < 0x80) || (extra == 2 && cp < 0x800) || (extra == 3 && cp < 0x10000)
            || (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) {
            *error = QStringLiteral("不是 UTF-8 文本，暂不支持编辑");
            return false;
        }
        if (cp <= 0xFFFF) {
            out.append(QChar(static_cast<ushort>(cp)));
        } else {
            cp -= 0x10000;
            out.append(QChar(static_cast<ushort>(0xD800 + (cp >> 10))));
            out.append(QChar(static_cast<ushort>(0xDC00 + (cp & 0x3FF))));
        }
        i += extra + 1;
    }

    *crlf = out.contains(QLatin1String("\r\n"));
    out.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    out.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    *text = out;
    return true;
}

QByteArray encode(const QString &text, bool bom, bool crlf)
{
    QString normalized = text;
    normalized.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    if (crlf)
        normalized.replace(QLatin1Char('\n'), QLatin1String("\r\n"));
    QByteArray payload = normalized.toUtf8();
    if (bom)
        payload.prepend("\xEF\xBB\xBF");
    return payload;
}

} // namespace RemoteTextFile
