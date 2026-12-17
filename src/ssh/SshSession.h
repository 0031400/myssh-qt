#pragma once

#include "SshTypes.h"

#include <QByteArray>
#include <QObject>
#include <atomic>
#include <mutex>
#include <thread>

// 终端用的 SSH 会话：后台线程负责连接、认证、PTY shell 的读循环以及写入/窗口尺寸变更。
// 所有信号都在 UI 线程发出。
class SshShellSession : public QObject
{
    Q_OBJECT
public:
    explicit SshShellSession(QObject *parent = nullptr);
    ~SshShellSession() override;

    void start(const SshOptions &options, int cols, int rows);
    void write(const QByteArray &data);
    void resize(int cols, int rows);
    void disconnect();
    bool isConnected() const { return m_connected.load(); }

signals:
    void connected();
    void failed(const QString &error);
    void dataReceived(const QByteArray &data);
    void closed(const QString &reason);

private:
    void run(SshOptions options, int cols, int rows);
    void post(std::function<void()> fn);

    std::thread m_thread;
    std::atomic<bool> m_stop{ false };
    std::atomic<bool> m_connected{ false };
    std::mutex m_mutex;
    QList<QByteArray> m_writes;
    bool m_resizeRequested = false;
    int m_cols = 80;
    int m_rows = 24;
};
