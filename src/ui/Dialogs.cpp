#include "Dialogs.h"
#include "Theme.h"
#include "../core/UiInvoke.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QTableWidget>
#include <QVBoxLayout>

QWidget *g_uiParent = nullptr;

namespace Dialogs {

void showMessage(QWidget *parent, const QString &title, const QString &text)
{
    QMessageBox box(parent);
    box.setWindowTitle(title);
    box.setIcon(QMessageBox::Information);
    box.setText(text);
    box.addButton(QStringLiteral("确定"), QMessageBox::AcceptRole);
    box.exec();
}

void showError(QWidget *parent, const QString &title, const QString &text)
{
    QMessageBox box(parent);
    box.setWindowTitle(title);
    box.setIcon(QMessageBox::Warning);
    box.setText(text);
    box.addButton(QStringLiteral("确定"), QMessageBox::AcceptRole);
    box.exec();
}

bool confirm(QWidget *parent, const QString &title, const QString &text)
{
    QMessageBox box(parent);
    box.setWindowTitle(title);
    box.setIcon(QMessageBox::Question);
    box.setText(text);
    auto *ok = box.addButton(QStringLiteral("确定"), QMessageBox::AcceptRole);
    box.addButton(QStringLiteral("取消"), QMessageBox::RejectRole);
    box.setDefaultButton(ok);
    box.exec();
    return box.clickedButton() == ok;
}

bool getText(QWidget *parent, const QString &title, const QString &prompt, const QString &initial,
             QString *out, const QString &placeholder)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(title);
    dlg.setModal(true);
    dlg.resize(380, 150);
    auto *layout = new QVBoxLayout(&dlg);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(8);
    auto *promptLabel = new QLabel(prompt, &dlg);
    promptLabel->setWordWrap(true);
    layout->addWidget(promptLabel);
    auto *edit = new QLineEdit(initial, &dlg);
    edit->setPlaceholderText(placeholder);
    edit->selectAll();
    layout->addWidget(edit);
    auto *error = new QLabel(&dlg);
    error->setStyleSheet(QStringLiteral("color: #e5484d;"));
    error->hide();
    layout->addWidget(error);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    auto *cancel = new QPushButton(QStringLiteral("取消"), &dlg);
    auto *ok = new QPushButton(QStringLiteral("确定"), &dlg);
    ok->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(ok);
    layout->addLayout(buttons);
    QObject::connect(cancel, &QPushButton::clicked, &dlg, &QDialog::reject);
    QObject::connect(ok, &QPushButton::clicked, &dlg, [&] {
        const QString text = edit->text().trimmed();
        if (text.isEmpty()) {
            error->setText(QStringLiteral("不能为空"));
            error->show();
            return;
        }
        if (text.contains(QLatin1Char('/'))) {
            error->setText(QStringLiteral("名称不能包含 /"));
            error->show();
            return;
        }
        *out = text;
        dlg.accept();
    });
    edit->setFocus();
    if (dlg.exec() != QDialog::Accepted)
        return false;
    return true;
}

QString getSecret(QWidget *parent, const SecretRequest &request, bool *remember)
{
    if (remember) *remember = false;
    QDialog dlg(parent);
    dlg.setWindowTitle(request.title);
    dlg.setModal(true);
    dlg.resize(420, 200);
    auto *layout = new QVBoxLayout(&dlg);
    layout->setContentsMargins(18, 18, 18, 16);
    layout->setSpacing(10);

    auto *title = new QLabel(request.title, &dlg);
    QFont tf = title->font();
    tf.setPointSizeF(tf.pointSizeF() + 2);
    tf.setBold(true);
    title->setFont(tf);
    layout->addWidget(title);

    auto *prompt = new QLabel(request.prompt, &dlg);
    prompt->setWordWrap(true);
    layout->addWidget(prompt);

    auto *value = new QLineEdit(&dlg);
    value->setEchoMode(request.isPassword ? QLineEdit::Password : QLineEdit::Normal);
    layout->addWidget(value);

    auto *rememberCheck = new QCheckBox(QStringLiteral("保存到会话（明文）"), &dlg);
    rememberCheck->setVisible(request.allowRemember);
    layout->addWidget(rememberCheck);

    auto *hint = new QLabel(QStringLiteral("密码/口令会以明文保存在 data/profiles.json 中。"), &dlg);
    hint->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
    hint->setVisible(request.allowRemember);
    layout->addWidget(hint);

    auto *error = new QLabel(QStringLiteral("请输入内容"), &dlg);
    error->setStyleSheet(QStringLiteral("color: #e5484d;"));
    error->hide();
    layout->addWidget(error);
    layout->addStretch(1);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    auto *cancel = new QPushButton(QStringLiteral("取消"), &dlg);
    auto *ok = new QPushButton(QStringLiteral("确定"), &dlg);
    ok->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(ok);
    layout->addLayout(buttons);
    QObject::connect(cancel, &QPushButton::clicked, &dlg, &QDialog::reject);
    QObject::connect(ok, &QPushButton::clicked, &dlg, [&] {
        if (value->text().isEmpty()) {
            error->show();
            return;
        }
        dlg.accept();
    });
    value->setFocus();
    const QString result = dlg.exec() == QDialog::Accepted ? value->text() : QString();
    if (remember)
        *remember = result.isEmpty() ? false : rememberCheck->isChecked();
    return result;
}

bool confirmHostKey(QWidget *parent, const HostKeyInfo &info, bool mismatch)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(mismatch ? QStringLiteral("主机密钥不匹配") : QStringLiteral("确认主机密钥"));
    dlg.setModal(true);
    dlg.resize(520, 320);
    auto *layout = new QVBoxLayout(&dlg);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(10);

    auto *heading = new QLabel(mismatch
        ? QStringLiteral("警告：该主机的密钥与 known_hosts 中的记录不一致！")
        : QStringLiteral("首次连接该主机，请核对服务器指纹："), &dlg);
    QFont f = heading->font();
    f.setPointSizeF(f.pointSizeF() + 2);
    f.setBold(true);
    heading->setFont(f);
    heading->setWordWrap(true);
    if (mismatch)
        heading->setStyleSheet(QStringLiteral("color: #e5484d;"));
    layout->addWidget(heading);

    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(6);
    auto addRow = [&](int row, const QString &name, const QString &value, bool mono = false) {
        auto *nameLabel = new QLabel(name, &dlg);
        nameLabel->setStyleSheet(QStringLiteral("color: gray;"));
        grid->addWidget(nameLabel, row, 0, Qt::AlignTop);
        auto *valueLabel = new QLabel(value, &dlg);
        valueLabel->setWordWrap(true);
        valueLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        if (mono)
            valueLabel->setFont(QFont(QStringLiteral("Consolas"), 10));
        grid->addWidget(valueLabel, row, 1);
    };
    addRow(0, QStringLiteral("主机"), info.host);
    addRow(1, QStringLiteral("算法"), info.keyType);
    addRow(2, QStringLiteral("指纹"), info.fingerprint, true);
    layout->addLayout(grid);

    auto *warning = new QLabel(mismatch
        ? QStringLiteral("主机密钥已改变，可能正在遭受中间人攻击。除非你确认服务器重装或更换了密钥，否则请取消连接。")
        : QStringLiteral("如果指纹与服务器管理员提供的不一致，可能正在遭受中间人攻击，请取消连接。"), &dlg);
    warning->setWordWrap(true);
    warning->setStyleSheet(mismatch ? QStringLiteral("color: #e5484d;") : QStringLiteral("color: gray;"));
    layout->addWidget(warning);
    layout->addStretch(1);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    auto *cancel = new QPushButton(QStringLiteral("取消"), &dlg);
    auto *trust = new QPushButton(QStringLiteral("信任并继续"), &dlg);
    buttons->addWidget(cancel);
    buttons->addWidget(trust);
    layout->addLayout(buttons);
    QObject::connect(cancel, &QPushButton::clicked, &dlg, &QDialog::reject);
    QObject::connect(trust, &QPushButton::clicked, &dlg, &QDialog::accept);
    cancel->setDefault(true);
    return dlg.exec() == QDialog::Accepted;
}

SecretProvider makeSecretProvider(std::function<void(const SecretRequest &, const QString &)> onRemembered)
{
    return [onRemembered](const SecretRequest &req, bool *remember) -> QString {
        QString value;
        bool rem = false;
        runOnUiSync([&] {
            value = getSecret(g_uiParent, req, &rem);
        });
        if (remember) *remember = rem;
        if (rem && !value.isEmpty() && onRemembered)
            onRemembered(req, value);
        return value;
    };
}

HostKeyVerifier makeHostKeyVerifier()
{
    return [](const HostKeyInfo &info, bool mismatch) -> bool {
        bool trusted = false;
        runOnUiSync([&] {
            trusted = confirmHostKey(g_uiParent, info, mismatch);
        });
        return trusted;
    };
}

} // namespace Dialogs

// ---------------- ProfileEditDialog ----------------

ProfileEditDialog::ProfileEditDialog(QWidget *parent, const SshProfile &profile)
    : QDialog(parent)
    , m_profile(profile)
{
    setWindowTitle(QStringLiteral("会话属性"));
    setModal(true);
    resize(560, 580);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 14);
    root->setSpacing(0);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *content = new QWidget(scroll);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(18, 18, 18, 8);
    layout->setSpacing(12);

    // 基本信息
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(8);
    grid->setColumnStretch(1, 1);

    m_name = new QLineEdit(content);
    m_name->setPlaceholderText(QStringLiteral("例如：生产服务器"));
    m_host = new QLineEdit(content);
    m_host->setPlaceholderText(QStringLiteral("host 或 IP"));
    m_port = new QLineEdit(QString::number(profile.port > 0 ? profile.port : 22), content);
    m_port->setValidator(new QIntValidator(1, 65535, m_port));
    m_port->setMaximumWidth(90);
    m_user = new QLineEdit(content);

    grid->addWidget(new QLabel(QStringLiteral("名称"), content), 0, 0);
    grid->addWidget(m_name, 0, 1);
    grid->addWidget(new QLabel(QStringLiteral("主机"), content), 1, 0);
    auto *hostRow = new QHBoxLayout;
    hostRow->setSpacing(8);
    hostRow->addWidget(m_host, 1);
    hostRow->addWidget(m_port);
    grid->addLayout(hostRow, 1, 1);
    grid->addWidget(new QLabel(QStringLiteral("用户"), content), 2, 0);
    grid->addWidget(m_user, 2, 1);
    layout->addLayout(grid);

    // 认证方式与顺序
    auto *authGrid = new QGridLayout;
    authGrid->setHorizontalSpacing(10);
    authGrid->setColumnStretch(1, 1);
    auto *orderLabel = new QLabel(QStringLiteral("顺序"), content);
    orderLabel->setAlignment(Qt::AlignTop);
    orderLabel->setContentsMargins(0, 6, 0, 0);
    authGrid->addWidget(orderLabel, 0, 0, Qt::AlignTop);
    m_authLayout = new QVBoxLayout;
    m_authLayout->setSpacing(6);
    authGrid->addLayout(m_authLayout, 0, 1);
    layout->addLayout(authGrid);

    // 构造认证行：已勾选的按原顺序在前，其余按默认顺序追加
    QList<AuthType> ordered;
    for (AuthType t : profile.authMethods)
        if (!ordered.contains(t))
            ordered << t;
    for (AuthType t : { AuthType::PrivateKey, AuthType::Password, AuthType::KeyboardInteractive })
        if (!ordered.contains(t))
            ordered << t;
    m_authRows.clear();
    for (AuthType t : ordered)
        addAuthRow(t);

    // 各认证方式的附加输入面板
    auto *indent = new QVBoxLayout;
    indent->setContentsMargins(86, 0, 0, 0);
    indent->setSpacing(6);

    m_keyPanel = new QWidget(content);
    auto *keyLayout = new QVBoxLayout(m_keyPanel);
    keyLayout->setContentsMargins(0, 0, 0, 0);
    keyLayout->setSpacing(6);
    auto *keyRow = new QHBoxLayout;
    m_keyPath = new QLineEdit(profile.keyPath, m_keyPanel);
    m_keyPath->setPlaceholderText(QStringLiteral("~/.ssh/id_ed25519"));
    auto *browse = new QPushButton(QStringLiteral("浏览"), m_keyPanel);
    keyRow->addWidget(m_keyPath, 1);
    keyRow->addWidget(browse);
    keyLayout->addLayout(keyRow);
    m_keyPassphrase = new QLineEdit(profile.keyPassphrase, m_keyPanel);
    m_keyPassphrase->setPlaceholderText(QStringLiteral("私钥口令（没有可留空）"));
    keyLayout->addWidget(m_keyPassphrase);
    indent->addWidget(m_keyPanel);

    m_password = new QLineEdit(profile.password, content);
    m_password->setPlaceholderText(QStringLiteral("密码（明文保存）"));
    indent->addWidget(m_password);

    m_keyboardHint = new QLabel(QStringLiteral("键盘交互：连接时按服务器提示输入，不保存。"), content);
    m_keyboardHint->setStyleSheet(QStringLiteral("color: gray;"));
    m_keyboardHint->setWordWrap(true);
    indent->addWidget(m_keyboardHint);
    layout->addLayout(indent);

    m_error = new QLabel(content);
    m_error->setStyleSheet(QStringLiteral("color: #e5484d;"));
    m_error->setWordWrap(true);
    m_error->hide();
    layout->addWidget(m_error);

    auto *note = new QLabel(QStringLiteral("列表从上到下就是尝试顺序。密码和私钥口令会以明文保存在 data/profiles.json 中。"), content);
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color: gray; font-size: 11px;"));
    indent->addWidget(note);
    layout->addStretch(1);

    scroll->setWidget(content);
    root->addWidget(scroll, 1);

    auto *buttons = new QHBoxLayout;
    buttons->setContentsMargins(18, 0, 18, 0);
    buttons->addStretch(1);
    auto *cancel = new QPushButton(QStringLiteral("取消"), this);
    auto *save = new QPushButton(QStringLiteral("保存"), this);
    save->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    root->addLayout(buttons);

    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, &ProfileEditDialog::onSave);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString start = m_keyPath->text().trimmed().isEmpty()
            ? QDir::home().filePath(QStringLiteral(".ssh")) : m_keyPath->text().trimmed();
        const QString file = QFileDialog::getOpenFileName(this, QStringLiteral("选择私钥文件"), start,
                                                          QStringLiteral("所有文件 (*.*)"));
        if (!file.isEmpty())
            m_keyPath->setText(QDir::toNativeSeparators(file));
    });

    m_name->setText(profile.name);
    m_host->setText(profile.host);
    m_user->setText(profile.user);
    updatePanels();
    m_name->setFocus();
}

void ProfileEditDialog::addAuthRow(AuthType type)
{
    AuthRow row;
    row.type = type;
    row.widget = new QWidget(this);
    auto *h = new QHBoxLayout(row.widget);
    h->setContentsMargins(8, 3, 8, 3);
    h->setSpacing(4);
    row.check = new QCheckBox(authTypeLabel(type), row.widget);
    row.check->setChecked(m_profile.authMethods.contains(type));
    row.up = new QPushButton(QStringLiteral("↑"), row.widget);
    row.down = new QPushButton(QStringLiteral("↓"), row.widget);
    row.up->setFixedSize(28, 24);
    row.down->setFixedSize(28, 24);
    row.up->setStyleSheet(QStringLiteral("padding: 0;"));
    row.down->setStyleSheet(QStringLiteral("padding: 0;"));
    h->addWidget(row.check, 1);
    h->addWidget(row.up);
    h->addWidget(row.down);
    m_authLayout->addWidget(row.widget);
    m_authRows.append(row);

    connect(row.check, &QCheckBox::toggled, this, &ProfileEditDialog::updatePanels);
    connect(row.up, &QPushButton::clicked, this, [this, type] {
        for (int i = 0; i < m_authRows.size(); ++i)
            if (m_authRows[i].type == type)
                moveRow(i, -1);
    });
    connect(row.down, &QPushButton::clicked, this, [this, type] {
        for (int i = 0; i < m_authRows.size(); ++i)
            if (m_authRows[i].type == type)
                moveRow(i, +1);
    });
}

void ProfileEditDialog::moveRow(int index, int offset)
{
    const int target = index + offset;
    if (index < 0 || target < 0 || target >= m_authRows.size())
        return;
    std::swap(m_authRows[index], m_authRows[target]);
    // 重新排列布局中的控件
    for (int i = 0; i < m_authRows.size(); ++i) {
        m_authLayout->removeWidget(m_authRows[i].widget);
    }
    for (int i = 0; i < m_authRows.size(); ++i) {
        m_authLayout->insertWidget(i, m_authRows[i].widget);
        m_authRows[i].up->setEnabled(i > 0);
        m_authRows[i].down->setEnabled(i < m_authRows.size() - 1);
    }
}

void ProfileEditDialog::updatePanels()
{
    bool key = false, pwd = false, kbd = false;
    for (const AuthRow &row : m_authRows) {
        if (!row.check->isChecked())
            continue;
        if (row.type == AuthType::PrivateKey) key = true;
        else if (row.type == AuthType::Password) pwd = true;
        else kbd = true;
    }
    m_keyPanel->setVisible(key);
    m_password->setVisible(pwd);
    m_keyboardHint->setVisible(kbd);
    for (int i = 0; i < m_authRows.size(); ++i) {
        m_authRows[i].up->setEnabled(i > 0);
        m_authRows[i].down->setEnabled(i < m_authRows.size() - 1);
    }
}

void ProfileEditDialog::onSave()
{
    const QString host = m_host->text().trimmed();
    if (host.isEmpty()) {
        m_error->setText(QStringLiteral("请填写主机"));
        m_error->show();
        return;
    }
    bool ok = false;
    const int port = m_port->text().toInt(&ok);
    if (!ok || port <= 0 || port > 65535) {
        m_error->setText(QStringLiteral("端口必须在 1-65535 之间"));
        m_error->show();
        return;
    }
    QList<AuthType> methods;
    for (const AuthRow &row : m_authRows)
        if (row.check->isChecked())
            methods << row.type;
    if (methods.isEmpty()) {
        m_error->setText(QStringLiteral("至少选择一种认证方式"));
        m_error->show();
        return;
    }
    const QString keyPath = m_keyPath->text().trimmed();
    if (methods.contains(AuthType::PrivateKey) && keyPath.isEmpty()) {
        m_error->setText(QStringLiteral("请填写私钥路径"));
        m_error->show();
        return;
    }

    m_profile.host = host;
    m_profile.port = port;
    m_profile.user = m_user->text().trimmed();
    m_profile.name = m_name->text().trimmed();
    if (m_profile.name.isEmpty())
        m_profile.name = m_profile.user.isEmpty() ? QStringLiteral("未命名会话")
                                                  : QStringLiteral("%1@%2").arg(m_profile.user, m_profile.host);
    m_profile.authMethods = methods;
    m_profile.keyPath = keyPath;
    m_profile.keyPassphrase = m_keyPassphrase->text();
    m_profile.password = m_password->text();
    accept();
}

// ---------------- SessionManagerDialog ----------------

SessionManagerDialog::SessionManagerDialog(ProfileStore &store, QWidget *parent)
    : QDialog(parent)
    , m_store(store)
{
    setWindowTitle(QStringLiteral("会话管理器"));
    setModal(true);
    resize(720, 460);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 14, 14, 12);
    root->setSpacing(8);

    auto *top = new QHBoxLayout;
    auto *newBtn = new QPushButton(QStringLiteral("新建"), this);
    m_editBtn = new QPushButton(QStringLiteral("编辑"), this);
    m_deleteBtn = new QPushButton(QStringLiteral("删除"), this);
    m_upBtn = new QPushButton(QStringLiteral("上移"), this);
    m_downBtn = new QPushButton(QStringLiteral("下移"), this);
    top->addWidget(newBtn);
    top->addWidget(m_editBtn);
    top->addWidget(m_deleteBtn);
    top->addWidget(m_upBtn);
    top->addWidget(m_downBtn);
    top->addStretch(1);
    root->addLayout(top);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(5);
    m_table->setHorizontalHeaderLabels({ QStringLiteral("名称"), QStringLiteral("主机"), QStringLiteral("用户名"),
                                         QStringLiteral("认证"), QStringLiteral("端口") });
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setShowGrid(false);
    m_table->setAlternatingRowColors(true);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_table->verticalHeader()->setDefaultSectionSize(30);
    root->addWidget(m_table, 1);

    auto *bottom = new QHBoxLayout;
    bottom->addStretch(1);
    auto *closeBtn = new QPushButton(QStringLiteral("关闭"), this);
    m_connectBtn = new QPushButton(QStringLiteral("连接"), this);
    m_connectBtn->setDefault(true);
    bottom->addWidget(closeBtn);
    bottom->addWidget(m_connectBtn);
    root->addLayout(bottom);

    connect(newBtn, &QPushButton::clicked, this, &SessionManagerDialog::onNew);
    connect(m_editBtn, &QPushButton::clicked, this, &SessionManagerDialog::onEdit);
    connect(m_deleteBtn, &QPushButton::clicked, this, &SessionManagerDialog::onDelete);
    connect(m_upBtn, &QPushButton::clicked, this, &SessionManagerDialog::onMoveUp);
    connect(m_downBtn, &QPushButton::clicked, this, &SessionManagerDialog::onMoveDown);
    connect(m_connectBtn, &QPushButton::clicked, this, &SessionManagerDialog::onConnect);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this] {
        const bool has = !selectedId().isEmpty();
        m_editBtn->setEnabled(has);
        m_deleteBtn->setEnabled(has);
        const int row = m_table->currentRow();
        m_upBtn->setEnabled(has && row > 0);
        m_downBtn->setEnabled(has && row >= 0 && row < m_table->rowCount() - 1);
        m_connectBtn->setEnabled(has);
    });
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int, int) { onConnect(); });

    refresh();
}

void SessionManagerDialog::refresh()
{
    const QString keep = selectedId();
    m_table->setRowCount(0);
    const auto &profiles = m_store.profiles();
    m_table->setRowCount(profiles.size());
    for (int i = 0; i < profiles.size(); ++i) {
        const SshProfile &p = profiles[i];
        auto *name = new QTableWidgetItem(p.name);
        QFont f = name->font();
        f.setBold(true);
        name->setFont(f);
        name->setData(Qt::UserRole, p.id);
        m_table->setItem(i, 0, name);
        m_table->setItem(i, 1, new QTableWidgetItem(p.host));
        m_table->setItem(i, 2, new QTableWidgetItem(p.user));
        auto *auth = new QTableWidgetItem(p.authSummary());
        auth->setForeground(palette().brush(QPalette::PlaceholderText));
        m_table->setItem(i, 3, auth);
        m_table->setItem(i, 4, new QTableWidgetItem(QString::number(p.port)));
    }
    if (!profiles.isEmpty()) {
        if (!keep.isEmpty())
            selectId(keep);
        if (selectedId().isEmpty())
            m_table->selectRow(0);
    }
    emit m_table->itemSelectionChanged();
}

QString SessionManagerDialog::selectedId() const
{
    const int row = m_table->currentRow();
    if (row < 0 || row >= m_table->rowCount())
        return {};
    const QTableWidgetItem *item = m_table->item(row, 0);
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void SessionManagerDialog::selectId(const QString &id)
{
    for (int i = 0; i < m_table->rowCount(); ++i) {
        const QTableWidgetItem *item = m_table->item(i, 0);
        if (item && item->data(Qt::UserRole).toString() == id) {
            m_table->selectRow(i);
            m_table->setCurrentCell(i, 0);
            return;
        }
    }
}

void SessionManagerDialog::onNew()
{
    const SshProfile fresh = SshProfile::createNew();
    ProfileEditDialog dlg(this, fresh);
    if (dlg.exec() != QDialog::Accepted)
        return;
    m_store.upsert(dlg.profile());
    refresh();
    selectId(dlg.profile().id);
}

void SessionManagerDialog::onEdit()
{
    const QString id = selectedId();
    const SshProfile *existing = m_store.find(id);
    if (!existing)
        return;
    ProfileEditDialog dlg(this, *existing);
    if (dlg.exec() != QDialog::Accepted)
        return;
    m_store.upsert(dlg.profile());
    refresh();
    selectId(id);
}

void SessionManagerDialog::onDelete()
{
    const QString id = selectedId();
    const SshProfile *existing = m_store.find(id);
    if (!existing)
        return;
    if (!Dialogs::confirm(this, QStringLiteral("删除会话"),
                          QStringLiteral("确定删除会话“%1”吗？").arg(existing->name)))
        return;
    m_store.remove(id);
    refresh();
}

void SessionManagerDialog::onMoveUp()
{
    const QString id = selectedId();
    if (m_store.move(id, -1)) {
        refresh();
        selectId(id);
    }
}

void SessionManagerDialog::onMoveDown()
{
    const QString id = selectedId();
    if (m_store.move(id, +1)) {
        refresh();
        selectId(id);
    }
}

void SessionManagerDialog::onConnect()
{
    const QString id = selectedId();
    if (id.isEmpty())
        return;
    m_connectId = id;
    accept();
}

// ---------------- SettingsDialog ----------------

SettingsDialog::SettingsDialog(SettingsStore &settings, QWidget *parent)
    : QDialog(parent)
    , m_settings(settings)
{
    setWindowTitle(QStringLiteral("设置"));
    setModal(true);
    resize(380, 260);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(22, 20, 22, 18);
    root->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("外观"), this);
    QFont f = title->font();
    f.setPointSizeF(f.pointSizeF() + 3);
    f.setBold(true);
    title->setFont(f);
    root->addWidget(title);

    auto *themeLabel = new QLabel(QStringLiteral("主题"), this);
    themeLabel->setStyleSheet(QStringLiteral("color: gray;"));
    root->addWidget(themeLabel);

    auto *group = new QButtonGroup(this);
    auto *system = new QRadioButton(QStringLiteral("跟随系统"), this);
    auto *light = new QRadioButton(QStringLiteral("浅色"), this);
    auto *dark = new QRadioButton(QStringLiteral("深色"), this);
    group->addButton(system);
    group->addButton(light);
    group->addButton(dark);
    root->addWidget(system);
    root->addWidget(light);
    root->addWidget(dark);

    switch (m_settings.theme()) {
    case AppTheme::System: system->setChecked(true); break;
    case AppTheme::Light: light->setChecked(true); break;
    case AppTheme::Dark: dark->setChecked(true); break;
    }

    auto apply = [this](AppTheme t) {
        m_settings.setTheme(t);
        m_settings.save();
        Theme::apply(t);
    };
    connect(system, &QRadioButton::toggled, this, [apply](bool on) { if (on) apply(AppTheme::System); });
    connect(light, &QRadioButton::toggled, this, [apply](bool on) { if (on) apply(AppTheme::Light); });
    connect(dark, &QRadioButton::toggled, this, [apply](bool on) { if (on) apply(AppTheme::Dark); });

    root->addStretch(1);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    auto *close = new QPushButton(QStringLiteral("关闭"), this);
    close->setDefault(true);
    buttons->addWidget(close);
    root->addLayout(buttons);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
}
