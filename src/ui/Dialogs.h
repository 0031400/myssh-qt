#pragma once

#include "../core/Stores.h"
#include "../ssh/SshTypes.h"

#include <QDialog>
#include <functional>

class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QTableWidget;
class QVBoxLayout;
class QCheckBox;

// 主窗口指针：后台线程通过 runOnUiSync 弹出的模态对话框以它为父窗口。
extern QWidget *g_uiParent;

namespace Dialogs {

void showMessage(QWidget *parent, const QString &title, const QString &text);
void showError(QWidget *parent, const QString &title, const QString &text);
bool confirm(QWidget *parent, const QString &title, const QString &text);
bool getText(QWidget *parent, const QString &title, const QString &prompt, const QString &initial,
             QString *out, const QString &placeholder = {});
QString getSecret(QWidget *parent, const SecretRequest &request, bool *remember);
bool confirmHostKey(QWidget *parent, const HostKeyInfo &info, bool mismatch);

// 供 SSH/SFTP 层使用的回调：内部切回 UI 线程弹窗。
SecretProvider makeSecretProvider(std::function<void(const SecretRequest &, const QString &)> onRemembered = {});
HostKeyVerifier makeHostKeyVerifier();

} // namespace Dialogs

// 会话属性对话框
class ProfileEditDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ProfileEditDialog(QWidget *parent, const SshProfile &profile);
    SshProfile profile() const { return m_profile; }

private slots:
    void onSave();
    void updatePanels();

private:
    struct AuthRow {
        AuthType type;
        QCheckBox *check = nullptr;
        QPushButton *up = nullptr;
        QPushButton *down = nullptr;
        QWidget *widget = nullptr;
    };

    SshProfile m_profile;
    QLineEdit *m_name = nullptr;
    QLineEdit *m_host = nullptr;
    QLineEdit *m_port = nullptr;
    QLineEdit *m_user = nullptr;
    QLineEdit *m_keyPath = nullptr;
    QLineEdit *m_keyPassphrase = nullptr;
    QLineEdit *m_password = nullptr;
    QLabel *m_keyboardHint = nullptr;
    QWidget *m_keyPanel = nullptr;
    QLabel *m_error = nullptr;
    QVBoxLayout *m_authLayout = nullptr;
    QList<AuthRow> m_authRows;

    void addAuthRow(AuthType type);
    void moveRow(int index, int offset);
};

// 会话管理器
class SessionManagerDialog : public QDialog
{
    Q_OBJECT
public:
    SessionManagerDialog(ProfileStore &store, QWidget *parent);

    // 点击“连接”或在某行双击时为该会话 id，否则为空
    QString connectProfileId() const { return m_connectId; }

private slots:
    void refresh();
    void onNew();
    void onEdit();
    void onDelete();
    void onMoveUp();
    void onMoveDown();
    void onConnect();

private:
    QString selectedId() const;
    void selectId(const QString &id);

    ProfileStore &m_store;
    QTableWidget *m_table = nullptr;
    QPushButton *m_editBtn = nullptr;
    QPushButton *m_deleteBtn = nullptr;
    QPushButton *m_upBtn = nullptr;
    QPushButton *m_downBtn = nullptr;
    QPushButton *m_connectBtn = nullptr;
    QString m_connectId;
};

// 设置
class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    SettingsDialog(SettingsStore &settings, QWidget *parent);

private:
    SettingsStore &m_settings;
};
