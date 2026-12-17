#pragma once

#include "../core/Stores.h"

#include <QHash>
#include <QObject>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

// 传输任务队列：所有上传/下载都进入队列，一次只运行一个任务，支持暂停/继续/取消并持久化。
class TransferManager : public QObject
{
    Q_OBJECT
public:
    explicit TransferManager(TransferStore &store, QObject *parent = nullptr);
    ~TransferManager() override;

    void setProfiles(const QList<SshProfile> &profiles);
    void start();
    void shutdown();

    TransferTask enqueueUpload(const SshProfile &profile, const QString &localPath,
                               const QString &remotePath, long long totalBytes);
    TransferTask enqueueDownload(const SshProfile &profile, const QString &remotePath,
                                 const QString &localPath, long long totalBytes);
    void pause(const QString &id);
    void resume(const QString &id);
    void cancel(const QString &id);

    QList<TransferTask> tasks() const;
    bool hasActiveTasks() const;

signals:
    void tasksChanged();

private:
    void workerLoop();
    void runTask(const TransferTask &taskCopy, const SshProfile &profile);
    void notify();
    void saveLocked();
    TransferTask *findTaskLocked(const QString &id);
    void removeLater(const QString &id);

    TransferStore &m_store;
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::thread m_worker;
    bool m_started = false;
    bool m_shutdown = false;
    QString m_currentId;
    std::atomic<bool> m_cancelCurrent{ false };
    QHash<QString, SshProfile> m_profiles;
};
