#pragma once

#include <QDialog>
#include <QString>
#include <memory>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class SftpSession;

// 远端 UTF-8 纯文本编辑器（保留 BOM 和换行风格，最大 2 MB）。
class TextEditorWindow : public QDialog
{
    Q_OBJECT
public:
    TextEditorWindow(QWidget *parent, std::shared_ptr<SftpSession> sftp, const QString &remotePath,
                     const QString &text, bool bom, bool crlf);

    void reject() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onTextChanged();
    void onSave();
    void onReload();

private:
    QString encodingInfo() const;
    void setBusy(bool busy);
    void updateTitleAndState();
    bool confirmDiscard();

    std::shared_ptr<SftpSession> m_sftp;
    QString m_remotePath;
    QString m_fileName;
    QString m_originalText;
    bool m_bom = false;
    bool m_crlf = false;
    bool m_dirty = false;
    bool m_busy = false;

    QLabel *m_fileLabel = nullptr;
    QLabel *m_pathLabel = nullptr;
    QLabel *m_status = nullptr;
    QPlainTextEdit *m_editor = nullptr;
    QPushButton *m_reloadBtn = nullptr;
    QPushButton *m_saveBtn = nullptr;
    QPushButton *m_closeBtn = nullptr;
};
