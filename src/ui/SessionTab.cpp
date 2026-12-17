#include "SessionTab.h"
#include "Dialogs.h"
#include "SftpPanel.h"
#include "TerminalWidget.h"
#include "TransferManager.h"
#include "../ssh/SshSession.h"

#include <QHBoxLayout>
#include <QSplitter>
#include <QVBoxLayout>

SessionTab::SessionTab(const SshProfile &profile, TransferManager *manager,
                       std::function<void(const SecretRequest &, const QString &)> onRemember, QWidget *parent)
    : QWidget(parent)
    , m_profile(profile)
    , m_onRemember(std::move(onRemember))
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setHandleWidth(4);

    m_terminalHost = new QWidget(m_splitter);
    m_terminalHost->setStyleSheet(QStringLiteral("background: #101014;"));
    auto *hostLayout = new QVBoxLayout(m_terminalHost);
    hostLayout->setContentsMargins(6, 4, 6, 4);
    hostLayout->setSpacing(0);
    m_terminal = new TerminalWidget(m_terminalHost);
    hostLayout->addWidget(m_terminal);

    m_sftp = new SftpPanel(m_profile, manager, m_onRemember, m_splitter);
    m_sftp->setMinimumWidth(300);
    m_sftp->hide();

    m_splitter->addWidget(m_terminalHost);
    m_splitter->addWidget(m_sftp);
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 1);
    layout->addWidget(m_splitter);

    connect(m_terminal, &TerminalWidget::titleChanged, this, &SessionTab::terminalTitleChanged);
}

SessionTab::~SessionTab()
{
    if (m_session)
        m_session->disconnect();
}

QString SessionTab::stateText() const
{
    switch (m_state) {
    case State::Disconnected: return QStringLiteral("已断开");
    case State::Connecting: return QStringLiteral("连接中…");
    case State::Connected: return QStringLiteral("已连接");
    case State::Failed: return QStringLiteral("连接失败");
    }
    return {};
}

void SessionTab::start()
{
    if (m_state == State::Connecting || m_state == State::Connected)
        return;
    m_error.clear();
    m_state = State::Connecting;
    emit stateChanged();

    if (m_session)
        m_session->deleteLater();
    m_session = new SshShellSession(this);

    SshOptions opts;
    opts.host = m_profile.host;
    opts.port = m_profile.port;
    opts.user = m_profile.user;
    opts.authMethods = m_profile.authMethods;
    opts.keyPath = m_profile.keyPath;
    opts.keyPassphrase = m_profile.keyPassphrase;
    opts.password = m_profile.password;
    opts.secretProvider = Dialogs::makeSecretProvider(m_onRemember);
    opts.hostKeyVerifier = Dialogs::makeHostKeyVerifier();

    SshShellSession *session = m_session;
    connect(session, &SshShellSession::connected, this, [this, session] {
        if (session != m_session)
            return;
        m_state = State::Connected;
        emit stateChanged();
    });
    connect(session, &SshShellSession::failed, this, [this, session](const QString &error) {
        if (session != m_session)
            return;
        m_state = State::Failed;
        m_error = error;
        m_terminal->enqueueOutput(QStringLiteral("\r\n\x1b[31m[连接失败] %1\x1b[0m\r\n").arg(error).toUtf8());
        emit stateChanged();
        emit connectFailed(error);
    });
    connect(session, &SshShellSession::dataReceived, this, [this, session](const QByteArray &data) {
        if (session != m_session)
            return;
        m_terminal->enqueueOutput(data);
    });
    connect(session, &SshShellSession::closed, this, [this, session](const QString &reason) {
        if (session != m_session)
            return;
        if (m_state == State::Connected) {
            m_state = State::Disconnected;
            if (!reason.isEmpty())
                m_terminal->enqueueOutput(QStringLiteral("\r\n\x1b[33m[%1]\x1b[0m\r\n").arg(reason).toUtf8());
            emit stateChanged();
        }
    });
    connect(m_terminal, &TerminalWidget::output, session, &SshShellSession::write);
    connect(m_terminal, &TerminalWidget::resized, session, &SshShellSession::resize);

    session->start(opts, m_terminal->cols(), m_terminal->rows());
}

void SessionTab::disconnectSession()
{
    if (m_session)
        m_session->disconnect();
    if (m_sftp && m_sftp->isConnected() && !m_sftp->isBusy())
        m_sftp->disconnectSession();
    if (m_state != State::Disconnected) {
        m_state = State::Disconnected;
        emit stateChanged();
    }
}

void SessionTab::setSftpVisible(bool visible)
{
    m_sftp->setVisible(visible);
    if (visible) {
        const int total = m_splitter->width();
        if (total > 0)
            m_splitter->setSizes({ total / 2, total - total / 2 });
    }
}

bool SessionTab::isSftpVisible() const
{
    return !m_sftp->isHidden();
}
