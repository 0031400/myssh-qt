#pragma once

#include "SshTypes.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <atomic>
#include <functional>
#include <mutex>

struct SftpEntry {
    QString name;
    QString fullPath;
    bool isDirectory = false;
    long long size = 0;
    qint64 modifiedUtc = 0;
};

struct SftpProgress {
    long long bytesTransferred = 0;
    long long totalBytes = 0;
};

// 独立的 SFTP 连接。所有公开方法内部加锁，可以从不同后台线程依次调用。
class SftpSession
{
public:
    SftpSession();
    ~SftpSession();

    SftpSession(const SftpSession &) = delete;
    SftpSession &operator=(const SftpSession &) = delete;

    bool connect(const SshOptions &options, QString *error);
    void disconnect();
    bool isConnected() const;

    QString homeDirectory(QString *error = nullptr);
    QList<SftpEntry> listDirectory(const QString &path, QString *error);
    bool readAllBytes(const QString &remotePath, int maxBytes, QByteArray *out, QString *error);
    bool writeAllBytes(const QString &remotePath, const QByteArray &bytes, QString *error);
    bool renamePath(const QString &oldPath, const QString &newPath, QString *error);
    bool createDirectory(const QString &remotePath, QString *error);
    bool removePath(const QString &remotePath, bool isDirectory, QString *error);
    bool removeFile(const QString &remotePath, QString *error);
    bool statSize(const QString &remotePath, long long *size, QString *error);

    // 通过远端/本地 .part 文件实现断点续传；拒绝覆盖已有 .part 之外不做额外检查。
    bool uploadFile(const QString &localPath, const QString &remotePath,
                    const std::atomic<bool> *cancel,
                    const std::function<void(const SftpProgress &)> &progress,
                    bool *cancelled, QString *error);
    bool downloadFile(const QString &remotePath, const QString &localPath,
                      const std::atomic<bool> *cancel,
                      const std::function<void(const SftpProgress &)> &progress,
                      bool *cancelled, QString *error);

    static QString joinPath(const QString &dir, const QString &name);

private:
    QString errorText(const QString &prefix) const;
    bool removeRecursiveUnlocked(const QString &path, bool isDirectory, QString *error);

    mutable std::mutex m_mutex;
    void *m_session = nullptr; // ssh_session
    void *m_sftp = nullptr;    // sftp_session
};
