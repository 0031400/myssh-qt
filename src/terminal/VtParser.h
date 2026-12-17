#pragma once

#include "TerminalBuffer.h"

#include <QByteArray>
#include <QString>
#include <functional>
#include <string>
#include <vector>

namespace terminal {

// 增量 VT100/xterm 解析器：把 SSH 收到的任意分片字节流喂给 TerminalBuffer。
// 支持常用 CSI/ESC/OSC、SGR 颜色、备用屏、滚动区域、DSR 响应和 UTF-8（含 CJK 宽字符）。
class VtParser
{
public:
    explicit VtParser(TerminalBuffer &buffer);

    void feed(const QByteArray &data);
    QByteArray takeResponses();

    std::function<void(const QString &)> titleChanged;
    std::function<void()> bell;

private:
    enum class State { Ground, Escape, EscapeCharset, Csi, Osc, OscEscape, Dcs, DcsEscape };

    void feedByte(unsigned char b);
    void handleControl(unsigned char b);
    void decodeUtf8(unsigned char b);
    void printRune(int rune);
    void handleEscape(unsigned char b);
    void handleCsi(unsigned char final);
    void handleMode(bool privateSequence, const std::string &raw, bool enable);
    void handleDeviceStatusReport(bool privateSequence, int mode);
    void finishOsc();
    void respond(const char *text);

    TerminalBuffer &m_buffer;
    std::string m_csi;
    std::vector<unsigned char> m_osc;
    QByteArray m_responses;
    State m_state = State::Ground;
    unsigned char m_utf8Need = 0;
    unsigned int m_utf8Value = 0;
};

} // namespace terminal
