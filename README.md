# MySsh

用 C++17 和 Qt 6 Widgets 编写的跨平台 SSH / SFTP 客户端，紧凑的多标签界面（Xshell 风格）。SSH/SFTP 协议由 libssh 实现，终端模拟器为自绘控件。

目标平台：**Windows**（MSVC 2022）与 **Linux**（GCC/Clang + X11/Wayland）。

## 功能

- **多标签终端**：每个标签拥有独立的终端和 SSH 会话，可单独关闭，同一会话可重复打开
- **快速开始**：没有打开标签时显示会话卡片，点击直接连接
- **终端模拟**：VT100/xterm 子集（光标移动、ED/EL、SGR 16/256/真彩色、滚动区域、插入/删除、备用屏、括号粘贴、DSR/DA 应答），CJK/emoji 双宽字符，2000 行回看，选区复制，`Ctrl+Shift+C` / `Ctrl+Shift+V` 复制粘贴，IME 候选框跟随光标，窗口尺寸同步
- **会话管理**：表格视图，新建/编辑/删除、上移/下移调整顺序、双击连接
- **认证**：私钥（OpenSSH 格式，含口令）、密码、键盘交互（OTP/2FA），可同时勾选多种并按顺序尝试；缺少凭据时弹框，可勾选"保存到会话"
- **主机密钥校验**：首次连接弹出指纹确认，确认后写入 `~/.ssh/known_hosts`；与已有记录不匹配时警告
- **SFTP 面板**：终端右侧半屏，独立 SSH 连接；浏览目录、路径跳转、上传、下载、新建文件夹、重命名、递归删除、UTF-8 纯文本编辑（保留 BOM 与 CRLF/LF，最大 2 MB）；支持从资源管理器拖入文件上传、从文件列表拖出下载
- **传输任务面板**：主窗口底部可折叠；所有上传/下载进入队列（一次一个任务）；通过 `.part` 文件断点续传；支持暂停/继续/重试/取消并持久化
- **主题**：浅色 / 深色 / 跟随系统，立即生效并保存

## 依赖

| 依赖 | 要求 | 说明 |
|---|---|---|
| CMake | ≥ 3.24 | |
| 编译器 | C++17 | Windows: MSVC 2022；Linux: GCC 10+ / Clang 12+ |
| Ninja | 任意版本 | 构建脚本默认使用 |
| Qt | ≥ 6.8 | 需要 `Qt6::Widgets`（`Core`、`Gui`、`Network` 随 Qt 自带）；`find_package(libssh)` 还会用到 OpenSSL |
| libssh | ≥ 0.10 | 需要 CMake 包配置（`find_package(libssh CONFIG)`）；Windows 推荐用 vcpkg 的 `libssh:x64-windows` |
| OpenSSL | 3.x | libssh 自带依赖，Windows 下由 vcpkg 提供 |

## 编译

### Windows（MSVC 2022）

准备：

1. 安装 Qt 6.8+（`msvc2022_64` 套件）
2. 安装 vcpkg 并安装 libssh（动态库）：

   ```powershell
   vcpkg install libssh:x64-windows
   ```

   记下 vcpkg 根目录和已安装前缀，例如 `<vcpkg>/installed/x64-windows`。
3. 安装 Visual Studio 2022（含 "使用 C++ 的桌面开发"）以及 CMake、Ninja。

`build.bat` 不含任何本机路径。在本机环境里二选一提供路径：

- **方式 A（推荐）**：在仓库根目录新建 `build.local.bat`（已在 `.gitignore` 中，不会提交）：

  ```bat
  @echo off
  set "QT_DIR=D:\Qt\6.8.0\msvc2022_64"
  set "VCPKG_DIR=D:\vcpkg\installed\x64-windows"
  rem 可选：不设置时脚本会用 vswhere 自动查找 VS 的 vcvars64.bat
  set "VCVARS64=D:\VS\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
  ```

- **方式 B**：在命令行 / 环境变量中设置 `QT_DIR`、`VCPKG_DIR`、`VCVARS64`。

然后构建：

```bat
:: Release
build.bat

:: Debug + Sonde MCP 调试服务器（可选，见下文）
build.bat mcp
```

产物：`build\MySsh.exe`（Release）或 `build-debug\MySsh.exe`（Debug）。构建后会自动把 `ssh.dll`、`libcrypto-3-x64.dll` 和 `config.json` 复制到 exe 同目录。

不使用 `build.bat` 时，也可以直接用 CMake：

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release ^
  -DQT_DIR=D:\Qt\6.8.0\msvc2022_64 ^
  -DVCPKG_DIR=D:\vcpkg\installed\x64-windows
cmake --build build
```

运行（需要让系统找到 Qt 的 DLL）：

```bat
set PATH=D:\Qt\6.8.0\msvc2022_64\bin;%PATH%
build\MySsh.exe
```

如需脱离 Qt 的 PATH 独立分发，可执行 `windeployqt build\MySsh.exe`。

### Linux

安装依赖（以 Debian/Ubuntu 为例）：

```bash
sudo apt install build-essential cmake ninja-build \
  qt6-base-dev libssh-dev libssl-dev
```

> 发行版自带的 Qt 需要 ≥ 6.8；如果版本较旧，请用 Qt 官方安装器或 aqtinstall 安装 Qt 6.8+，然后通过 `QT_DIR` 或 `CMAKE_PREFIX_PATH` 指向它。
> 如果系统 `libssh-dev` 没有提供 CMake 配置文件，可改用 vcpkg 安装 `libssh`，再把 `VCPKG_DIR` 指向 `<vcpkg>/installed/x64-linux`。

配置并编译：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Qt / libssh 不在标准搜索路径时：

```bash
# 方式 A：环境变量（与 Windows 相同）
QT_DIR=/opt/Qt/6.8.0/gcc_64 cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release

# 方式 B：标准 CMAKE_PREFIX_PATH
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="/opt/Qt/6.8.0/gcc_64;/path/to/vcpkg/installed/x64-linux"
```

运行：

```bash
./build/MySsh
```

构建后 `config.json` 会被复制到构建目录（与可执行文件同目录）。Linux 下终端字体按 `Cascadia Mono → Consolas → DejaVu Sans Mono` 顺序回退，一般发行版自带的 DejaVu Sans Mono 即可正常显示中英文。

## 调试构建（Sonde MCP，无需截图）

Debug 构建可以嵌入 [Sonde](https://github.com/asgeir/sonde)（进程内 MCP 服务器），让 AI/自动化工具直接读取控件树、属性、终端文字并注入输入，而不依赖截图。Sonde 只在 **Debug + `ENABLE_MCP=ON`** 时链接，且未设置 `SONDE_*` 环境变量时不会监听；Release 构建不包含它。

1. 获取 Sonde（已被 `.gitignore` 忽略）：

   ```bash
   git clone --depth 1 --branch v1.18.0 https://github.com/asgeir/sonde.git third_party/sonde
   ```

2. 构建 Debug 版：

   ```bat
   :: Windows
   build.bat mcp
   ```

   ```bash
   # Linux
   cmake -S . -B build-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug -DENABLE_MCP=ON
   cmake --build build-debug
   ```

3. 带 HTTP 端点启动：

   ```powershell
   # Windows
   $env:SONDE_HTTP = "8765"; build-debug\MySsh.exe
   ```
   ```bash
   # Linux
   SONDE_HTTP=8765 ./build-debug/MySsh
   ```

4. 用仓库自带的零依赖客户端（Python 3 标准库）或任意 MCP 客户端连接 `http://127.0.0.1:8765/mcp`：

   ```powershell
   python scripts\sonde_mcp.py --list
   python scripts\sonde_mcp.py object_tree
   python scripts\sonde_mcp.py object_inspect '{"object":"#terminal"}'
   ```

界面主要控件都设置了 `objectName`（`#terminal`、`#sftpButton`、`#sftpPanel`、`#fileList`、`#newFolderButton` 等）。终端控件还暴露了两个只读属性方便无截图调试：

- `screenText`：当前屏幕可见文本
- `tailText`：最后 3 行非空文本（避免超出工具输出长度限制）
- `terminalTitle`：终端标题（OSC 0/2）

> 提示：Sonde v1.18.0 在 MCP 会话活跃时，某些模态对话框关闭后进程可能异常退出（与应用代码无关，Release 版不出现）。遇到时可用 `object_invoke` 触发按钮的 `click()`，或在 Release 版复测该流程。

## 配置与数据文件

数据目录由 **exe 同目录的 `config.json`** 决定：

```json
{
  "dataDirectory": ""
}
```

- `dataDirectory` 为空：使用 exe 同目录的 `data/`
- 相对路径：相对 exe 所在目录解析
- 绝对路径：直接使用
- 支持 `~` 展开

数据文件（写入采用“临时文件 + 替换”，避免留下半个 JSON）：

| 文件 | 内容 |
|---|---|
| `profiles.json` | 会话列表：名称、主机、端口、用户、认证方式及顺序、私钥路径等；新建的会话排在最上面。文件损坏时改名为 `profiles.json.corrupt-时间戳` 并从空列表启动 |
| `settings.json` | 应用设置（主题：`system` / `light` / `dark`） |
| `transfers.json` | 未完成的上传/下载任务，重启后保留为可继续状态 |

主机指纹记录在 `~/.ssh/known_hosts`（OpenSSH 格式）。

> **注意**：密码和私钥口令按当前设计以**明文**保存在 `profiles.json` 中，`data/` 目录已加入 `.gitignore`，请勿提交或分享该目录。

## 使用说明

- **工具栏**：会话管理器、新建会话、连接（重连当前标签）、断开、SFTP（显示/隐藏右侧面板）、设置
- **终端快捷键**：`Ctrl+Shift+C` 复制选区，`Ctrl+Shift+V` 粘贴，鼠标右键菜单同样支持复制/粘贴；滚轮查看回看历史
- **认证顺序**：在会话属性里勾选需要的认证方式并用 ↑/↓ 调整顺序，列表从上到下就是尝试顺序
- **SFTP**：首次点工具栏的 SFTP 会自动连接并在右侧显示面板；双击目录进入、双击文件打开编辑器；可把本地文件拖进面板上传，或把远端文件从列表拖出到资源管理器
- **传输任务**：面板首次出现任务时自动展开，可折叠；每行可暂停/继续/重试/取消。上传先写到远端 `.part`，下载先写到本地 `.part`，完成后重命名；暂停会保留 `.part`，取消会清理 `.part`

## 项目结构

```
CMakeLists.txt          构建配置（不包含本机路径；Sonde 通过 ENABLE_MCP 选项接入）
build.bat               Windows 构建脚本（读取未跟踪的 build.local.bat 或环境变量）
config.json             数据目录模板，构建后复制到 exe 旁
scripts/sonde_mcp.py    极简 Sonde MCP HTTP 客户端（无第三方依赖）
src/
  main.cpp              程序入口
  core/                 路径与原子写、数据模型、profiles/settings/transfers 存储、known_hosts、远端文本编解码
  terminal/             Unicode 宽度、终端屏幕模型、VT 解析器
  ssh/                  libssh 封装：连接/认证/主机密钥、PTY shell 会话、SFTP 会话与断点续传
  ui/                   主窗口、会话标签、终端控件、SFTP 面板、传输队列/面板、文本编辑器、对话框、主题
third_party/sonde/      Sonde v1.18.0（仅调试构建使用，不入库）
```

## 已知限制

- 尚未实现鼠标上报转发（vim/htop 等的鼠标操作不可用）
- 不支持 ssh-agent、ProxyJump、端口转发
- `known_hosts` 的 hashed hostname（`|1|...`）暂不校验
- 标签页打开状态不跨重启保存（会话列表会保存）
- 终端 resize 采用截断/补空，不做内容 reflow
- SFTP 使用独立 SSH 连接，不复用终端连接
- 拖出下载会先把文件同步下载到临时目录再发起系统拖放，大文件会等待下载完成；拖入仅支持文件，文件夹会被忽略
- 纯文本编辑仅支持 UTF-8、最大 2 MB，二进制或非 UTF-8 文件不支持；未做远端修改冲突检测
- 线程模型：SSH 会话各自使用后台线程，同一会话的 libssh 调用不跨线程并发
