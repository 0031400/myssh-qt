#pragma once

#include "../core/Models.h"
#include "../ssh/SshTypes.h"

#include <QWidget>
#include <functional>

class QSplitter;
class SftpPanel;
class SshShellSession;
class TerminalWidget;
class TransferManager;

// 一个会话标签页：左边终端 + 右边可切换显示的 SFTP 面板，各自独立的 SSH 连接。
class SessionTab : public QWidget
{
    Q_OBJECT
public:
    enum class State { Disconnected, Connecting, Connected, Failed };

    SessionTab(const SshProfile &profile, TransferManager *manager,
               std::function<void(const SecretRequest &, const QString &)> onRemember,
               QWidget *parent = nullptr);
    ~SessionTab() override;

    const SshProfile &profile() const { return m_profile; }
    QString profileId() const { return m_profile.id; }
    TerminalWidget *terminal() const { return m_terminal; }

    void start();
    void disconnectSession();
    State state() const { return m_state; }
    bool isConnected() const { return m_state == State::Connected; }
    QString stateText() const;
    QString lastError() const { return m_error; }

    void setSftpVisible(bool visible);
    bool isSftpVisible() const;
    SftpPanel *sftpPanel() const { return m_sftp; }

signals:
    void stateChanged();
    void connectFailed(const QString &error);
    void terminalTitleChanged(const QString &title);

private:
    SshProfile m_profile;
    TerminalWidget *m_terminal = nullptr;
    SshShellSession *m_session = nullptr;
    SftpPanel *m_sftp = nullptr;
    QSplitter *m_splitter = nullptr;
    QWidget *m_terminalHost = nullptr;
    std::function<void(const SecretRequest &, const QString &)> m_onRemember;
    State m_state = State::Disconnected;
    QString m_error;
};
