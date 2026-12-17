#include "MainWindow.h"
#include "Dialogs.h"
#include "SessionTab.h"
#include "SftpPanel.h"
#include "TerminalWidget.h"
#include "Theme.h"
#include "TransferManager.h"
#include "TransferPanel.h"

#include <QCloseEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QStyleHints>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>

namespace {

void clearLayout(QLayout *layout)
{
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *w = item->widget())
            delete w;
        if (QLayout *child = item->layout()) {
            clearLayout(child);
            delete child;
        }
        delete item;
    }
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    g_uiParent = this;
    setWindowTitle(QStringLiteral("MySsh"));
    resize(1080, 720);
    setMinimumSize(820, 520);

    m_profileStore.load();
    m_settingsStore.load();
    m_transferStore.load();
    Theme::apply(m_settingsStore.theme());

    m_transfer = new TransferManager(m_transferStore, this);
    m_transfer->setProfiles(m_profileStore.profiles());
    m_transfer->start();

    buildUi();
    refreshQuickStart();
    updateActiveUi();

    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
        if (m_settingsStore.theme() == AppTheme::System)
            Theme::apply(AppTheme::System);
    });
}

MainWindow::~MainWindow()
{
    if (g_uiParent == this)
        g_uiParent = nullptr;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (SessionTab *tab = tabAt(i))
            tab->disconnectSession();
    }
    m_transfer->shutdown();
    m_settingsStore.save();
    event->accept();
}

void MainWindow::buildUi()
{
    auto *central = new QWidget(this);
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    root->addWidget(buildToolbar());

    m_stack = new QStackedWidget(central);
    m_quickPage = buildQuickStartPage();
    m_stack->addWidget(m_quickPage);

    m_tabs = new QTabWidget(m_stack);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(false);
    m_tabs->setElideMode(Qt::ElideRight);
    m_tabs->setUsesScrollButtons(true);
    m_tabs->setDocumentMode(true);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int) { updateActiveUi(); });
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::onCloseTab);
    m_stack->addWidget(m_tabs);
    root->addWidget(m_stack, 1);

    m_transferPanel = new TransferPanel(m_transfer, central);
    root->addWidget(m_transferPanel);

    root->addWidget(buildStatusRow());
    setCentralWidget(central);
}

QWidget *MainWindow::buildToolbar()
{
    auto *bar = new QWidget(this);
    bar->setFixedHeight(40);
    bar->setStyleSheet(QStringLiteral("background: palette(window); border-bottom: 1px solid palette(mid);"));
    auto *h = new QHBoxLayout(bar);
    h->setContentsMargins(8, 4, 8, 4);
    h->setSpacing(6);

    m_sessionMgrBtn = new QPushButton(QStringLiteral("会话管理器"), bar);
    m_sessionMgrBtn->setObjectName(QStringLiteral("sessionManagerButton"));
    m_newSessionBtn = new QPushButton(QStringLiteral("新建会话"), bar);
    m_newSessionBtn->setObjectName(QStringLiteral("newSessionButton"));
    m_connectBtn = new QPushButton(QStringLiteral("连接"), bar);
    m_connectBtn->setObjectName(QStringLiteral("connectButton"));
    m_disconnectBtn = new QPushButton(QStringLiteral("断开"), bar);
    m_disconnectBtn->setObjectName(QStringLiteral("disconnectButton"));
    m_sftpBtn = new QPushButton(QStringLiteral("SFTP"), bar);
    m_sftpBtn->setObjectName(QStringLiteral("sftpButton"));
    m_settingsBtn = new QPushButton(QStringLiteral("设置"), bar);
    m_settingsBtn->setObjectName(QStringLiteral("settingsButton"));

    h->addWidget(m_sessionMgrBtn);
    h->addWidget(m_newSessionBtn);
    h->addWidget(m_connectBtn);
    h->addWidget(m_disconnectBtn);
    h->addWidget(m_sftpBtn);
    h->addStretch(1);
    h->addWidget(m_settingsBtn);

    connect(m_sessionMgrBtn, &QPushButton::clicked, this, &MainWindow::openSessionManager);
    connect(m_newSessionBtn, &QPushButton::clicked, this, &MainWindow::openNewProfile);
    connect(m_connectBtn, &QPushButton::clicked, this, &MainWindow::onToolbarConnect);
    connect(m_disconnectBtn, &QPushButton::clicked, this, &MainWindow::onToolbarDisconnect);
    connect(m_sftpBtn, &QPushButton::clicked, this, &MainWindow::onToggleSftp);
    connect(m_settingsBtn, &QPushButton::clicked, this, &MainWindow::openSettings);
    return bar;
}

QWidget *MainWindow::buildQuickStartPage()
{
    auto *page = new QWidget(this);
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(20, 20, 20, 20);
    outer->setSpacing(10);
    outer->addStretch(2);

    auto *title = new QLabel(QStringLiteral("快速开始"), page);
    title->setAlignment(Qt::AlignCenter);
    QFont tf = title->font();
    tf.setPointSizeF(tf.pointSizeF() + 10);
    tf.setBold(true);
    title->setFont(tf);
    outer->addWidget(title);

    auto *subtitle = new QLabel(QStringLiteral("选择一个会话开始，或从会话管理器新建"), page);
    subtitle->setAlignment(Qt::AlignCenter);
    subtitle->setStyleSheet(QStringLiteral("color: gray;"));
    outer->addWidget(subtitle);

    m_emptyHint = new QLabel(QStringLiteral("还没有会话，点击“新建会话”开始。"), page);
    m_emptyHint->setAlignment(Qt::AlignCenter);
    m_emptyHint->setStyleSheet(QStringLiteral("color: gray; padding-top: 14px;"));
    outer->addWidget(m_emptyHint);

    outer->addSpacing(8);
    m_cardsSlot = new QHBoxLayout;
    outer->addLayout(m_cardsSlot);
    outer->addSpacing(8);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    auto *newBtn = new QPushButton(QStringLiteral("新建会话"), page);
    auto *mgrBtn = new QPushButton(QStringLiteral("会话管理器"), page);
    buttons->addWidget(newBtn);
    buttons->addWidget(mgrBtn);
    buttons->addStretch(1);
    outer->addLayout(buttons);
    outer->addStretch(3);

    connect(newBtn, &QPushButton::clicked, this, &MainWindow::openNewProfile);
    connect(mgrBtn, &QPushButton::clicked, this, &MainWindow::openSessionManager);
    return page;
}

QWidget *MainWindow::buildStatusRow()
{
    auto *row = new QWidget(this);
    row->setFixedHeight(26);
    row->setStyleSheet(QStringLiteral("background: palette(window); border-top: 1px solid palette(mid);"));
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(10, 0, 10, 0);
    m_statusLabel = new QLabel(row);
    m_statusLabel->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
    m_sizeLabel = new QLabel(row);
    m_sizeLabel->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
    h->addWidget(m_statusLabel, 1);
    h->addWidget(m_sizeLabel);
    return row;
}

void MainWindow::refreshQuickStart()
{
    clearLayout(m_cardsSlot);
    const auto &profiles = m_profileStore.profiles();
    m_emptyHint->setVisible(profiles.isEmpty());

    auto *host = new QWidget(m_quickPage);
    auto *grid = new QGridLayout(host);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(12);

    const int columns = 4;
    for (int i = 0; i < profiles.size(); ++i) {
        const SshProfile &p = profiles[i];
        auto *card = new QPushButton(host);
        card->setFixedSize(176, 104);
        card->setCursor(Qt::PointingHandCursor);
        card->setFocusPolicy(Qt::NoFocus);
        card->setStyleSheet(QStringLiteral(
            "QPushButton { text-align: left; padding: 0; border: 1px solid palette(mid); border-radius: 10px; background: palette(base); }"
            "QPushButton:hover { border: 1px solid #3b82f6; background: palette(alternate-base); }"));
        card->setToolTip(QStringLiteral("%1\n%2").arg(p.name, p.subtitle()));
        auto *v = new QVBoxLayout(card);
        v->setContentsMargins(12, 10, 12, 10);
        v->setSpacing(5);
        auto *name = new QLabel(p.name, card);
        name->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        QFont nf = name->font();
        nf.setPointSizeF(nf.pointSizeF() + 1);
        nf.setBold(true);
        name->setFont(nf);
        auto *endpoint = new QLabel(p.subtitle(), card);
        endpoint->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        endpoint->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
        auto *auth = new QLabel(p.authSummary(), card);
        auth->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        auth->setStyleSheet(QStringLiteral("color: gray; font-size: 10px;"));
        v->addWidget(name);
        v->addWidget(endpoint);
        v->addWidget(auth);
        v->addStretch(1);

        const QString id = p.id;
        connect(card, &QPushButton::clicked, this, [this, id] { connectProfile(id); });
        grid->addWidget(card, i / columns, i % columns);
    }
    host->setVisible(!profiles.isEmpty());
    m_cardsSlot->addStretch(1);
    m_cardsSlot->addWidget(host);
    m_cardsSlot->addStretch(1);
}

void MainWindow::onProfilesChanged()
{
    refreshQuickStart();
    m_transfer->setProfiles(m_profileStore.profiles());
    updateActiveUi();
}

void MainWindow::connectProfile(const QString &profileId)
{
    const SshProfile *profile = m_profileStore.find(profileId);
    if (!profile) {
        Dialogs::showError(this, QStringLiteral("连接"), QStringLiteral("会话不存在或已被删除"));
        return;
    }
    connectProfile(*profile);
}

void MainWindow::connectProfile(const SshProfile &profile)
{
    const QString profileId = profile.id;
    auto *tab = new SessionTab(profile, m_transfer,
        [this, profileId](const SecretRequest &request, const QString &value) {
            if (SshProfile *p = m_profileStore.findMutable(profileId)) {
                if (request.kind == SecretRequest::Kind::Password)
                    p->password = value;
                else if (request.kind == SecretRequest::Kind::KeyPassphrase)
                    p->keyPassphrase = value;
                m_profileStore.save();
                onProfilesChanged();
            }
        },
        this);

    const int index = m_tabs->addTab(tab, profile.name);
    m_tabs->setTabToolTip(index, profile.subtitle());
    connect(tab, &SessionTab::stateChanged, this, [this, tab] {
        updateTabAppearance(tab);
        if (tab == activeTab())
            updateActiveUi();
    });
    connect(tab, &SessionTab::connectFailed, this, [this](const QString &error) {
        Dialogs::showError(this, QStringLiteral("连接失败"), error);
    });
    connect(tab, &SessionTab::terminalTitleChanged, this, [this, tab](const QString &title) {
        const int idx = m_tabs->indexOf(tab);
        if (idx >= 0 && !title.isEmpty())
            m_tabs->setTabToolTip(idx, QStringLiteral("%1 · %2\n终端标题：%3").arg(tab->profile().subtitle(), tab->stateText(), title));
    });
    connect(tab->terminal(), &TerminalWidget::resized, this, [this, tab](int, int) {
        if (tab == activeTab())
            updateActiveUi();
    });

    m_tabs->setCurrentIndex(index);
    m_stack->setCurrentWidget(m_tabs);
    updateTabAppearance(tab);
    updateActiveUi();
    tab->start();
}

void MainWindow::updateTabAppearance(SessionTab *tab)
{
    const int idx = m_tabs->indexOf(tab);
    if (idx < 0)
        return;
    const QString name = tab->profile().name;
    QString text = name;
    switch (tab->state()) {
    case SessionTab::State::Connected: text = name; break;
    case SessionTab::State::Connecting: text = name + QStringLiteral(" …"); break;
    case SessionTab::State::Disconnected: text = name + QStringLiteral(" (已断开)"); break;
    case SessionTab::State::Failed: text = name + QStringLiteral(" (连接失败)"); break;
    }
    m_tabs->setTabText(idx, text);
    if (tab->state() != SessionTab::State::Connected || m_tabs->tabToolTip(idx).isEmpty())
        m_tabs->setTabToolTip(idx, QStringLiteral("%1 · %2").arg(tab->profile().subtitle(), tab->stateText()));
}

SessionTab *MainWindow::tabAt(int index) const
{
    return qobject_cast<SessionTab *>(m_tabs->widget(index));
}

SessionTab *MainWindow::activeTab() const
{
    return qobject_cast<SessionTab *>(m_tabs->currentWidget());
}

void MainWindow::updateActiveUi()
{
    SessionTab *tab = activeTab();
    const bool has = tab != nullptr;
    m_connectBtn->setEnabled(has || !m_profileStore.profiles().isEmpty());
    m_disconnectBtn->setEnabled(has);
    m_sftpBtn->setEnabled(has);
    m_sftpBtn->setText((has && tab->isSftpVisible()) ? QStringLiteral("隐藏 SFTP") : QStringLiteral("SFTP"));

    if (!has) {
        m_statusLabel->setText(QStringLiteral("就绪"));
        m_sizeLabel->clear();
        setWindowTitle(QStringLiteral("MySsh"));
        return;
    }
    QString status = QStringLiteral("%1 · %2").arg(tab->profile().subtitle(), tab->stateText());
    if (tab->state() == SessionTab::State::Failed && !tab->lastError().isEmpty())
        status += QStringLiteral("：%1").arg(tab->lastError());
    m_statusLabel->setText(status);
    m_statusLabel->setToolTip(status);
    m_sizeLabel->setText(QStringLiteral("%1 x %2").arg(tab->terminal()->cols()).arg(tab->terminal()->rows()));
    setWindowTitle(QStringLiteral("MySsh - %1").arg(tab->profile().name));
}

void MainWindow::openSessionManager()
{
    SessionManagerDialog dlg(m_profileStore, this);
    dlg.exec();
    onProfilesChanged();
    if (!dlg.connectProfileId().isEmpty())
        connectProfile(dlg.connectProfileId());
}

void MainWindow::openNewProfile()
{
    ProfileEditDialog dlg(this, SshProfile::createNew());
    if (dlg.exec() == QDialog::Accepted) {
        m_profileStore.upsert(dlg.profile());
        onProfilesChanged();
    }
}

void MainWindow::openSettings()
{
    SettingsDialog dlg(m_settingsStore, this);
    dlg.exec();
}

void MainWindow::onToolbarConnect()
{
    if (SessionTab *tab = activeTab()) {
        if (tab->state() != SessionTab::State::Connecting && tab->state() != SessionTab::State::Connected)
            tab->start();
        return;
    }
    openSessionManager();
}

void MainWindow::onToolbarDisconnect()
{
    if (SessionTab *tab = activeTab())
        tab->disconnectSession();
}

void MainWindow::onToggleSftp()
{
    SessionTab *tab = activeTab();
    if (!tab)
        return;
    const bool show = !tab->isSftpVisible();
    tab->setSftpVisible(show);
    if (show) {
        SftpPanel *panel = tab->sftpPanel();
        if (!panel->isConnected() && !panel->isBusy())
            panel->connectSession();
    }
    updateActiveUi();
}

void MainWindow::onCloseTab(int index)
{
    SessionTab *tab = tabAt(index);
    if (!tab)
        return;
    tab->disconnectSession();
    m_tabs->removeTab(index);
    tab->deleteLater();
    if (m_tabs->count() == 0)
        m_stack->setCurrentWidget(m_quickPage);
    updateActiveUi();
}
