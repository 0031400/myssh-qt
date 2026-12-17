#include "SftpPanel.h"
#include "Dialogs.h"
#include "TextEditorWindow.h"
#include "TransferManager.h"
#include "../core/RemoteTextFile.h"

#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QStyle>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <thread>

namespace {

QString formatSize(long long bytes)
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

SftpPanel::SftpPanel(const SshProfile &profile, TransferManager *manager,
                     std::function<void(const SecretRequest &, const QString &)> onRemember, QWidget *parent)
    : QWidget(parent)
    , m_profile(profile)
    , m_manager(manager)
    , m_onRemember(std::move(onRemember))
{
    setObjectName(QStringLiteral("sftpPanel"));
    setAcceptDrops(true);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 8, 8);
    root->setSpacing(6);

    // 标题行
    auto *header = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("SFTP"), this);
    QFont tf = title->font();
    tf.setBold(true);
    title->setFont(tf);
    m_status = new QLabel(QStringLiteral("未连接"), this);
    m_status->setObjectName(QStringLiteral("sftpStatus"));
    m_status->setStyleSheet(QStringLiteral("color: gray;"));
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_connectBtn = new QPushButton(QStringLiteral("连接"), this);
    m_connectBtn->setObjectName(QStringLiteral("sftpConnectButton"));
    header->addWidget(title);
    header->addWidget(m_status, 1);
    header->addWidget(m_connectBtn);
    root->addLayout(header);

    // 操作按钮
    auto *ops = new QHBoxLayout;
    ops->setSpacing(4);
    m_uploadBtn = new QPushButton(QStringLiteral("上传"), this);
    m_uploadBtn->setObjectName(QStringLiteral("uploadButton"));
    m_downloadBtn = new QPushButton(QStringLiteral("下载"), this);
    m_downloadBtn->setObjectName(QStringLiteral("downloadButton"));
    m_editBtn = new QPushButton(QStringLiteral("编辑"), this);
    m_editBtn->setObjectName(QStringLiteral("editButton"));
    m_newFolderBtn = new QPushButton(QStringLiteral("新建文件夹"), this);
    m_newFolderBtn->setObjectName(QStringLiteral("newFolderButton"));
    m_renameBtn = new QPushButton(QStringLiteral("重命名"), this);
    m_renameBtn->setObjectName(QStringLiteral("renameButton"));
    m_deleteBtn = new QPushButton(QStringLiteral("删除"), this);
    m_deleteBtn->setObjectName(QStringLiteral("deleteButton"));
    for (QPushButton *b : { m_uploadBtn, m_downloadBtn, m_editBtn, m_newFolderBtn, m_renameBtn, m_deleteBtn }) {
        b->setStyleSheet(QStringLiteral("padding: 3px 8px;"));
        ops->addWidget(b);
    }
    ops->addStretch(1);
    root->addLayout(ops);

    // 路径行
    auto *pathRow = new QHBoxLayout;
    pathRow->setSpacing(6);
    m_upBtn = new QPushButton(QStringLiteral("↑"), this);
    m_upBtn->setObjectName(QStringLiteral("upButton"));
    m_upBtn->setFixedSize(28, 24);
    m_upBtn->setStyleSheet(QStringLiteral("padding: 0;"));
    m_pathEdit = new QLineEdit(this);
    m_pathEdit->setObjectName(QStringLiteral("pathEdit"));
    m_pathEdit->setPlaceholderText(QStringLiteral("远端路径"));
    m_refreshBtn = new QPushButton(QStringLiteral("刷新"), this);
    m_refreshBtn->setObjectName(QStringLiteral("refreshButton"));
    pathRow->addWidget(m_upBtn);
    pathRow->addWidget(m_pathEdit, 1);
    pathRow->addWidget(m_refreshBtn);
    root->addLayout(pathRow);

    // 文件列表
    m_list = new QTreeWidget(this);
    m_list->setObjectName(QStringLiteral("fileList"));
    m_list->setColumnCount(2);
    m_list->setHeaderLabels({ QStringLiteral("名称"), QStringLiteral("大小") });
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setAlternatingRowColors(true);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_list->header()->setStretchLastSection(false);
    m_list->setAcceptDrops(false);
    m_list->viewport()->installEventFilter(this);
    root->addWidget(m_list, 1);

    auto *hint = new QLabel(QStringLiteral("双击进入/编辑 · 拖入上传 · 拖出下载"), this);
    hint->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
    root->addWidget(hint);

    connect(m_connectBtn, &QPushButton::clicked, this, [this] {
        if (isConnected())
            disconnectSession();
        else
            connectSession();
    });
    connect(m_uploadBtn, &QPushButton::clicked, this, [this] {
        if (!isReady()) return;
        const QStringList files = QFileDialog::getOpenFileNames(this, QStringLiteral("选择要上传的文件"), QString(), QStringLiteral("所有文件 (*.*)"));
        if (!files.isEmpty())
            uploadFiles(files);
    });
    connect(m_downloadBtn, &QPushButton::clicked, this, &SftpPanel::downloadSelected);
    connect(m_editBtn, &QPushButton::clicked, this, &SftpPanel::editSelected);
    connect(m_newFolderBtn, &QPushButton::clicked, this, &SftpPanel::createFolder);
    connect(m_renameBtn, &QPushButton::clicked, this, &SftpPanel::renameSelected);
    connect(m_deleteBtn, &QPushButton::clicked, this, &SftpPanel::deleteSelected);
    connect(m_upBtn, &QPushButton::clicked, this, [this] {
        if (!isReady()) return;
        navigate(parentPath(m_currentPath));
    });
    connect(m_refreshBtn, &QPushButton::clicked, this, [this] {
        if (isReady()) refresh();
    });
    connect(m_pathEdit, &QLineEdit::returnPressed, this, [this] {
        if (isReady()) navigate(m_pathEdit->text());
    });
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &SftpPanel::updateButtons);
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int) {
        if (!item || !isReady())
            return;
        if (item->data(0, Qt::UserRole + 1).toBool())
            navigate(item->data(0, Qt::UserRole).toString());
        else
            editSelected();
    });

    updateButtons();
}

SftpPanel::~SftpPanel()
{
    if (m_sftp) {
        m_sftp->disconnect();
        m_sftp.reset();
    }
}

void SftpPanel::setStatus(const QString &text)
{
    m_status->setText(text);
    m_status->setToolTip(text);
    emit statusChanged(text);
}

void SftpPanel::setBusy(bool busy)
{
    m_busy = busy;
    updateButtons();
}

void SftpPanel::updateButtons()
{
    const bool connected = isConnected();
    const bool ready = isReady();
    m_connectBtn->setText(connected ? QStringLiteral("断开") : (m_busy ? QStringLiteral("连接中…") : QStringLiteral("连接")));
    m_connectBtn->setEnabled(!m_busy);

    QTreeWidgetItem *item = selectedItem();
    const bool hasSel = item != nullptr;
    const bool selIsFile = hasSel && !item->data(0, Qt::UserRole + 1).toBool();

    m_uploadBtn->setEnabled(ready);
    m_newFolderBtn->setEnabled(ready);
    m_downloadBtn->setEnabled(ready && selIsFile);
    m_editBtn->setEnabled(ready && selIsFile);
    m_renameBtn->setEnabled(ready && hasSel);
    m_deleteBtn->setEnabled(ready && hasSel);
    m_upBtn->setEnabled(ready);
    m_refreshBtn->setEnabled(ready);
    m_pathEdit->setEnabled(ready);
    m_list->setEnabled(ready);
}

QTreeWidgetItem *SftpPanel::selectedItem() const
{
    const auto items = m_list->selectedItems();
    return items.isEmpty() ? nullptr : items.first();
}

QList<QTreeWidgetItem *> SftpPanel::selectedItems() const
{
    return m_list->selectedItems();
}

void SftpPanel::connectSession()
{
    if (m_busy || isConnected())
        return;
    setBusy(true);
    setStatus(QStringLiteral("连接中…"));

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

    auto session = std::make_shared<SftpSession>();
    std::thread([this, session, opts] {
        QString error;
        const bool ok = session->connect(opts, &error);
        QString home;
        if (ok)
            home = session->homeDirectory();
        QMetaObject::invokeMethod(this, [this, session, ok, error, home] {
            if (!ok) {
                setBusy(false);
                setStatus(error.isEmpty() ? QStringLiteral("连接失败") : error);
                return;
            }
            m_sftp = session;
            m_homePath = home;
            m_currentPath = home;
            setBusy(false);
            setStatus(QStringLiteral("已连接"));
            updateButtons();
            refresh();
        }, Qt::QueuedConnection);
    }).detach();
}

void SftpPanel::disconnectSession()
{
    if (m_busy)
        return;
    if (m_sftp) {
        m_sftp->disconnect();
        m_sftp.reset();
    }
    m_entries.clear();
    m_list->clear();
    m_currentPath.clear();
    m_homePath.clear();
    m_pathEdit->clear();
    setStatus(QStringLiteral("未连接"));
    updateButtons();
}

QString SftpPanel::normalizePath(const QString &raw) const
{
    QString p = raw.trimmed();
    if (p.isEmpty())
        return m_currentPath;
    if (p == QLatin1String("~"))
        p = m_homePath;
    else if (p.startsWith(QLatin1String("~/")))
        p = m_homePath + p.mid(1);
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (!p.startsWith(QLatin1Char('/')))
        p = SftpSession::joinPath(m_currentPath, p);
    while (p.contains(QLatin1String("//")))
        p.replace(QLatin1String("//"), QLatin1String("/"));
    while (p.size() > 1 && p.endsWith(QLatin1Char('/')))
        p.chop(1);
    return p.isEmpty() ? QStringLiteral("/") : p;
}

QString SftpPanel::parentPath(const QString &path) const
{
    if (path.isEmpty() || path == QLatin1String("/"))
        return QStringLiteral("/");
    const int idx = path.lastIndexOf(QLatin1Char('/'), path.size() - 2);
    if (idx <= 0)
        return QStringLiteral("/");
    return path.left(idx);
}

void SftpPanel::navigate(const QString &path)
{
    const QString target = normalizePath(path);
    if (target == m_currentPath && !m_entries.isEmpty()) {
        m_pathEdit->setText(target);
        return;
    }
    m_currentPath = target;
    refresh();
}

void SftpPanel::refresh()
{
    if (!m_sftp || !m_sftp->isConnected() || m_busy)
        return;
    auto sftp = m_sftp;
    const QString path = m_currentPath;
    setBusy(true);
    setStatus(QStringLiteral("读取中…"));
    std::thread([this, sftp, path] {
        QString error;
        const QList<SftpEntry> entries = sftp->listDirectory(path, &error);
        QMetaObject::invokeMethod(this, [this, entries, error, path] {
            setBusy(false);
            if (!error.isEmpty()) {
                setStatus(error);
                return;
            }
            m_entries = entries;
            std::sort(m_entries.begin(), m_entries.end(), [](const SftpEntry &a, const SftpEntry &b) {
                if (a.isDirectory != b.isDirectory)
                    return a.isDirectory;
                return QString::localeAwareCompare(a.name, b.name) < 0;
            });
            m_pathEdit->setText(path);
            populate();
            setStatus(QStringLiteral("已连接 · %1 项").arg(m_entries.size()));
            updateButtons();
        }, Qt::QueuedConnection);
    }).detach();
}

void SftpPanel::populate()
{
    m_list->clear();
    for (const SftpEntry &e : m_entries) {
        auto *item = new QTreeWidgetItem(m_list);
        item->setText(0, e.name);
        item->setIcon(0, style()->standardIcon(e.isDirectory ? QStyle::SP_DirIcon : QStyle::SP_FileIcon));
        item->setText(1, e.isDirectory ? QString() : formatSize(e.size));
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        item->setData(0, Qt::UserRole, e.fullPath);
        item->setData(0, Qt::UserRole + 1, e.isDirectory);
        item->setData(0, Qt::UserRole + 2, e.size);
        if (e.isDirectory) {
            QFont f = item->font(0);
            f.setBold(true);
            item->setFont(0, f);
        }
    }
}

void SftpPanel::uploadFiles(const QStringList &files)
{
    if (!isReady() || files.isEmpty())
        return;
    int count = 0;
    for (const QString &file : files) {
        const QFileInfo fi(file);
        if (!fi.exists() || !fi.isFile())
            continue;
        const QString remote = SftpSession::joinPath(m_currentPath, fi.fileName());
        m_manager->enqueueUpload(m_profile, fi.absoluteFilePath(), remote, fi.size());
        ++count;
    }
    if (count > 0)
        setStatus(QStringLiteral("已加入上传队列 · %1 个文件").arg(count));
}

void SftpPanel::downloadSelected()
{
    if (!isReady())
        return;
    QList<QTreeWidgetItem *> files;
    for (QTreeWidgetItem *item : selectedItems())
        if (item && !item->data(0, Qt::UserRole + 1).toBool())
            files << item;
    if (files.isEmpty())
        return;
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("选择保存位置"));
    if (dir.isEmpty())
        return;
    for (QTreeWidgetItem *item : files) {
        const QString remote = item->data(0, Qt::UserRole).toString();
        const QString local = QDir(dir).filePath(item->text(0));
        m_manager->enqueueDownload(m_profile, remote, QDir::toNativeSeparators(local),
                                   item->data(0, Qt::UserRole + 2).toLongLong());
    }
    setStatus(QStringLiteral("已加入下载队列 · %1 个文件").arg(files.size()));
}

void SftpPanel::editSelected()
{
    if (!isReady())
        return;
    QTreeWidgetItem *item = selectedItem();
    if (!item || item->data(0, Qt::UserRole + 1).toBool())
        return;
    auto sftp = m_sftp;
    const QString path = item->data(0, Qt::UserRole).toString();
    setBusy(true);
    setStatus(QStringLiteral("读取中…"));
    std::thread([this, sftp, path] {
        QByteArray bytes;
        QString error;
        const bool ok = sftp->readAllBytes(path, RemoteTextFile::MaxBytes, &bytes, &error);
        QMetaObject::invokeMethod(this, [this, sftp, path, ok, bytes, error] {
            setBusy(false);
            setStatus(QStringLiteral("已连接"));
            if (!ok) {
                Dialogs::showError(this, QStringLiteral("无法编辑"), error);
                return;
            }
            QString text;
            bool bom = false, crlf = false;
            QString decodeError;
            if (!RemoteTextFile::tryDecode(bytes, &text, &bom, &crlf, &decodeError)) {
                Dialogs::showError(this, QStringLiteral("无法编辑"), decodeError);
                return;
            }
            auto *editor = new TextEditorWindow(this, sftp, path, text, bom, crlf);
            editor->setAttribute(Qt::WA_DeleteOnClose);
            editor->show();
        }, Qt::QueuedConnection);
    }).detach();
}

void SftpPanel::createFolder()
{
    if (!isReady())
        return;
    QString name;
    if (!Dialogs::getText(this, QStringLiteral("新建文件夹"), QStringLiteral("文件夹名称："), QString(), &name, QStringLiteral("例如：logs")))
        return;
    auto sftp = m_sftp;
    const QString target = SftpSession::joinPath(m_currentPath, name);
    setBusy(true);
    setStatus(QStringLiteral("创建中…"));
    std::thread([this, sftp, target] {
        QString error;
        const bool ok = sftp->createDirectory(target, &error);
        QMetaObject::invokeMethod(this, [this, ok, error] {
            setBusy(false);
            if (!ok) {
                setStatus(QStringLiteral("新建文件夹失败"));
                Dialogs::showError(this, QStringLiteral("新建文件夹失败"), error);
                return;
            }
            refresh();
        }, Qt::QueuedConnection);
    }).detach();
}

void SftpPanel::renameSelected()
{
    if (!isReady())
        return;
    QTreeWidgetItem *item = selectedItem();
    if (!item)
        return;
    const QString oldFull = item->data(0, Qt::UserRole).toString();
    const QString oldName = item->text(0);
    QString newName;
    if (!Dialogs::getText(this, QStringLiteral("重命名"), QStringLiteral("新名称："), oldName, &newName))
        return;
    if (newName == oldName)
        return;
    auto sftp = m_sftp;
    const QString newFull = SftpSession::joinPath(m_currentPath, newName);
    setBusy(true);
    setStatus(QStringLiteral("重命名中…"));
    std::thread([this, sftp, oldFull, newFull] {
        QString error;
        const bool ok = sftp->renamePath(oldFull, newFull, &error);
        QMetaObject::invokeMethod(this, [this, ok, error] {
            setBusy(false);
            if (!ok) {
                setStatus(QStringLiteral("重命名失败"));
                Dialogs::showError(this, QStringLiteral("重命名失败"), error);
                return;
            }
            refresh();
        }, Qt::QueuedConnection);
    }).detach();
}

void SftpPanel::deleteSelected()
{
    if (!isReady())
        return;
    const QList<QTreeWidgetItem *> items = selectedItems();
    if (items.isEmpty())
        return;
    QString text;
    if (items.size() == 1) {
        const bool isDir = items.first()->data(0, Qt::UserRole + 1).toBool();
        text = QStringLiteral("确定删除“%1”吗？%2")
                   .arg(items.first()->text(0),
                        isDir ? QStringLiteral("目录及其中的全部内容都会被删除。") : QString());
    } else {
        text = QStringLiteral("确定删除选中的 %1 项吗？目录会连同其中全部内容一起删除。").arg(items.size());
    }
    if (!Dialogs::confirm(this, QStringLiteral("删除"), text))
        return;

    struct Target { QString path; bool isDir; };
    QList<Target> targets;
    for (QTreeWidgetItem *item : items)
        targets << Target{ item->data(0, Qt::UserRole).toString(), item->data(0, Qt::UserRole + 1).toBool() };

    auto sftp = m_sftp;
    setBusy(true);
    setStatus(QStringLiteral("删除中…"));
    std::thread([this, sftp, targets] {
        QString firstError;
        for (const Target &t : targets) {
            QString error;
            if (!sftp->removePath(t.path, t.isDir, &error)) {
                firstError = error;
                break;
            }
        }
        QMetaObject::invokeMethod(this, [this, firstError] {
            setBusy(false);
            if (!firstError.isEmpty()) {
                setStatus(QStringLiteral("删除失败"));
                Dialogs::showError(this, QStringLiteral("删除失败"), firstError);
                return;
            }
            refresh();
        }, Qt::QueuedConnection);
    }).detach();
}

void SftpPanel::startDragOut()
{
    if (!isReady())
        return;
    QTreeWidgetItem *item = selectedItem();
    if (!item || item->data(0, Qt::UserRole + 1).toBool())
        return;
    const QString remote = item->data(0, Qt::UserRole).toString();
    const QString name = item->text(0);
    const QString tempDir = QDir::temp().filePath(QStringLiteral("qt_myssh_drag_")
                                                  + QUuid::createUuid().toString(QUuid::WithoutBraces));
    QDir().mkpath(tempDir);
    const QString local = QDir(tempDir).filePath(name);

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString error;
    bool cancelled = false;
    const bool ok = m_sftp->downloadFile(remote, local, nullptr, nullptr, &cancelled, &error);
    QApplication::restoreOverrideCursor();
    if (!ok) {
        Dialogs::showError(this, QStringLiteral("下载失败"), error);
        return;
    }

    auto *drag = new QDrag(this);
    auto *mime = new QMimeData;
    mime->setUrls({ QUrl::fromLocalFile(local) });
    drag->setMimeData(mime);
    drag->exec(Qt::CopyAction);
}

bool SftpPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_list->viewport()) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton)
                m_dragStartPos = me->pos();
        } else if (event->type() == QEvent::MouseMove) {
            auto *me = static_cast<QMouseEvent *>(event);
            if ((me->buttons() & Qt::LeftButton)
                && (me->pos() - m_dragStartPos).manhattanLength() >= QApplication::startDragDistance()) {
                startDragOut();
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void SftpPanel::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls() && isReady())
        event->acceptProposedAction();
    else
        event->ignore();
}

void SftpPanel::dropEvent(QDropEvent *event)
{
    if (!isReady() || !event->mimeData()->hasUrls()) {
        event->ignore();
        return;
    }
    QStringList files;
    bool skippedDirs = false;
    for (const QUrl &url : event->mimeData()->urls()) {
        if (!url.isLocalFile())
            continue;
        const QFileInfo fi(url.toLocalFile());
        if (fi.isDir()) {
            skippedDirs = true;
            continue;
        }
        if (fi.isFile())
            files << fi.absoluteFilePath();
    }
    if (!files.isEmpty())
        uploadFiles(files);
    else if (skippedDirs)
        setStatus(QStringLiteral("暂不支持拖入文件夹"));
    event->acceptProposedAction();
}
