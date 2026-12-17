#include "VtParser.h"
#include "UnicodeWidth.h"

#include <QStringList>

namespace terminal {

VtParser::VtParser(TerminalBuffer &buffer)
    : m_buffer(buffer)
{
}

void VtParser::feed(const QByteArray &data)
{
    for (char ch : data)
        feedByte(static_cast<unsigned char>(ch));
}

QByteArray VtParser::takeResponses()
{
    QByteArray r;
    r.swap(m_responses);
    return r;
}

void VtParser::feedByte(unsigned char b)
{
    switch (m_state) {
    case State::Ground:
        if (b < 0x20)
            handleControl(b);
        else if (b != 0x7F)
            decodeUtf8(b);
        return;

    case State::Escape:
        handleEscape(b);
        return;

    case State::EscapeCharset:
        m_state = State::Ground;
        return;

    case State::Csi:
        if (b >= 0x20 && b <= 0x3F) {
            m_csi.push_back(static_cast<char>(b));
        } else if (b >= 0x40 && b <= 0x7E) {
            handleCsi(b);
            m_state = State::Ground;
        } else if (b < 0x20) {
            handleControl(b);
        } else if (b != 0x7F) {
            m_state = State::Ground;
        }
        return;

    case State::Osc:
        if (b == 0x07) {
            finishOsc();
        } else if (b == 0x1B) {
            m_state = State::OscEscape;
        } else {
            m_osc.push_back(b);
        }
        return;

    case State::OscEscape:
        if (b == '\\') {
            finishOsc();
        } else {
            m_osc.push_back(0x1B);
            m_osc.push_back(b);
            m_state = State::Osc;
        }
        return;

    case State::Dcs:
        if (b == 0x1B)
            m_state = State::DcsEscape;
        return;

    case State::DcsEscape:
        m_state = b == '\\' ? State::Ground : State::Dcs;
        return;
    }
}

void VtParser::handleControl(unsigned char b)
{
    switch (b) {
    case 0x07: if (bell) bell(); break;
    case 0x08: m_buffer.backspace(); break;
    case 0x09: m_buffer.tab(); break;
    case 0x0A:
    case 0x0B:
    case 0x0C: m_buffer.lineFeed(); break;
    case 0x0D: m_buffer.carriageReturn(); break;
    case 0x1B: m_state = State::Escape; break;
    default: break;
    }
}

void VtParser::decodeUtf8(unsigned char b)
{
    if (m_utf8Need > 0) {
        if ((b & 0xC0) == 0x80) {
            m_utf8Value = (m_utf8Value << 6) | (b & 0x3F);
            if (--m_utf8Need == 0)
                printRune(static_cast<int>(m_utf8Value));
            return;
        }
        m_utf8Need = 0;
    }

    if (b < 0x80) {
        printRune(b);
    } else if ((b & 0xE0) == 0xC0) {
        m_utf8Value = b & 0x1F;
        m_utf8Need = 1;
    } else if ((b & 0xF0) == 0xE0) {
        m_utf8Value = b & 0x0F;
        m_utf8Need = 2;
    } else if ((b & 0xF8) == 0xF0) {
        m_utf8Value = b & 0x07;
        m_utf8Need = 3;
    }
}

void VtParser::printRune(int rune)
{
    if (rune <= 0 || rune > 0x10FFFF)
        return;
    const int width = UnicodeWidth::runeWidth(rune);
    if (width <= 0)
        return; // 组合字符/零宽字符暂不渲染
    m_buffer.print(rune, width);
}

void VtParser::handleEscape(unsigned char b)
{
    m_state = State::Ground;
    switch (static_cast<char>(b)) {
    case '[':
        m_csi.clear();
        m_state = State::Csi;
        break;
    case ']':
        m_osc.clear();
        m_state = State::Osc;
        break;
    case 'P': case 'X': case '^': case '_':
        m_state = State::Dcs;
        break;
    case '7': m_buffer.saveCursor(); break;
    case '8': m_buffer.restoreCursor(); break;
    case 'D': m_buffer.lineFeed(); break;
    case 'M': m_buffer.reverseIndex(); break;
    case 'E':
        m_buffer.carriageReturn();
        m_buffer.lineFeed();
        break;
    case 'H': m_buffer.setTabStop(); break;
    case 'c': m_buffer.fullReset(); break;
    case 'Z': respond("\x1b[?1;2c"); break;
    case '(': case ')': case '*': case '+': case '-': case '.': case '/': case '#': case 'N': case 'O':
        m_state = State::EscapeCharset;
        break;
    default:
        break;
    }
}

void VtParser::handleCsi(unsigned char final)
{
    std::string raw = m_csi;
    const bool privateSequence = !raw.empty() && (raw[0] == '?' || raw[0] == '>' || raw[0] == '=');
    if (privateSequence)
        raw.erase(raw.begin());

    QStringList parts;
    if (!raw.empty())
        parts = QString::fromLatin1(raw.c_str(), static_cast<int>(raw.size())).split(QLatin1Char(';'));

    auto param = [&](int index, int fallback) {
        if (index < parts.size()) {
            bool ok = false;
            const int v = parts[index].toInt(&ok);
            if (ok && v >= 0)
                return v;
        }
        return fallback;
    };
    auto count = [&]() { return std::max(1, param(0, 1)); };

    switch (static_cast<char>(final)) {
    case '@': m_buffer.insertChars(count()); break;
    case 'A': m_buffer.cursorUp(count()); break;
    case 'B': case 'e': m_buffer.cursorDown(count()); break;
    case 'C': case 'a': m_buffer.cursorForward(count()); break;
    case 'D': m_buffer.cursorBack(count()); break;
    case 'E': m_buffer.cursorDown(count()); m_buffer.carriageReturn(); break;
    case 'F': m_buffer.cursorUp(count()); m_buffer.carriageReturn(); break;
    case 'G': case '`': m_buffer.cursorToColumn(param(0, 1) - 1); break;
    case 'd': m_buffer.cursorToRow(param(0, 1) - 1); break;
    case 'H': case 'f': m_buffer.cursorTo(param(1, 1) - 1, param(0, 1) - 1); break;
    case 'J': m_buffer.eraseInDisplay(param(0, 0)); break;
    case 'K': m_buffer.eraseInLine(param(0, 0)); break;
    case 'L': m_buffer.insertLines(count()); break;
    case 'M': m_buffer.deleteLines(count()); break;
    case 'P': m_buffer.deleteChars(count()); break;
    case 'S': m_buffer.scrollUp(count()); break;
    case 'T': m_buffer.scrollDown(count()); break;
    case 'X': m_buffer.eraseChars(count()); break;
    case 'b': m_buffer.repeatLast(count()); break;
    case 'g': m_buffer.clearTabStops(param(0, 0)); break;
    case 'm': m_buffer.sgr(QString::fromLatin1(raw.c_str(), static_cast<int>(raw.size()))); break;
    case 'r': m_buffer.setScrollRegion(param(0, 1) - 1, param(1, m_buffer.rows()) - 1); break;
    case 's': m_buffer.saveCursor(); break;
    case 'u': m_buffer.restoreCursor(); break;
    case 'h': handleMode(privateSequence, raw, true); break;
    case 'l': handleMode(privateSequence, raw, false); break;
    case 'n': handleDeviceStatusReport(privateSequence, param(0, 0)); break;
    case 'c':
        if (privateSequence) respond("\x1b[>0;10;1c");
        else respond("\x1b[?62;22c");
        break;
    default:
        break;
    }
}

void VtParser::handleMode(bool privateSequence, const std::string &raw, bool enable)
{
    if (raw.empty())
        return;
    const QStringList tokens = QString::fromLatin1(raw.c_str(), static_cast<int>(raw.size())).split(QLatin1Char(';'));
    for (const QString &token : tokens) {
        bool ok = false;
        const int mode = token.toInt(&ok);
        if (!ok)
            continue;
        if (privateSequence) {
            switch (mode) {
            case 1: m_buffer.appCursorKeys = enable; break;
            case 6:
                m_buffer.originMode = enable;
                m_buffer.cursorTo(0, 0);
                break;
            case 7: m_buffer.autoWrap = enable; break;
            case 25: m_buffer.cursorVisible = enable; break;
            case 47:
            case 1047:
            case 1049: m_buffer.setAlternateScreen(enable); break;
            case 2004: m_buffer.bracketedPaste = enable; break;
            // 鼠标上报模式暂不支持，但正确忽略
            case 1000: case 1002: case 1003: case 1005: case 1006: case 1015: break;
            default: break;
            }
        } else {
            if (mode == 4)
                m_buffer.insertMode = enable;
        }
    }
}

void VtParser::handleDeviceStatusReport(bool privateSequence, int mode)
{
    switch (mode) {
    case 5:
        respond("\x1b[0n");
        break;
    case 6: {
        const QByteArray prefix = privateSequence ? "\x1b[?" : "\x1b[";
        respond((prefix + QByteArray::number(m_buffer.cursorY() + 1) + ";"
                 + QByteArray::number(m_buffer.cursorX() + 1) + "R").constData());
        break;
    }
    default:
        break;
    }
}

void VtParser::finishOsc()
{
    m_state = State::Ground;
    if (!m_osc.empty()) {
        const QByteArray bytes(reinterpret_cast<const char *>(m_osc.data()), static_cast<int>(m_osc.size()));
        m_osc.clear();
        const QString seq = QString::fromUtf8(bytes);
        if (seq.startsWith(QLatin1String("0;")) || seq.startsWith(QLatin1String("2;"))) {
            const QString t = seq.mid(2);
            if (m_buffer.title != t) {
                m_buffer.title = t;
                if (titleChanged)
                    titleChanged(t);
            }
        }
    }
}

void VtParser::respond(const char *text)
{
    m_responses.append(text);
}

} // namespace terminal
