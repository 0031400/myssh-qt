#include "SftpSession.h"
#include "SshAuth.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <libssh/libssh.h>
#include <libssh/sftp.h>

#include <fcntl.h>

#ifdef _WIN32
#include <sys/stat.h>
#endif

namespace {

ssh_session asSsh(void *p) { return static_cast<ssh_session>(p); }
sftp_session asSftp(void *p) { return static_cast<sftp_session>(p); }

bool isDirAttributes(sftp_attributes attrs)
{
    if (!attrs)
        return false;
    if (attrs->type == SSH_FILEXFER_TYPE_DIRECTORY)
        return true;
    return (attrs->permissions & 0170000) == 0040000;
}

} // namespace

QString SftpSession::joinPath(const QString &dir, const QString &name)
{
    if (dir.isEmpty())
        return name;
    if (dir.endsWith(QLatin1Char('/')))
        return dir + name;
    return dir + QLatin1Char('/') + name;
}

SftpSession::SftpSession() = default;

SftpSession::~SftpSession()
{
    disconnect();
}

bool SftpSession::connect(const SshOptions &options, QString *error)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_sftp)
        return true;

    ssh_session session = sshConnectAuthenticated(options, error);
    if (!session)
        return false;

    sftp_session sftp = sftp_new(session);
    if (!sftp) {
        if (error) *error = QStringLiteral("无法创建 SFTP 会话：%1").arg(QString::fromUtf8(ssh_get_error(session)));
        ssh_disconnect(session);
        ssh_free(session);
        return false;
    }
    if (sftp_init(sftp) != SSH_OK) {
        if (error) *error = QStringLiteral("SFTP 初始化失败：%1").arg(QString::fromUtf8(ssh_get_error(session)));
        sftp_free(sftp);
        ssh_disconnect(session);
        ssh_free(session);
        return false;
    }
    m_session = session;
    m_sftp = sftp;
    return true;
}

void SftpSession::disconnect()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_sftp) {
        sftp_free(asSftp(m_sftp));
        m_sftp = nullptr;
    }
    if (m_session) {
        ssh_disconnect(asSsh(m_session));
        ssh_free(asSsh(m_session));
        m_session = nullptr;
    }
}

bool SftpSession::isConnected() const
{
    return m_sftp != nullptr;
}

QString SftpSession::errorText(const QString &prefix) const
{
    const char *msg = m_session ? ssh_get_error(asSsh(m_session)) : nullptr;
    if (msg && *msg)
        return QStringLiteral("%1：%2").arg(prefix, QString::fromUtf8(msg));
    return prefix;
}

QString SftpSession::homeDirectory(QString *error)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_sftp) {
        if (error) *error = QStringLiteral("SFTP 未连接");
        return QStringLiteral("/");
    }
    char *canon = sftp_canonicalize_path(asSftp(m_sftp), ".");
    if (!canon)
        return QStringLiteral("/");
    const QString result = QString::fromUtf8(canon);
    ssh_string_free_char(canon);
    return result.isEmpty() ? QStringLiteral("/") : result;
}

QList<SftpEntry> SftpSession::listDirectory(const QString &path, QString *error)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    QList<SftpEntry> entries;
    if (!m_sftp) {
        if (error) *error = QStringLiteral("SFTP 未连接");
        return entries;
    }
    sftp_dir dir = sftp_opendir(asSftp(m_sftp), path.toUtf8().constData());
    if (!dir) {
        if (error) *error = errorText(QStringLiteral("无法打开目录 %1").arg(path));
        return entries;
    }
    while (true) {
        sftp_attributes attrs = sftp_readdir(asSftp(m_sftp), dir);
        if (!attrs)
            break;
        const QString name = QString::fromUtf8(attrs->name ? attrs->name : "");
        if (name != QLatin1String(".") && name != QLatin1String("..") && !name.isEmpty()) {
            SftpEntry e;
            e.name = name;
            e.fullPath = joinPath(path, name);
            e.isDirectory = isDirAttributes(attrs);
            e.size = static_cast<long long>(attrs->size);
            e.modifiedUtc = static_cast<qint64>(attrs->mtime) * 1000;
            entries << e;
        }
        sftp_attributes_free(attrs);
    }
    sftp_closedir(dir);
    if (error) error->clear();
    return entries;
}

bool SftpSession::readAllBytes(const QString &remotePath, int maxBytes, QByteArray *out, QString *error)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    out->clear();
    if (!m_sftp) {
        if (error) *error = QStringLiteral("SFTP 未连接");
        return false;
    }
    sftp_attributes attrs = sftp_stat(asSftp(m_sftp), remotePath.toUtf8().constData());
    if (!attrs) {
        if (error) *error = errorText(QStringLiteral("无法读取文件信息 %1").arg(remotePath));
        return false;
    }
    const long long sz = static_cast<long long>(attrs->size);
    sftp_attributes_free(attrs);
    if (sz > maxBytes) {
        if (error) *error = QStringLiteral("文件超过 %1 MB").arg(maxBytes / 1024 / 1024);
        return false;
    }
    sftp_file file = sftp_open(asSftp(m_sftp), remotePath.toUtf8().constData(), O_RDONLY, 0);
    if (!file) {
        if (error) *error = errorText(QStringLiteral("无法打开文件 %1").arg(remotePath));
        return false;
    }
    QByteArray data;
    data.reserve(static_cast<int>(qMin<long long>(sz, maxBytes)));
    char buf[65536];
    while (true) {
        const ssize_t n = sftp_read(file, buf, sizeof(buf));
        if (n > 0) {
            data.append(buf, static_cast<int>(n));
            if (data.size() > maxBytes) {
                sftp_close(file);
                if (error) *error = QStringLiteral("文件超过 %1 MB").arg(maxBytes / 1024 / 1024);
                return false;
            }
        } else if (n == 0) {
            break;
        } else {
            sftp_close(file);
            if (error) *error = errorText(QStringLiteral("读取文件失败 %1").arg(remotePath));
            return false;
        }
    }
    sftp_close(file);
    *out = data;
    return true;
}

bool SftpSession::writeAllBytes(const QString &remotePath, const QByteArray &bytes, QString *error)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_sftp) {
        if (error) *error = QStringLiteral("SFTP 未连接");
        return false;
    }
    sftp_file file = sftp_open(asSftp(m_sftp), remotePath.toUtf8().constData(),
                               O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (!file) {
        if (error) *error = errorText(QStringLiteral("无法写入文件 %1").arg(remotePath));
        return false;
    }
    int offset = 0;
    while (offset < bytes.size()) {
        const ssize_t n = sftp_write(file, bytes.constData() + offset, static_cast<size_t>(bytes.size() - offset));
        if (n <= 0) {
            sftp_close(file);
            if (error) *error = errorText(QStringLiteral("写入文件失败 %1").arg(remotePath));
            return false;
        }
        offset += static_cast<int>(n);
    }
    if (sftp_close(file) != SSH_OK) {
        if (error) *error = errorText(QStringLiteral("关闭文件失败 %1").arg(remotePath));
        return false;
    }
    return true;
}

bool SftpSession::renamePath(const QString &oldPath, const QString &newPath, QString *error)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_sftp) {
        if (error) *error = QStringLiteral("SFTP 未连接");
        return false;
    }
    if (sftp_rename(asSftp(m_sftp), oldPath.toUtf8().constData(), newPath.toUtf8().constData()) == SSH_OK)
        return true;
    // 某些服务器不允许覆盖已存在的目标文件：先删目标再重试
    sftp_unlink(asSftp(m_sftp), newPath.toUtf8().constData());
    if (sftp_rename(asSftp(m_sftp), oldPath.toUtf8().constData(), newPath.toUtf8().constData()) == SSH_OK)
        return true;
    if (error) *error = errorText(QStringLiteral("重命名失败"));
    return false;
}

bool SftpSession::createDirectory(const QString &remotePath, QString *error)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_sftp) {
        if (error) *error = QStringLiteral("SFTP 未连接");
        return false;
    }
    if (sftp_mkdir(asSftp(m_sftp), remotePath.toUtf8().constData(), 0755) != SSH_OK) {
        if (error) *error = errorText(QStringLiteral("新建文件夹失败"));
        return false;
    }
    return true;
}

bool SftpSession::removeFile(const QString &remotePath, QString *error)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_sftp) {
        if (error) *error = QStringLiteral("SFTP 未连接");
        return false;
    }
    if (sftp_unlink(asSftp(m_sftp), remotePath.toUtf8().constData()) != SSH_OK) {
        if (error) *error = errorText(QStringLiteral("删除失败"));
        return false;
    }
    return true;
}

bool SftpSession::removeRecursiveUnlocked(const QString &path, bool isDirectory, QString *error)
{
    if (!isDirectory) {
        if (sftp_unlink(asSftp(m_sftp), path.toUtf8().constData()) != SSH_OK) {
            if (error) *error = errorText(QStringLiteral("删除失败 %1").arg(path));
            return false;
        }
        return true;
    }
    sftp_dir dir = sftp_opendir(asSftp(m_sftp), path.toUtf8().constData());
    if (!dir) {
        if (error) *error = errorText(QStringLiteral("无法打开目录 %1").arg(path));
        return false;
    }
    QList<SftpEntry> children;
    while (true) {
        sftp_attributes attrs = sftp_readdir(asSftp(m_sftp), dir);
        if (!attrs)
            break;
        const QString name = QString::fromUtf8(attrs->name ? attrs->name : "");
        if (name != QLatin1String(".") && name != QLatin1String("..") && !name.isEmpty()) {
            SftpEntry e;
            e.name = name;
            e.fullPath = joinPath(path, name);
            e.isDirectory = isDirAttributes(attrs);
            children << e;
        }
        sftp_attributes_free(attrs);
    }
    sftp_closedir(dir);
    for (const SftpEntry &e : children) {
        if (!removeRecursiveUnlocked(e.fullPath, e.isDirectory, error))
            return false;
    }
    if (sftp_rmdir(asSftp(m_sftp), path.toUtf8().constData()) != SSH_OK) {
        if (error) *error = errorText(QStringLiteral("删除目录失败 %1").arg(path));
        return false;
    }
    return true;
}

bool SftpSession::removePath(const QString &remotePath, bool isDirectory, QString *error)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_sftp) {
        if (error) *error = QStringLiteral("SFTP 未连接");
        return false;
    }
    return removeRecursiveUnlocked(remotePath, isDirectory, error);
}

bool SftpSession::statSize(const QString &remotePath, long long *size, QString *error)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_sftp) {
        if (error) *error = QStringLiteral("SFTP 未连接");
        return false;
    }
    sftp_attributes attrs = sftp_stat(asSftp(m_sftp), remotePath.toUtf8().constData());
    if (!attrs) {
        if (error) *error = errorText(QStringLiteral("无法读取文件信息"));
        return false;
    }
    *size = static_cast<long long>(attrs->size);
    sftp_attributes_free(attrs);
    return true;
}

bool SftpSession::uploadFile(const QString &localPath, const QString &remotePath,
                             const std::atomic<bool> *cancel,
                             const std::function<void(const SftpProgress &)> &progress,
                             bool *cancelled, QString *error)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (cancelled) *cancelled = false;
    if (!m_sftp) {
        if (error) *error = QStringLiteral("SFTP 未连接");
        return false;
    }
    QFile local(localPath);
    if (!local.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法打开本地文件：%1").arg(local.errorString());
        return false;
    }
    const long long total = local.size();
    const QByteArray partQ = (remotePath + QStringLiteral(".part")).toUtf8();
    const char *part = partQ.constData();

    long long start = 0;
    if (sftp_attributes a = sftp_stat(asSftp(m_sftp), part)) {
        start = static_cast<long long>(a->size);
        sftp_attributes_free(a);
        if (start > total) {
            sftp_unlink(asSftp(m_sftp), part);
            start = 0;
        }
    }
    if (start > 0 && !local.seek(start))
        start = 0;

    sftp_file remote = sftp_open(asSftp(m_sftp), part, O_WRONLY | O_CREAT, 0644);
    if (!remote) {
        if (error) *error = errorText(QStringLiteral("无法创建远端文件"));
        return false;
    }
    if (start > 0 && sftp_seek64(remote, static_cast<uint64_t>(start)) != SSH_OK) {
        sftp_close(remote);
        if (error) *error = errorText(QStringLiteral("无法定位远端文件"));
        return false;
    }
    if (progress) progress({ start, total });

    long long written = start;
    char buf[65536];
    while (true) {
        if (cancel && cancel->load()) {
            sftp_close(remote);
            if (cancelled) *cancelled = true;
            return false;
        }
        const qint64 n = local.read(buf, sizeof(buf));
        if (n < 0) {
            sftp_close(remote);
            if (error) *error = QStringLiteral("读取本地文件失败");
            return false;
        }
        if (n == 0)
            break;
        int offset = 0;
        while (offset < n) {
            const ssize_t w = sftp_write(remote, buf + offset, static_cast<size_t>(n - offset));
            if (w <= 0) {
                sftp_close(remote);
                if (error) *error = errorText(QStringLiteral("上传写入失败"));
                return false;
            }
            offset += static_cast<int>(w);
            written += w;
        }
        if (progress) progress({ written, total });
    }
    if (sftp_close(remote) != SSH_OK) {
        if (error) *error = errorText(QStringLiteral("关闭远端文件失败"));
        return false;
    }

    // 重命名 .part -> 目标文件
    const QByteArray targetQ = remotePath.toUtf8();
    const char *target = targetQ.constData();
    if (sftp_rename(asSftp(m_sftp), part, target) != SSH_OK) {
        sftp_unlink(asSftp(m_sftp), target);
        if (sftp_rename(asSftp(m_sftp), part, target) != SSH_OK) {
            if (error) *error = errorText(QStringLiteral("无法重命名上传文件"));
            return false;
        }
    }
    if (progress) progress({ total, total });
    return true;
}

bool SftpSession::downloadFile(const QString &remotePath, const QString &localPath,
                               const std::atomic<bool> *cancel,
                               const std::function<void(const SftpProgress &)> &progress,
                               bool *cancelled, QString *error)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (cancelled) *cancelled = false;
    if (!m_sftp) {
        if (error) *error = QStringLiteral("SFTP 未连接");
        return false;
    }
    sftp_attributes attrs = sftp_stat(asSftp(m_sftp), remotePath.toUtf8().constData());
    if (!attrs) {
        if (error) *error = errorText(QStringLiteral("无法读取远端文件信息"));
        return false;
    }
    const long long total = static_cast<long long>(attrs->size);
    sftp_attributes_free(attrs);

    sftp_file remote = sftp_open(asSftp(m_sftp), remotePath.toUtf8().constData(), O_RDONLY, 0);
    if (!remote) {
        if (error) *error = errorText(QStringLiteral("无法打开远端文件"));
        return false;
    }

    const QString partPath = localPath + QStringLiteral(".part");
    QFileInfo partInfo(partPath);
    long long start = partInfo.exists() ? partInfo.size() : 0;
    if (start > total) {
        QFile::remove(partPath);
        start = 0;
    }
    if (start > 0 && sftp_seek64(remote, static_cast<uint64_t>(start)) != SSH_OK) {
        start = 0;
        sftp_seek64(remote, 0);
    }

    QDir().mkpath(QFileInfo(localPath).absolutePath());
    QFile local(partPath);
    if (!local.open(start > 0 ? (QIODevice::WriteOnly | QIODevice::Append) : (QIODevice::WriteOnly | QIODevice::Truncate))) {
        sftp_close(remote);
        if (error) *error = QStringLiteral("无法打开本地文件：%1").arg(local.errorString());
        return false;
    }
    if (progress) progress({ start, total });

    long long written = start;
    char buf[65536];
    while (true) {
        if (cancel && cancel->load()) {
            local.close();
            sftp_close(remote);
            if (cancelled) *cancelled = true;
            return false;
        }
        const ssize_t n = sftp_read(remote, buf, sizeof(buf));
        if (n > 0) {
            const qint64 w = local.write(buf, n);
            if (w != n) {
                local.close();
                sftp_close(remote);
                if (error) *error = QStringLiteral("写入本地文件失败");
                return false;
            }
            written += n;
            if (progress) progress({ written, total });
        } else if (n == 0) {
            break;
        } else {
            local.close();
            sftp_close(remote);
            if (error) *error = errorText(QStringLiteral("下载读取失败"));
            return false;
        }
    }
    local.close();
    sftp_close(remote);

    QFile::remove(localPath);
    if (!QFile::rename(partPath, localPath)) {
        if (error) *error = QStringLiteral("无法重命名下载文件：%1").arg(localPath);
        return false;
    }
    if (progress) progress({ total, total });
    return true;
}
