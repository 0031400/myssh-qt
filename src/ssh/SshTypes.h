#pragma once

#include "../core/Models.h"

#include <QByteArray>
#include <QString>
#include <functional>

struct HostKeyInfo {
    QString host;
    int port = 22;
    QString keyType;
    QByteArray blob;
    QString fingerprint;
};

struct SecretRequest {
    enum class Kind { Password, KeyPassphrase, KeyboardInteractive };
    Kind kind = Kind::Password;
    QString title;
    QString prompt;
    bool isPassword = true;
    bool allowRemember = false;
};

using SecretProvider = std::function<QString(const SecretRequest &request, bool *remember)>;
using HostKeyVerifier = std::function<bool(const HostKeyInfo &info, bool mismatch)>;

struct SshOptions {
    QString host;
    int port = 22;
    QString user;
    QList<AuthType> authMethods{ AuthType::PrivateKey };
    QString keyPath;
    QString keyPassphrase;
    QString password;
    SecretProvider secretProvider;
    HostKeyVerifier hostKeyVerifier;
};

QString computeFingerprint(const QByteArray &keyBlob);
