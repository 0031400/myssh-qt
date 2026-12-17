#include "TextEditorWindow.h"
#include "Dialogs.h"
#include "../core/RemoteTextFile.h"
#include "../ssh/SftpSession.h"

#include <QCloseEvent>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <thread>

TextEditorWindow::TextEditorWindow(QWidget *parent, std::shared_ptr<SftpSession> sftp, const QString &remotePath,
                                   const QString &text, bool bom, bool crlf)
    : QDialog(parent)
    , m_sftp(std::move(sftp))
    , m_remotePath(remotePath)
    , m_bom(bom)
    , m_crlf(crlf)
{
    const int slash = remotePath.lastIndexOf(QLatin1Char('/'));
    m_fileName = slash >= 0 ? remotePath.mid(slash + 1) : remotePath;
    m_originalText = text;

    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    resize(860, 620);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 8);
    root->setSpacing(8);

    auto *header = new QHBoxLayout;
    header->setSpacing(8);
    m_fileLabel = new QLabel(m_fileName, this);
    QFont f = m_fileLabel->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() + 1);
    m_fileLabel->setFont(f);
    m_pathLabel = new QLabel(m_remotePath, this);
    m_pathLabel->setStyleSheet(QStringLiteral("color: gray;"));
    m_pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_reloadBtn = new QPushButton(QStringLiteral("重新加载"), this);
    m_saveBtn = new QPushButton(QStringLiteral("保存"), this);
    m_closeBtn = new QPushButton(QStringLiteral("关闭"), this);
    header->addWidget(m_fileLabel);
    header->addWidget(m_pathLabel, 1);
    header->addWidget(m_reloadBtn);
    header->addWidget(m_saveBtn);
    header->addWidget(m_closeBtn);
    root->addLayout(header);

    m_editor = new QPlainTextEdit(this);
    m_editor->setPlainText(text);
    m_editor->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_editor->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_editor->setTabStopDistance(QFontMetricsF(m_editor->font()).horizontalAdvance(QLatin1Char(' ')) * 4);
    root->addWidget(m_editor, 1);

    m_status = new QLabel(this);
    m_status->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
    root->addWidget(m_status);

    connect(m_editor, &QPlainTextEdit::textChanged, this, &TextEditorWindow::onTextChanged);
    connect(m_reloadBtn, &QPushButton::clicked, this, &TextEditorWindow::onReload);
    connect(m_saveBtn, &QPushButton::clicked, this, &TextEditorWindow::onSave);
    connect(m_closeBtn, &QPushButton::clicked, this, [this] { reject(); });

    updateTitleAndState();
    m_editor->setFocus();
}

QString TextEditorWindow::encodingInfo() const
{
    return QStringLiteral("UTF-8") + (m_bom ? QStringLiteral(" · 带 BOM") : QString())
        + (m_crlf ? QStringLiteral(" · CRLF") : QStringLiteral(" · LF"));
}

void TextEditorWindow::updateTitleAndState()
{
    setWindowTitle((m_dirty ? QStringLiteral("*") : QString()) + QStringLiteral("编辑 - ") + m_fileName);
    m_saveBtn->setEnabled(m_dirty && !m_busy);
    m_reloadBtn->setEnabled(!m_busy);
    m_closeBtn->setEnabled(!m_busy);
    m_editor->setReadOnly(m_busy);
    if (!m_busy)
        m_status->setText(m_dirty ? QStringLiteral("有未保存修改") : encodingInfo());
}

void TextEditorWindow::setBusy(bool busy)
{
    m_busy = busy;
    updateTitleAndState();
}

void TextEditorWindow::onTextChanged()
{
    m_dirty = (m_editor->toPlainText() != m_originalText);
    updateTitleAndState();
}

bool TextEditorWindow::confirmDiscard()
{
    if (!m_dirty)
        return true;
    return Dialogs::confirm(this, QStringLiteral("未保存的修改"), QStringLiteral("有未保存的修改，确定放弃吗？"));
}

void TextEditorWindow::onSave()
{
    if (m_busy || !m_dirty)
        return;
    const QString current = m_editor->toPlainText();
    const QByteArray bytes = RemoteTextFile::encode(current, m_bom, m_crlf);
    setBusy(true);
    m_status->setText(QStringLiteral("保存中..."));
    auto sftp = m_sftp;
    const QString path = m_remotePath;
    std::thread([this, sftp, path, bytes, current] {
        QString error;
        bool ok = sftp && sftp->writeAllBytes(path, bytes, &error);
        QMetaObject::invokeMethod(this, [this, ok, error, current] {
            if (ok) {
                m_originalText = current;
                m_dirty = (m_editor->toPlainText() != m_originalText);
                setBusy(false);
                if (!m_dirty)
                    m_status->setText(QStringLiteral("已保存"));
            } else {
                setBusy(false);
                m_status->setText(QStringLiteral("保存失败：%1").arg(error));
            }
        }, Qt::QueuedConnection);
    }).detach();
}

void TextEditorWindow::onReload()
{
    if (m_busy)
        return;
    if (!confirmDiscard())
        return;
    setBusy(true);
    m_status->setText(QStringLiteral("读取中..."));
    auto sftp = m_sftp;
    const QString path = m_remotePath;
    std::thread([this, sftp, path] {
        QByteArray bytes;
        QString error;
        bool ok = sftp && sftp->readAllBytes(path, RemoteTextFile::MaxBytes, &bytes, &error);
        QMetaObject::invokeMethod(this, [this, ok, bytes, error] {
            if (!ok) {
                setBusy(false);
                m_status->setText(QStringLiteral("读取失败：%1").arg(error));
                return;
            }
            QString text;
            bool bom = false, crlf = false;
            QString decodeError;
            if (!RemoteTextFile::tryDecode(bytes, &text, &bom, &crlf, &decodeError)) {
                setBusy(false);
                m_status->setText(decodeError.isEmpty() ? QStringLiteral("无法读取文件") : decodeError);
                return;
            }
            m_bom = bom;
            m_crlf = crlf;
            m_originalText = text;
            {
                const QSignalBlocker blocker(m_editor);
                m_editor->setPlainText(text);
            }
            m_dirty = false;
            setBusy(false);
            m_status->setText(QStringLiteral("已重新加载"));
        }, Qt::QueuedConnection);
    }).detach();
}

void TextEditorWindow::reject()
{
    if (m_busy)
        return;
    if (!confirmDiscard())
        return;
    QDialog::reject();
}

void TextEditorWindow::closeEvent(QCloseEvent *event)
{
    event->ignore();
    reject();
}
