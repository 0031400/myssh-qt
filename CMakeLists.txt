cmake_minimum_required(VERSION 3.24)

project(MySsh VERSION 0.1 LANGUAGES CXX)

# 供 clangd 等语言服务器使用，Ninja 构建时在构建目录生成 compile_commands.json
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Qt 6 / libssh（vcpkg）的路径不写死在仓库里：
#   - 通过 CMake 变量：-DQT_DIR=...  -DVCPKG_DIR=...
#   - 或环境变量：QT_DIR、VCPKG_DIR（build.bat 会从被忽略的 build.local.bat 读取）
#   - 或标准的 -DCMAKE_PREFIX_PATH=... / vcpkg toolchain / PATH
if(NOT DEFINED QT_DIR AND DEFINED ENV{QT_DIR})
    set(QT_DIR "$ENV{QT_DIR}" CACHE PATH "Qt 6 prefix")
endif()
if(NOT DEFINED VCPKG_DIR AND DEFINED ENV{VCPKG_DIR})
    set(VCPKG_DIR "$ENV{VCPKG_DIR}" CACHE PATH "vcpkg installed prefix (x64-windows)")
endif()
if(QT_DIR)
    list(APPEND CMAKE_PREFIX_PATH "${QT_DIR}")
endif()
if(VCPKG_DIR)
    list(APPEND CMAKE_PREFIX_PATH "${VCPKG_DIR}")
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets)
find_package(libssh CONFIG REQUIRED)

qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(myssh
    src/main.cpp
    src/core/AppPaths.h src/core/AppPaths.cpp
    src/core/Models.h
    src/core/Stores.h src/core/Stores.cpp
    src/core/KnownHosts.h src/core/KnownHosts.cpp
    src/core/RemoteTextFile.h src/core/RemoteTextFile.cpp
    src/core/UiInvoke.h
    src/terminal/UnicodeWidth.h src/terminal/UnicodeWidth.cpp
    src/terminal/TerminalBuffer.h src/terminal/TerminalBuffer.cpp
    src/terminal/VtParser.h src/terminal/VtParser.cpp
    src/ssh/SshTypes.h
    src/ssh/SshAuth.h src/ssh/SshAuth.cpp
    src/ssh/SshSession.h src/ssh/SshSession.cpp
    src/ssh/SftpSession.h src/ssh/SftpSession.cpp
    src/ui/Theme.h src/ui/Theme.cpp
    src/ui/Dialogs.h src/ui/Dialogs.cpp
    src/ui/TerminalWidget.h src/ui/TerminalWidget.cpp
    src/ui/TransferManager.h src/ui/TransferManager.cpp
    src/ui/TransferPanel.h src/ui/TransferPanel.cpp
    src/ui/TextEditorWindow.h src/ui/TextEditorWindow.cpp
    src/ui/SftpPanel.h src/ui/SftpPanel.cpp
    src/ui/SessionTab.h src/ui/SessionTab.cpp
    src/ui/MainWindow.h src/ui/MainWindow.cpp
)

target_include_directories(myssh PRIVATE src)
target_link_libraries(myssh PRIVATE Qt6::Widgets ssh)

if(MSVC)
    target_compile_options(myssh PRIVATE /utf-8 /W3)
    target_compile_definitions(myssh PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()

set_target_properties(myssh PROPERTIES
    WIN32_EXECUTABLE ON
    OUTPUT_NAME "MySsh"
)

# 运行时依赖：libssh 动态库、OpenSSL 动态库（如果存在）与 config.json 复制到 exe 旁边
set(MYSSH_RUNTIME_DEPS "$<TARGET_FILE:ssh>")
if(TARGET OpenSSL::Crypto)
    get_target_property(_openssl_crypto_type OpenSSL::Crypto TYPE)
    if(_openssl_crypto_type STREQUAL "SHARED_LIBRARY")
        list(APPEND MYSSH_RUNTIME_DEPS "$<TARGET_FILE:OpenSSL::Crypto>")
    endif()
endif()
add_custom_command(TARGET myssh POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${MYSSH_RUNTIME_DEPS}
        "$<TARGET_FILE_DIR:myssh>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/config.json"
        "$<TARGET_FILE_DIR:myssh>"
)

# ---- Sonde：嵌入进程内的 MCP 调试服务器（仅限调试构建） ----
option(ENABLE_MCP "Embed the Sonde debug server (debug builds only)" OFF)
if(ENABLE_MCP)
    if(CMAKE_BUILD_TYPE MATCHES "^(Release|MinSizeRel|RelWithDebInfo)$")
        message(FATAL_ERROR "ENABLE_MCP is for debug builds only")
    endif()
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sonde/CMakeLists.txt")
        message(FATAL_ERROR "third_party/sonde not found; clone https://github.com/asgeir/sonde.git (tag v1.18.0) there")
    endif()
    set(SONDE_BUILD_QUICK OFF CACHE BOOL "" FORCE)
    set(SONDE_BUILD_VIEWER OFF CACHE BOOL "" FORCE)
    set(SONDE_BUILD_BRIDGE OFF CACHE BOOL "" FORCE)
    set(SONDE_BUILD_CLI OFF CACHE BOOL "" FORCE)
    set(SONDE_BUILD_INJECT OFF CACHE BOOL "" FORCE)
    set(SONDE_BUILD_EMBEDDED OFF CACHE BOOL "" FORCE)
    set(SONDE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SONDE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(SONDE_BUILD_SCRIPTING OFF CACHE BOOL "" FORCE)
    set(SONDE_INSTALL OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/sonde EXCLUDE_FROM_ALL)
    target_link_libraries(myssh PRIVATE Sonde::Widgets)
    target_compile_definitions(myssh PRIVATE MYSSH_ENABLE_MCP)
endif()
