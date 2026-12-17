#pragma once

#include "Models.h"

#include <QList>
#include <QString>

class ProfileStore
{
public:
    explicit ProfileStore(QString filePath = {});

    const QString &filePath() const { return m_filePath; }
    const QList<SshProfile> &profiles() const { return m_profiles; }

    void load();
    bool save(QString *error = nullptr) const;
    const SshProfile *find(const QString &id) const;
    SshProfile *findMutable(const QString &id);
    void upsert(const SshProfile &profile); // 新会话插入到最上面
    bool move(const QString &id, int offset);
    bool remove(const QString &id);

private:
    QString m_filePath;
    QList<SshProfile> m_profiles;
};

class SettingsStore
{
public:
    explicit SettingsStore(QString filePath = {});

    AppTheme theme() const { return m_theme; }
    void setTheme(AppTheme t) { m_theme = t; }
    void load();
    void save() const;

private:
    QString m_filePath;
    AppTheme m_theme = AppTheme::System;
};

class TransferStore
{
public:
    explicit TransferStore(QString filePath = {});

    const QList<TransferTask> &tasks() const { return m_tasks; }
    QList<TransferTask> &tasksMutable() { return m_tasks; }
    void setTasks(const QList<TransferTask> &tasks) { m_tasks = tasks; }
    void load();
    void save() const;

private:
    QString m_filePath;
    QList<TransferTask> m_tasks;
};
