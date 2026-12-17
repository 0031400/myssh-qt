#pragma once

#include "../core/Stores.h"

#include <QMainWindow>

class QGridLayout;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTabWidget;
class QWidget;
class SessionTab;
class TransferManager;
class TransferPanel;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildUi();
    QWidget *buildToolbar();
    QWidget *buildQuickStartPage();
    QWidget *buildStatusRow();
    void refreshQuickStart();
    void onProfilesChanged();
    void connectProfile(const QString &profileId);
    void connectProfile(const SshProfile &profile);
    void openSessionManager();
    void openNewProfile();
    void openSettings();
    void onToolbarConnect();
    void onToolbarDisconnect();
    void onToggleSftp();
    void onCloseTab(int index);
    void updateTabAppearance(SessionTab *tab);
    void updateActiveUi();
    SessionTab *activeTab() const;
    SessionTab *tabAt(int index) const;

    ProfileStore m_profileStore;
    SettingsStore m_settingsStore;
    TransferStore m_transferStore;
    TransferManager *m_transfer = nullptr;

    QStackedWidget *m_stack = nullptr;
    QTabWidget *m_tabs = nullptr;
    QWidget *m_quickPage = nullptr;
    QHBoxLayout *m_cardsSlot = nullptr;
    QLabel *m_emptyHint = nullptr;
    TransferPanel *m_transferPanel = nullptr;

    QPushButton *m_sessionMgrBtn = nullptr;
    QPushButton *m_newSessionBtn = nullptr;
    QPushButton *m_connectBtn = nullptr;
    QPushButton *m_disconnectBtn = nullptr;
    QPushButton *m_sftpBtn = nullptr;
    QPushButton *m_settingsBtn = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_sizeLabel = nullptr;
};
