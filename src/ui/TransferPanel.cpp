#include "TransferPanel.h"
#include "TransferManager.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QVBoxLayout>

namespace {

QString formatBytes(long long bytes)
{
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024LL * 1024)
        return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    if (bytes < 1024LL * 1024 * 1024)
        return QStringLiteral("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
    return QStringLiteral("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

} // namespace

TransferPanel::TransferPanel(TransferManager *manager, QWidget *parent)
    : QWidget(parent)
    , m_manager(manager)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_header = new QPushButton(this);
    m_header->setObjectName(QStringLiteral("transferHeader"));
    m_header->setCursor(Qt::PointingHandCursor);
    m_header->setStyleSheet(QStringLiteral(
        "QPushButton { text-align: left; border: none; border-top: 1px solid palette(mid); border-radius: 0; padding: 0; background: transparent; }"
        "QPushButton:hover { background: palette(alternate-base); }"));
    auto *headerLayout = new QHBoxLayout(m_header);
    headerLayout->setContentsMargins(12, 5, 12, 5);
    headerLayout->setSpacing(10);
    auto *title = new QLabel(QStringLiteral("传输任务"), m_header);
    QFont tf = title->font();
    tf.setBold(true);
    title->setFont(tf);
    m_summary = new QLabel(m_header);
    m_summary->setStyleSheet(QStringLiteral("color: gray;"));
    m_toggleText = new QLabel(m_header);
    m_toggleText->setStyleSheet(QStringLiteral("color: gray;"));
    headerLayout->addWidget(title);
    headerLayout->addWidget(m_summary, 1);
    headerLayout->addWidget(m_toggleText);
    root->addWidget(m_header);

    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setMaximumHeight(190);
    m_listHost = new QWidget(m_scroll);
    m_listLayout = new QVBoxLayout(m_listHost);
    m_listLayout->setContentsMargins(0, 2, 0, 4);
    m_listLayout->setSpacing(0);
    m_listLayout->setAlignment(Qt::AlignTop);
    m_scroll->setWidget(m_listHost);
    root->addWidget(m_scroll);

    connect(m_header, &QPushButton::clicked, this, [this] { setExpanded(!m_expanded); });
    connect(m_manager, &TransferManager::tasksChanged, this, &TransferPanel::refresh);

    setExpanded(false);
    refresh();
}

void TransferPanel::setExpanded(bool expanded)
{
    m_expanded = expanded;
    m_scroll->setVisible(expanded);
    m_toggleText->setText(expanded ? QStringLiteral("收起 ▾") : QStringLiteral("展开 ▸"));
}

TransferPanel::Row *TransferPanel::createRow(const QString &id, const QString &fileName)
{
    auto *row = new Row;
    row->id = id;
    row->widget = new QWidget(m_listHost);
    auto *h = new QHBoxLayout(row->widget);
    h->setContentsMargins(12, 5, 12, 5);
    h->setSpacing(8);

    auto *glyph = new QLabel(QStringLiteral("↑"), row->widget);
    glyph->setObjectName(QStringLiteral("directionGlyph"));
    glyph->setAlignment(Qt::AlignCenter);
    glyph->setFixedWidth(16);
    QFont gf = glyph->font();
    gf.setPointSizeF(gf.pointSizeF() + 2);
    gf.setBold(true);
    glyph->setFont(gf);
    h->addWidget(glyph);

    auto *mid = new QVBoxLayout;
    mid->setSpacing(2);
    row->name = new QLabel(fileName, row->widget);
    mid->addWidget(row->name);
    row->detail = new QLabel(row->widget);
    row->detail->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
    row->detail->setTextInteractionFlags(Qt::TextSelectableByMouse);
    mid->addWidget(row->detail);
    row->bar = new QProgressBar(row->widget);
    row->bar->setRange(0, 100);
    row->bar->setTextVisible(false);
    row->bar->setFixedHeight(5);
    mid->addWidget(row->bar);
    h->addLayout(mid, 1);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(4);
    row->primary = new QPushButton(row->widget);
    row->primary->setObjectName(QStringLiteral("transferPrimaryButton"));
    row->primary->setStyleSheet(QStringLiteral("padding: 2px 10px;"));
    row->cancel = new QPushButton(QStringLiteral("取消"), row->widget);
    row->cancel->setObjectName(QStringLiteral("transferCancelButton"));
    row->cancel->setStyleSheet(QStringLiteral("padding: 2px 10px;"));
    buttons->addWidget(row->primary);
    buttons->addWidget(row->cancel);
    h->addLayout(buttons);

    connect(row->primary, &QPushButton::clicked, this, [this, id] {
        TransferStatus status = TransferStatus::Pending;
        for (const TransferTask &t : m_manager->tasks()) {
            if (t.id == id) { status = t.status; break; }
        }
        if (status == TransferStatus::Paused || status == TransferStatus::Failed)
            m_manager->resume(id);
        else
            m_manager->pause(id);
    });
    connect(row->cancel, &QPushButton::clicked, this, [this, id] { m_manager->cancel(id); });

    m_listLayout->addWidget(row->widget);
    return row;
}

void TransferPanel::updateRow(Row *row, const TransferTask &t)
{
    auto *glyph = row->widget->findChild<QLabel *>(QStringLiteral("directionGlyph"));
    if (glyph) {
        const bool up = t.direction == TransferDirection::Upload;
        glyph->setText(up ? QStringLiteral("↑") : QStringLiteral("↓"));
        glyph->setStyleSheet(up ? QStringLiteral("color: #3b82f6;") : QStringLiteral("color: #22c55e;"));
    }
    row->name->setText(t.fileName());

    const int percent = t.totalBytes > 0
        ? static_cast<int>(qBound(0LL, t.bytesTransferred * 100 / t.totalBytes, 100LL)) : 0;
    QString statusText;
    switch (t.status) {
    case TransferStatus::Pending: statusText = QStringLiteral("等待中"); break;
    case TransferStatus::Running:
        statusText = QStringLiteral("%1 %2%  (%3 / %4)")
                         .arg(t.direction == TransferDirection::Upload ? QStringLiteral("上传中") : QStringLiteral("下载中"))
                         .arg(percent)
                         .arg(formatBytes(t.bytesTransferred), formatBytes(t.totalBytes));
        break;
    case TransferStatus::Paused: statusText = QStringLiteral("已暂停 %1%").arg(percent); break;
    case TransferStatus::Completed: statusText = QStringLiteral("已完成"); break;
    case TransferStatus::Failed: statusText = QStringLiteral("失败：%1").arg(t.error); break;
    case TransferStatus::Cancelled: statusText = QStringLiteral("已取消"); break;
    }
    const QString arrow = t.direction == TransferDirection::Upload
        ? QStringLiteral("%1 → %2").arg(t.localPath, t.remotePath)
        : QStringLiteral("%1 → %2").arg(t.remotePath, t.localPath);
    row->detail->setText(QStringLiteral("%1 · %2 · %3")
                             .arg(t.profileName.isEmpty() ? QStringLiteral("-") : t.profileName, statusText, arrow));

    row->bar->setVisible(t.status != TransferStatus::Cancelled);
    row->bar->setValue(t.status == TransferStatus::Completed ? 100 : percent);

    const bool active = t.status == TransferStatus::Pending || t.status == TransferStatus::Running;
    const bool resumable = t.status == TransferStatus::Paused || t.status == TransferStatus::Failed;
    row->primary->setVisible(active || resumable);
    if (active) {
        row->primary->setText(QStringLiteral("暂停"));
        row->primary->setEnabled(true);
    } else if (resumable) {
        row->primary->setText(t.status == TransferStatus::Failed ? QStringLiteral("重试") : QStringLiteral("继续"));
        row->primary->setEnabled(true);
    }
    const bool cancellable = t.status != TransferStatus::Completed && t.status != TransferStatus::Cancelled;
    row->cancel->setVisible(cancellable);
}

void TransferPanel::refresh()
{
    const QList<TransferTask> tasks = m_manager->tasks();

    // 首次出现任务时自动展开
    if (!tasks.isEmpty() && !m_autoExpanded) {
        m_autoExpanded = true;
        setExpanded(true);
    }

    int running = 0, pending = 0, paused = 0, failed = 0;
    QSet<QString> present;
    for (const TransferTask &t : tasks) {
        present.insert(t.id);
        switch (t.status) {
        case TransferStatus::Running: ++running; break;
        case TransferStatus::Pending: ++pending; break;
        case TransferStatus::Paused: ++paused; break;
        case TransferStatus::Failed: ++failed; break;
        default: break;
        }
    }
    QStringList parts;
    if (running) parts << QStringLiteral("%1 个进行中").arg(running);
    if (pending) parts << QStringLiteral("%1 个等待中").arg(pending);
    if (paused) parts << QStringLiteral("%1 个已暂停").arg(paused);
    if (failed) parts << QStringLiteral("%1 个失败").arg(failed);
    m_summary->setText(parts.isEmpty() ? QStringLiteral("暂无任务") : parts.join(QStringLiteral(" · ")));

    // 移除已经不存在的任务行
    for (auto it = m_rows.begin(); it != m_rows.end();) {
        if (!present.contains(it.key())) {
            Row *row = it.value();
            delete row->widget;
            delete row;
            it = m_rows.erase(it);
        } else {
            ++it;
        }
    }

    // 空状态提示
    if (tasks.isEmpty()) {
        if (!m_emptyLabel) {
            m_emptyLabel = new QLabel(QStringLiteral("暂无传输任务"), m_listHost);
            m_emptyLabel->setStyleSheet(QStringLiteral("color: gray; padding: 6px 12px;"));
            m_listLayout->addWidget(m_emptyLabel);
        }
        m_emptyLabel->show();
        return;
    }
    if (m_emptyLabel)
        m_emptyLabel->hide();

    for (const TransferTask &t : tasks) {
        Row *row = m_rows.value(t.id);
        if (!row) {
            row = createRow(t.id, t.fileName());
            m_rows.insert(t.id, row);
        }
        updateRow(row, t);
    }
}
