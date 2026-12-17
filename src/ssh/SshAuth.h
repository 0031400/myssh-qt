#pragma once

#include "SshTypes.h"

#include <libssh/libssh.h>

// 建立 TCP + SSH 握手，并校验主机密钥（首次连接/不匹配时通过 hostKeyVerifier 询问）。
ssh_session sshConnectAndVerify(const SshOptions &options, QString *error);
// 按 authMethods 的顺序依次尝试认证。
bool sshAuthenticate(ssh_session session, const SshOptions &options, QString *error);
// 连接 + 校验 + 认证，失败时释放 session 并返回 nullptr。
ssh_session sshConnectAuthenticated(const SshOptions &options, QString *error);
