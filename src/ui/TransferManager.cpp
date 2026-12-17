#include "TransferManager.h"
#include "Dialogs.h"
#include "../ssh/SftpSession.h"

#include <QFile>
#include <QTimer>

#include <chrono>

TransferManager::TransferManager(TransferStore &store, QObject *parent)
    : QObject(parent)
    , m_store(store)
{
}

TransferManager::~TransferManager()
{
    shutdown();
}

void TransferManager::setProfiles(const QList<SshProfile> &profiles)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_profiles.clear();
    for (const SshProfile &p : profiles)
        m_profiles.insert(p.id, p);
}

void TransferManager::start()
{
    if (m_started)
        return;
    m_started = true;
    m_shutdown = false;
    m_worker = std::thread([this] { workerLoop(); });
}

void TransferManager::shutdown()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_shutdown)
            return;
        m_shutdown = true;
        m_cancelCurrent = true;
        // 正在运行的任务重启后应显示为暂停
        for (TransferTask &t : m_store.tasksMutable()) {
            if (t.status == TransferStatus::Running)
                t.status = TransferStatus::Paused;
        }
        saveLocked();
    }
    m_cv.notify_all();
    if (m_worker.joinable())
        m_worker.join();
}

void TransferManager::notify()
{
    QMetaObject::invokeMethod(this, [this] { emit tasksChanged(); }, Qt::QueuedConnection);
}

void TransferManager::saveLocked()
{
    m_store.save();
}

TransferTask *TransferManager::findTaskLocked(const QString &id)
{
    for (TransferTask &t : m_store.tasksMutable())
        if (t.id == id)
            return &t;
    return nullptr;
}

void TransferManager::removeLater(const QString &id)
{
    QTimer::singleShot(8000, this, [this, id] {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            auto &tasks = m_store.tasksMutable();
            for (int i = 0; i < tasks.size(); ++i) {
                if (tasks[i].id == id
                    && (tasks[i].status == TransferStatus::Completed || tasks[i].status == TransferStatus::Cancelled)) {
                    tasks.removeAt(i);
                    saveLocked();
                    break;
                }
            }
        }
        notify();
    });
}

TransferTask TransferManager::enqueueUpload(const SshProfile &profile, const QString &localPath,
                                            const QString &remotePath, long long totalBytes)
{
    TransferTask task = TransferTask::createNew();
    task.profileId = profile.id;
    task.profileName = profile.name;
    task.direction = TransferDirection::Upload;
    task.localPath = localPath;
    task.remotePath = remotePath;
    task.totalBytes = totalBytes;
    task.status = TransferStatus::Pending;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_store.tasksMutable().append(task);
        saveLocked();
    }
    m_cv.notify_all();
    notify();
    return task;
}

TransferTask TransferManager::enqueueDownload(const SshProfile &profile, const QString &remotePath,
                                              const QString &localPath, long long totalBytes)
{
    TransferTask task = TransferTask::createNew();
    task.profileId = profile.id;
    task.profileName = profile.name;
    task.direction = TransferDirection::Download;
    task.localPath = localPath;
    task.remotePath = remotePath;
    task.totalBytes = totalBytes;
    task.status = TransferStatus::Pending;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_store.tasksMutable().append(task);
        saveLocked();
    }
    m_cv.notify_all();
    notify();
    return task;
}

void TransferManager::pause(const QString &id)
{
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (TransferTask *t = findTaskLocked(id)) {
            if (t->status == TransferStatus::Pending) {
                t->status = TransferStatus::Paused;
                t->updatedAt = QDateTime::currentDateTime();
                changed = true;
            } else if (t->status == TransferStatus::Running) {
                t->status = TransferStatus::Paused;
                t->updatedAt = QDateTime::currentDateTime();
                if (m_currentId == id)
                    m_cancelCurrent = true;
                changed = true;
            }
            if (changed)
                saveLocked();
        }
    }
    if (changed)
        notify();
}

void TransferManager::resume(const QString &id)
{
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (TransferTask *t = findTaskLocked(id)) {
            if (t->status == TransferStatus::Paused || t->status == TransferStatus::Failed) {
                t->status = TransferStatus::Pending;
                t->error.clear();
                t->updatedAt = QDateTime::currentDateTime();
                changed = true;
                saveLocked();
            }
        }
    }
    if (changed) {
        m_cv.notify_all();
        notify();
    }
}

void TransferManager::cancel(const QString &id)
{
    bool changed = false;
    bool wasRunning = false;
    TransferTask copy;
    bool haveCopy = false;
    SshProfile profile;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (TransferTask *t = findTaskLocked(id)) {
            if (t->status == TransferStatus::Completed || t->status == TransferStatus::Cancelled)
                return;
            wasRunning = (t->status == TransferStatus::Running && m_currentId == id);
            t->status = TransferStatus::Cancelled;
            t->updatedAt = QDateTime::currentDateTime();
            changed = true;
            saveLocked();
            if (!wasRunning) {
                copy = *t;
                haveCopy = true;
                if (m_profiles.contains(t->profileId)) {
                    profile = m_profiles.value(t->profileId);
                } else {
                    haveCopy = false;
                }
            }
        }
    }
    if (wasRunning) {
        m_cancelCurrent = true; // 由工作线程清理 .part
    } else if (haveCopy) {
        // 未在运行的任务：后台连接 SFTP 清理 .part
        std::thread([copy, profile] {
            if (copy.direction == TransferDirection::Upload) {
                SshOptions opts;
                opts.host = profile.host;
                opts.port = profile.port;
                opts.user = profile.user;
                opts.authMethods = profile.authMethods;
                opts.keyPath = profile.keyPath;
                opts.keyPassphrase = profile.keyPassphrase;
                opts.password = profile.password;
                opts.secretProvider = Dialogs::makeSecretProvider();
                opts.hostKeyVerifier = Dialogs::makeHostKeyVerifier();
                SftpSession sftp;
                QString err;
                if (sftp.connect(opts, &err)) {
                    sftp.removeFile(copy.remotePath + QStringLiteral(".part"), &err);
                    sftp.disconnect();
                }
            } else {
                QFile::remove(copy.localPath + QStringLiteral(".part"));
            }
        }).detach();
    }
    if (changed) {
        notify();
        if (!wasRunning)
            removeLater(id);
    }
}

QList<TransferTask> TransferManager::tasks() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_store.tasks();
}

bool TransferManager::hasActiveTasks() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const TransferTask &t : m_store.tasks()) {
        if (t.status == TransferStatus::Pending || t.status == TransferStatus::Running)
            return true;
    }
    return false;
}

void TransferManager::workerLoop()
{
    while (true) {
        TransferTask taskCopy;
        bool haveTask = false;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            if (m_shutdown)
                break;
            for (TransferTask &t : m_store.tasksMutable()) {
                if (t.status == TransferStatus::Pending) {
                    t.status = TransferStatus::Running;
                    t.error.clear();
                    t.updatedAt = QDateTime::currentDateTime();
                    taskCopy = t;
                    m_currentId = t.id;
                    m_cancelCurrent = false;
                    haveTask = true;
                    saveLocked();
                    break;
                }
            }
            if (!haveTask) {
                m_cv.wait_for(lock, std::chrono::milliseconds(200));
                continue;
            }
        }
        notify();

        SshProfile profile;
        bool hasProfile = false;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            auto it = m_profiles.constFind(taskCopy.profileId);
            if (it != m_profiles.constEnd()) {
                profile = it.value();
                hasProfile = true;
            }
        }
        if (!hasProfile) {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (TransferTask *t = findTaskLocked(taskCopy.id)) {
                if (t->status == TransferStatus::Running) {
                    t->status = TransferStatus::Failed;
                    t->error = QStringLiteral("会话不存在或已被删除");
                    t->updatedAt = QDateTime::currentDateTime();
                }
            }
            m_currentId.clear();
            saveLocked();
            notify();
            continue;
        }

        runTask(taskCopy, profile);

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_currentId.clear();
        }
        notify();
    }
}

void TransferManager::runTask(const TransferTask &taskCopy, const SshProfile &profile)
{
    SshOptions opts;
    opts.host = profile.host;
    opts.port = profile.port;
    opts.user = profile.user;
    opts.authMethods = profile.authMethods;
    opts.keyPath = profile.keyPath;
    opts.keyPassphrase = profile.keyPassphrase;
    opts.password = profile.password;
    opts.secretProvider = Dialogs::makeSecretProvider();
    opts.hostKeyVerifier = Dialogs::makeHostKeyVerifier();

    auto fail = [&](const QString &message) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (TransferTask *t = findTaskLocked(taskCopy.id)) {
            if (t->status == TransferStatus::Running) {
                t->status = TransferStatus::Failed;
                t->error = message;
                t->updatedAt = QDateTime::currentDateTime();
            }
        }
        saveLocked();
    };

    SftpSession sftp;
    QString error;
    if (!sftp.connect(opts, &error)) {
        fail(error.isEmpty() ? QStringLiteral("无法连接") : error);
        return;
    }

    auto lastNotify = std::chrono::steady_clock::now();
    auto progress = [&](const SftpProgress &pr) {
        bool doNotify = false;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (TransferTask *t = findTaskLocked(taskCopy.id)) {
                t->bytesTransferred = pr.bytesTransferred;
                if (pr.totalBytes > 0)
                    t->totalBytes = pr.totalBytes;
                t->updatedAt = QDateTime::currentDateTime();
            }
            const auto now = std::chrono::steady_clock::now();
            if (pr.bytesTransferred >= pr.totalBytes
                || std::chrono::duration_cast<std::chrono::milliseconds>(now - lastNotify).count() > 100) {
                lastNotify = now;
                doNotify = true;
            }
        }
        if (doNotify)
            notify();
    };

    bool cancelled = false;
    bool ok = false;
    if (taskCopy.direction == TransferDirection::Upload)
        ok = sftp.uploadFile(taskCopy.localPath, taskCopy.remotePath, &m_cancelCurrent, progress, &cancelled, &error);
    else
        ok = sftp.downloadFile(taskCopy.remotePath, taskCopy.localPath, &m_cancelCurrent, progress, &cancelled, &error);

    bool removedByCancel = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        TransferTask *t = findTaskLocked(taskCopy.id);
        if (t) {
            if (m_shutdown) {
                if (t->status == TransferStatus::Running)
                    t->status = TransferStatus::Paused;
            } else if (ok) {
                t->status = TransferStatus::Completed;
                t->bytesTransferred = t->totalBytes;
                t->error.clear();
                t->updatedAt = QDateTime::currentDateTime();
                removedByCancel = false;
                if (!m_shutdown)
                    removeLater(t->id);
            } else if (t->status == TransferStatus::Cancelled) {
                removedByCancel = true;
                removedByCancel = true;
                if (!m_shutdown)
                    removeLater(t->id);
            } else if (t->status == TransferStatus::Paused) {
                // 保留 .part，等待继续
            } else {
                t->status = TransferStatus::Failed;
                t->error = error.isEmpty() ? QStringLiteral("传输失败") : error;
                t->updatedAt = QDateTime::currentDateTime();
            }
            saveLocked();
        }
    }

    if (removedByCancel) {
        // 取消：清理 .part
        if (taskCopy.direction == TransferDirection::Upload) {
            QString cleanupError;
            sftp.removeFile(taskCopy.remotePath + QStringLiteral(".part"), &cleanupError);
        } else {
            QFile::remove(taskCopy.localPath + QStringLiteral(".part"));
        }
    }
    sftp.disconnect();
}
