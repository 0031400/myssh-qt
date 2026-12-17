#include "SshAuth.h"
#include "../core/AppPaths.h"
#include "../core/KnownHosts.h"

#include <QCryptographicHash>
#include <QThread>
#include <libssh/sftp.h>

#include <chrono>
#include <thread>

QString computeFingerprint(const QByteArray &keyBlob)
{
    return QStringLiteral("SHA256:")
        + QString::fromLatin1(QCryptographicHash::hash(keyBlob, QCryptographicHash::Sha256).toBase64(
              QByteArray::OmitTrailingEquals));
}

static QString sshError(ssh_session session, const char *fallback)
{
    const char *msg = session ? ssh_get_error(session) : nullptr;
    if (msg && *msg)
        return QString::fromUtf8(msg);
    return QString::fromUtf8(fallback);
}

ssh_session sshConnectAndVerify(const SshOptions &options, QString *error)
{
    ssh_session session = ssh_new();
    if (!session) {
        *error = QStringLiteral("无法创建 SSH 会话");
        return nullptr;
    }

    const QByteArray host = options.host.toUtf8();
    const QByteArray user = options.user.toUtf8();
    unsigned int port = static_cast<unsigned int>(options.port);
    long timeout = 20;
    int verbosity = SSH_LOG_NOLOG;

    ssh_options_set(session, SSH_OPTIONS_HOST, host.constData());
    ssh_options_set(session, SSH_OPTIONS_PORT, &port);
    if (!user.isEmpty())
        ssh_options_set(session, SSH_OPTIONS_USER, user.constData());
    ssh_options_set(session, SSH_OPTIONS_TIMEOUT, &timeout);
    ssh_options_set(session, SSH_OPTIONS_LOG_VERBOSITY, &verbosity);
    // libssh 0.12.x 的混合 ML-KEM 密钥交换在部分构建下会报
    // "Failed to construct client init buffer"，这里固定使用经典算法列表。
    ssh_options_set(session, SSH_OPTIONS_KEY_EXCHANGE,
                    "curve25519-sha256,curve25519-sha256@libssh.org,"
                    "ecdh-sha2-nistp256,ecdh-sha2-nistp384,ecdh-sha2-nistp521,"
                    "diffie-hellman-group18-sha512,diffie-hellman-group16-sha512,"
                    "diffie-hellman-group14-sha256");

    if (ssh_connect(session) != SSH_OK) {
        *error = QStringLiteral("连接失败：%1").arg(sshError(session, "连接失败"));
        ssh_free(session);
        return nullptr;
    }

    // ---- 主机密钥校验 ----
    ssh_key serverKey = nullptr;
    if (ssh_get_server_publickey(session, &serverKey) != SSH_OK || !serverKey) {
        *error = QStringLiteral("无法获取服务器主机密钥");
        ssh_disconnect(session);
        ssh_free(session);
        return nullptr;
    }

    const char *typeName = ssh_key_type_to_char(ssh_key_type(serverKey));
    HostKeyInfo info;
    info.host = options.host;
    info.port = options.port;
    info.keyType = QString::fromUtf8(typeName ? typeName : "unknown");

    unsigned char *hash = nullptr;
    size_t hlen = 0;
    if (ssh_get_publickey_hash(serverKey, SSH_PUBLICKEY_HASH_SHA256, &hash, &hlen) == SSH_OK && hash) {
        info.fingerprint = QStringLiteral("SHA256:")
            + QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(hash), static_cast<int>(hlen)).toBase64(
                  QByteArray::OmitTrailingEquals));
        ssh_clean_pubkey_hash(&hash);
    }

    char *b64Blob = nullptr;
    if (ssh_pki_export_pubkey_base64(serverKey, &b64Blob) == SSH_OK && b64Blob) {
        info.blob = QByteArray::fromBase64(QByteArray(b64Blob));
        ssh_string_free_char(b64Blob);
    }
    ssh_key_free(serverKey);

    if (info.blob.isEmpty()) {
        *error = QStringLiteral("无法导出服务器主机密钥");
        ssh_disconnect(session);
        ssh_free(session);
        return nullptr;
    }

    KnownHostsStore store;
    const HostKeyVerdict verdict = store.check(info.host, info.port, info.keyType, info.blob);
    if (verdict != HostKeyVerdict::Match) {
        bool trusted = false;
        if (options.hostKeyVerifier)
            trusted = options.hostKeyVerifier(info, verdict == HostKeyVerdict::Mismatch);
        if (!trusted) {
            *error = verdict == HostKeyVerdict::Mismatch
                ? QStringLiteral("主机密钥与 known_hosts 中的记录不匹配，已取消连接")
                : QStringLiteral("未信任该主机密钥，已取消连接");
            ssh_disconnect(session);
            ssh_free(session);
            return nullptr;
        }
        QString appendError;
        if (!store.append(info.host, info.port, info.keyType, info.blob, &appendError) && verdict == HostKeyVerdict::Unknown) {
            // 写入失败不阻止本次连接
        }
    }
    return session;
}

bool sshAuthenticate(ssh_session session, const SshOptions &options, QString *error)
{
    const QByteArray user = options.user.toUtf8();
    int rc = ssh_userauth_none(session, nullptr);
    if (rc == SSH_AUTH_SUCCESS)
        return true;

    if (options.authMethods.isEmpty()) {
        *error = QStringLiteral("未选择认证方式");
        return false;
    }

    for (AuthType method : options.authMethods) {
        rc = SSH_AUTH_DENIED;
        switch (method) {
        case AuthType::PrivateKey: {
            if (options.keyPath.trimmed().isEmpty()) {
                *error = QStringLiteral("未配置私钥路径");
                return false;
            }
            const QString keyPath = AppPaths::expandHome(options.keyPath.trimmed());
            auto tryLoad = [&](const QString &passphrase, ssh_key *out) {
                return ssh_pki_import_privkey_file(keyPath.toLocal8Bit().constData(),
                                                   passphrase.isEmpty() ? nullptr : passphrase.toUtf8().constData(),
                                                   nullptr, nullptr, out) == SSH_OK;
            };
            ssh_key key = nullptr;
            if (!tryLoad(options.keyPassphrase, &key)) {
                // 已保存口令错误或缺失：弹框重新输入
                SecretRequest req;
                req.kind = SecretRequest::Kind::KeyPassphrase;
                req.title = QStringLiteral("私钥口令");
                req.prompt = QStringLiteral("输入私钥 %1 的口令（%2@%3）").arg(keyPath, options.user, options.host);
                req.isPassword = true;
                req.allowRemember = true;
                bool remember = false;
                const QString pass = options.secretProvider ? options.secretProvider(req, &remember) : QString();
                if (pass.isEmpty()) {
                    *error = QStringLiteral("未提供私钥口令");
                    return false;
                }
                if (!tryLoad(pass, &key)) {
                    *error = QStringLiteral("无法加载私钥（口令错误或格式不支持）：%1").arg(keyPath);
                    return false;
                }
            }
            rc = ssh_userauth_publickey(session, nullptr, key);
            ssh_key_free(key);
            break;
        }
        case AuthType::Password: {
            QString pwd = options.password;
            if (pwd.isEmpty()) {
                SecretRequest req;
                req.kind = SecretRequest::Kind::Password;
                req.title = QStringLiteral("密码");
                req.prompt = QStringLiteral("输入 %1@%2 的密码").arg(options.user, options.host);
                req.isPassword = true;
                req.allowRemember = true;
                bool remember = false;
                pwd = options.secretProvider ? options.secretProvider(req, &remember) : QString();
                if (pwd.isEmpty()) {
                    *error = QStringLiteral("未提供密码");
                    return false;
                }
            }
            rc = ssh_userauth_password(session, nullptr, pwd.toUtf8().constData());
            break;
        }
        case AuthType::KeyboardInteractive: {
            rc = ssh_userauth_kbdint(session, nullptr, nullptr);
            int guard = 0;
            while (rc == SSH_AUTH_INFO && guard++ < 32) {
                const int n = ssh_userauth_kbdint_getnprompts(session);
                for (int i = 0; i < n; ++i) {
                    char echo = 0;
                    const char *prompt = ssh_userauth_kbdint_getprompt(session, static_cast<unsigned int>(i), &echo);
                    SecretRequest req;
                    req.kind = SecretRequest::Kind::KeyboardInteractive;
                    req.title = QStringLiteral("键盘交互");
                    req.prompt = QString::fromUtf8(prompt ? prompt : "");
                    req.isPassword = (echo == 0);
                    req.allowRemember = false;
                    QString answer = options.secretProvider ? options.secretProvider(req, nullptr) : QString();
                    if (answer.isEmpty()) {
                        *error = QStringLiteral("已取消认证");
                        return false;
                    }
                    ssh_userauth_kbdint_setanswer(session, static_cast<unsigned int>(i), answer.toUtf8().constData());
                }
                rc = ssh_userauth_kbdint(session, nullptr, nullptr);
            }
            break;
        }
        }

        if (rc == SSH_AUTH_SUCCESS)
            return true;
        if (rc == SSH_AUTH_PARTIAL) {
            // 部分成功：继续尝试后续认证方式
            continue;
        }
    }

    *error = (rc == SSH_AUTH_PARTIAL)
        ? QStringLiteral("认证未完成：服务器要求额外的认证方式")
        : QStringLiteral("认证失败：%1").arg(sshError(session, "认证失败"));
    return false;
}

ssh_session sshConnectAuthenticated(const SshOptions &options, QString *error)
{
    ssh_session session = sshConnectAndVerify(options, error);
    if (!session)
        return nullptr;
    if (!sshAuthenticate(session, options, error)) {
        ssh_disconnect(session);
        ssh_free(session);
        return nullptr;
    }
    return session;
}
