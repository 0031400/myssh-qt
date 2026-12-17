#pragma once

#include "../core/Models.h"
#include "../ssh/SftpSession.h"

#include <QWidget>
#include <memory>

class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;
class TransferManager;

// 终端右侧的 SFTP 文件管理面板（独立 SSH 连接）。
class SftpPanel : public QWidget
{
    Q_OBJECT
public:
    SftpPanel(const SshProfile &profile, TransferManager *manager,
              std::function<void(const SecretRequest &, const QString &)> onRemember,
              QWidget *parent = nullptr);
    ~SftpPanel() override;

    void connectSession();
    void disconnectSession();
    bool isConnected() const { return m_sftp && m_sftp->isConnected(); }
    bool isBusy() const { return m_busy; }
    bool isReady() const { return isConnected() && !m_busy; }

signals:
    void statusChanged(const QString &text);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void setBusy(bool busy);
    void setStatus(const QString &text);
    void updateButtons();
    void refresh();
    void navigate(const QString &path);
    void populate();
    QString normalizePath(const QString &raw) const;
    QString parentPath(const QString &path) const;
    QTreeWidgetItem *selectedItem() const;
    QList<QTreeWidgetItem *> selectedItems() const;
    void uploadFiles(const QStringList &files);
    void downloadSelected();
    void editSelected();
    void createFolder();
    void renameSelected();
    void deleteSelected();
    void startDragOut();

    SshProfile m_profile;
    TransferManager *m_manager = nullptr;
    std::function<void(const SecretRequest &, const QString &)> m_onRemember;
    std::shared_ptr<SftpSession> m_sftp;
    QString m_currentPath;
    QString m_homePath;
    QList<SftpEntry> m_entries;
    bool m_busy = false;

    QLabel *m_status = nullptr;
    QPushButton *m_connectBtn = nullptr;
    QPushButton *m_uploadBtn = nullptr;
    QPushButton *m_downloadBtn = nullptr;
    QPushButton *m_editBtn = nullptr;
    QPushButton *m_newFolderBtn = nullptr;
    QPushButton *m_renameBtn = nullptr;
    QPushButton *m_deleteBtn = nullptr;
    QPushButton *m_upBtn = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QLineEdit *m_pathEdit = nullptr;
    QTreeWidget *m_list = nullptr;
    QPoint m_dragStartPos;
};
