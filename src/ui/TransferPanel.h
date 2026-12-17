#pragma once

#include "../core/Models.h"

#include <QHash>
#include <QWidget>

class TransferManager;
class QLabel;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

// 主窗口底部的可折叠传输任务面板。
// 任务行按 id 复用，只在进度变化时更新文字和进度条，避免刷新时销毁按钮导致点击丢失。
class TransferPanel : public QWidget
{
    Q_OBJECT
public:
    explicit TransferPanel(TransferManager *manager, QWidget *parent = nullptr);

private slots:
    void refresh();

private:
    struct Row {
        QString id;
        QWidget *widget = nullptr;
        QLabel *name = nullptr;
        QLabel *detail = nullptr;
        QProgressBar *bar = nullptr;
        QPushButton *primary = nullptr;
        QPushButton *cancel = nullptr;
    };

    void setExpanded(bool expanded);
    Row *createRow(const QString &id, const QString &fileName);
    void updateRow(Row *row, const TransferTask &t);

    TransferManager *m_manager;
    QPushButton *m_header = nullptr;
    QLabel *m_summary = nullptr;
    QLabel *m_toggleText = nullptr;
    QLabel *m_emptyLabel = nullptr;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_listHost = nullptr;
    QVBoxLayout *m_listLayout = nullptr;
    QHash<QString, Row *> m_rows;
    bool m_expanded = false;
    bool m_autoExpanded = false;
};
