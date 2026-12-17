#include "SshSession.h"
#include "SshAuth.h"

#include <libssh/libssh.h>

#include <chrono>

SshShellSession::SshShellSession(QObject *parent)
    : QObject(parent)
{
}

SshShellSession::~SshShellSession()
{
    disconnect();
}

void SshShellSession::post(std::function<void()> fn)
{
    QMetaObject::invokeMethod(this, std::move(fn), Qt::QueuedConnection);
}

void SshShellSession::start(const SshOptions &options, int cols, int rows)
{
    if (m_thread.joinable())
        m_thread.join();
    m_stop = false;
    m_connected = false;
    m_cols = cols;
    m_rows = rows;
    m_thread = std::thread([this, options, cols, rows] { run(options, cols, rows); });
}

void SshShellSession::run(SshOptions options, int cols, int rows)
{
    QString error;
    ssh_session session = sshConnectAuthenticated(options, &error);
    if (!session) {
        post([this, error] { emit failed(error); });
        return;
    }

    ssh_channel channel = ssh_channel_new(session);
    if (!channel) {
        const QString err = QStringLiteral("无法创建 SSH 通道");
        ssh_disconnect(session);
        ssh_free(session);
        post([this, err] { emit failed(err); });
        return;
    }

    const QByteArray term = "xterm-256color";
    bool ok = ssh_channel_open_session(channel) == SSH_OK
        && ssh_channel_request_pty_size(channel, term.constData(), cols, rows) == SSH_OK
        && ssh_channel_request_shell(channel) == SSH_OK;
    if (!ok) {
        const QString err = QStringLiteral("无法启动远程 shell：%1").arg(QString::fromUtf8(ssh_get_error(session)));
        ssh_channel_free(channel);
        ssh_disconnect(session);
        ssh_free(session);
        post([this, err] { emit failed(err); });
        return;
    }

    m_connected = true;
    post([this] { emit connected(); });

    QString reason = QStringLiteral("远程主机关闭了连接");
    char buf[32768];
    bool stopped = false;

    while (!m_stop.load()) {
        // 发送待写数据 & 处理窗口大小变更
        QList<QByteArray> writes;
        bool doResize = false;
        int newCols = 0, newRows = 0;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            writes.swap(m_writes);
            if (m_resizeRequested) {
                doResize = true;
                newCols = m_cols;
                newRows = m_rows;
                m_resizeRequested = false;
            }
        }
        if (doResize) {
            if (ssh_channel_change_pty_size(channel, newCols, newRows) != SSH_OK) {
                // 忽略尺寸同步失败
            }
        }
        for (const QByteArray &data : writes) {
            int offset = 0;
            while (offset < data.size() && !m_stop.load()) {
                const int n = ssh_channel_write(channel, data.constData() + offset,
                                                static_cast<uint32_t>(data.size() - offset));
                if (n <= 0)
                    break;
                offset += n;
            }
        }

        const int n = ssh_channel_read_timeout(channel, buf, sizeof(buf), 0, 15);
        if (n > 0) {
            const QByteArray chunk(buf, n);
            post([this, chunk] { emit dataReceived(chunk); });
        } else if (n == SSH_AGAIN) {
            // 超时/暂时无数据（libssh >= 0.11 超时返回 SSH_AGAIN）
        } else if (n == 0) {
#if defined(LIBSSH_VERSION_INT) && LIBSSH_VERSION_INT < SSH_VERSION_INT(0, 11, 0)
            // libssh <= 0.10 在超时时也返回 0，必须用 ssh_channel_is_eof 区分真正的 EOF；
            // 否则空闲 15ms 后就会误判断开连接（Linux 发行版自带的 libssh 0.10 即如此）。
            if (!ssh_channel_is_eof(channel) && ssh_channel_is_open(channel) && !ssh_channel_is_closed(channel))
                continue;
#endif
            if (!m_stop.load())
                reason = QStringLiteral("远程主机关闭了连接");
            break;
        } else {
            // SSH_ERROR：只有通道确实关闭/EOF 才视为断开
            if (ssh_channel_is_eof(channel) || ssh_channel_is_closed(channel) || !ssh_channel_is_open(channel)) {
                if (!m_stop.load())
                    reason = QStringLiteral("连接中断");
                break;
            }
            // 旧版 libssh（尤其 Windows 构建）超时可能返回 -1：稍等后继续，避免忙等
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    if (m_stop.load())
        stopped = true;

    m_connected = false;
    ssh_channel_send_eof(channel);
    ssh_channel_close(channel);
    ssh_channel_free(channel);
    ssh_disconnect(session);
    ssh_free(session);

    if (!stopped) {
        post([this, reason] { emit closed(reason); });
    } else {
        post([this] { emit closed(QStringLiteral("已断开连接")); });
    }
}

void SshShellSession::write(const QByteArray &data)
{
    if (data.isEmpty() || m_stop.load())
        return;
    std::lock_guard<std::mutex> lock(m_mutex);
    m_writes.append(data);
}

void SshShellSession::resize(int cols, int rows)
{
    cols = qMax(1, cols);
    rows = qMax(1, rows);
    std::lock_guard<std::mutex> lock(m_mutex);
    if (cols == m_cols && rows == m_rows && !m_resizeRequested)
        return;
    m_cols = cols;
    m_rows = rows;
    m_resizeRequested = true;
}

void SshShellSession::disconnect()
{
    m_stop = true;
    if (m_thread.joinable())
        m_thread.join();
    m_connected = false;
}
