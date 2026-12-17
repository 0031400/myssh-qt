#include "TerminalBuffer.h"

#include <QStringList>
#include <algorithm>

namespace terminal {

namespace {

std::vector<bool> newTabStops(int cols)
{
    std::vector<bool> stops(std::max(1, cols), false);
    for (int i = 8; i < cols; i += 8)
        stops[i] = true;
    return stops;
}

std::vector<Cell> newScreen(int cols, int rows)
{
    return std::vector<Cell>(static_cast<size_t>(std::max(1, cols)) * std::max(1, rows), Cell::blank());
}

Cell blankCell()
{
    return Cell::blank();
}

int parseInt(const QString &s, int fallback)
{
    bool ok = false;
    const int v = s.toInt(&ok);
    return ok ? v : fallback;
}

} // namespace

TerminalBuffer::TerminalBuffer(int cols, int rows)
{
    m_cols = std::max(1, cols);
    m_rows = std::max(1, rows);
    m_main = newScreen(m_cols, m_rows);
    m_alt = newScreen(m_cols, m_rows);
    m_tabStops = newTabStops(m_cols);
    fullReset();
}

void TerminalBuffer::resize(int cols, int rows)
{
    cols = std::max(1, cols);
    rows = std::max(1, rows);
    if (cols == m_cols && rows == m_rows)
        return;

    auto resizeScreen = [&](const std::vector<Cell> &src) {
        std::vector<Cell> dst = newScreen(cols, rows);
        const int copyRows = std::min(m_rows, rows);
        const int copyCols = std::min(m_cols, cols);
        for (int r = 0; r < copyRows; ++r)
            std::copy_n(src.begin() + static_cast<size_t>(r) * m_cols, copyCols,
                        dst.begin() + static_cast<size_t>(r) * cols);
        return dst;
    };
    m_main = resizeScreen(m_main);
    m_alt = resizeScreen(m_alt);
    for (auto &line : m_scrollback) {
        std::vector<Cell> target(cols, Cell::blank());
        std::copy_n(line.begin(), std::min<int>(static_cast<int>(line.size()), cols), target.begin());
        line.swap(target);
    }
    m_cols = cols;
    m_rows = rows;
    m_tabStops = newTabStops(cols);
    m_scrollTop = 0;
    m_scrollBottom = rows - 1;
    m_cursorX = std::clamp(m_cursorX, 0, m_cols - 1);
    m_cursorY = std::clamp(m_cursorY, 0, m_rows - 1);
    m_pendingWrap = false;
}

const Cell *TerminalBuffer::virtualLine(int line) const
{
    if (line < 0)
        return nullptr;
    const int scrollback = scrollbackCount();
    if (line < scrollback)
        return m_scrollback[line].data();
    const int row = line - scrollback;
    if (row >= m_rows)
        return nullptr;
    return active().data() + static_cast<size_t>(row) * m_cols;
}

QString TerminalBuffer::getText(int startLine, int startCol, int endLine, int endCol) const
{
    const int lastLine = virtualLineCount() - 1;
    if (lastLine < 0)
        return {};

    if (startLine > endLine || (startLine == endLine && startCol > endCol)) {
        std::swap(startLine, endLine);
        std::swap(startCol, endCol);
    }
    startLine = std::clamp(startLine, 0, lastLine);
    endLine = std::clamp(endLine, 0, lastLine);
    startCol = std::clamp(startCol, 0, m_cols - 1);
    endCol = std::clamp(endCol, 0, m_cols - 1);

    QString result;
    for (int line = startLine; line <= endLine; ++line) {
        const Cell *cells = virtualLine(line);
        if (!cells) {
            if (line < endLine)
                result.append(QLatin1Char('\n'));
            continue;
        }
        int from = line == startLine ? startCol : 0;
        int to = std::min(line == endLine ? endCol : m_cols - 1, m_cols - 1);
        if (from > 0 && cells[from].isWideContinuation())
            --from;

        QString lineText;
        lineText.reserve(to - from + 1);
        for (int col = from; col <= to; ++col) {
            const Cell &cell = cells[col];
            if (cell.isWideContinuation())
                continue;
            if (cell.rune <= 0) {
                lineText.append(QLatin1Char(' '));
            } else if (cell.rune > 0xFFFF) {
                const uint cp = static_cast<uint>(cell.rune) - 0x10000;
                lineText.append(QChar(static_cast<ushort>(0xD800 + (cp >> 10))));
                lineText.append(QChar(static_cast<ushort>(0xDC00 + (cp & 0x3FF))));
            } else {
                lineText.append(QChar(static_cast<ushort>(cell.rune)));
            }
        }
        int len = lineText.size();
        while (len > 0 && lineText[len - 1] == QLatin1Char(' '))
            --len;
        result.append(lineText.left(len));
        if (line < endLine)
            result.append(QLatin1Char('\n'));
    }
    return result;
}

void TerminalBuffer::print(int rune, int width)
{
    if (width <= 0)
        return;

    if (m_pendingWrap && autoWrap) {
        m_cursorX = 0;
        lineFeed();
    }
    m_pendingWrap = false;

    if (width == 2 && m_cursorX >= m_cols - 1) {
        if (autoWrap) {
            setCell(m_cursorX, m_cursorY, ' ', TermColor::defaultColor(), currentBg, CellNone);
            m_cursorX = 0;
            lineFeed();
        } else {
            width = 1;
        }
    }

    if (insertMode)
        insertChars(width);

    m_lastRune = rune;
    m_lastWidth = width;
    setCell(m_cursorX, m_cursorY, rune, currentFg, currentBg, currentFlags);
    if (width == 2 && m_cursorX + 1 < m_cols)
        setCell(m_cursorX + 1, m_cursorY, Cell::Continuation, currentFg, currentBg, CellNone);

    m_cursorX += width;
    if (m_cursorX >= m_cols) {
        m_cursorX = m_cols - 1;
        m_pendingWrap = autoWrap;
    }
}

void TerminalBuffer::repeatLast(int count)
{
    if (m_lastRune <= 0)
        return;
    count = std::min(count, 65535);
    for (int i = 0; i < count; ++i)
        print(m_lastRune, m_lastWidth);
}

void TerminalBuffer::carriageReturn()
{
    m_cursorX = 0;
    m_pendingWrap = false;
}

void TerminalBuffer::lineFeed()
{
    m_pendingWrap = false;
    if (m_cursorY == m_scrollBottom)
        scrollUp(1);
    else if (m_cursorY < m_rows - 1)
        ++m_cursorY;
}

void TerminalBuffer::reverseIndex()
{
    m_pendingWrap = false;
    if (m_cursorY == m_scrollTop)
        scrollDown(1);
    else if (m_cursorY > 0)
        --m_cursorY;
}

void TerminalBuffer::backspace()
{
    m_pendingWrap = false;
    if (m_cursorX > 0)
        --m_cursorX;
}

void TerminalBuffer::tab()
{
    m_pendingWrap = false;
    int x = m_cursorX + 1;
    while (x < m_cols && !m_tabStops[x])
        ++x;
    m_cursorX = std::min(x, m_cols - 1);
}

void TerminalBuffer::cursorUp(int count)
{
    const int minY = originMode ? m_scrollTop : 0;
    m_cursorY = std::max(minY, m_cursorY - std::max(1, count));
    m_pendingWrap = false;
}

void TerminalBuffer::cursorDown(int count)
{
    const int maxY = originMode ? m_scrollBottom : m_rows - 1;
    m_cursorY = std::min(maxY, m_cursorY + std::max(1, count));
    m_pendingWrap = false;
}

void TerminalBuffer::cursorForward(int count)
{
    m_cursorX = std::min(m_cols - 1, m_cursorX + std::max(1, count));
    m_pendingWrap = false;
}

void TerminalBuffer::cursorBack(int count)
{
    m_cursorX = std::max(0, m_cursorX - std::max(1, count));
    m_pendingWrap = false;
}

void TerminalBuffer::cursorToColumn(int col)
{
    m_cursorX = std::clamp(col, 0, m_cols - 1);
    m_pendingWrap = false;
}

void TerminalBuffer::cursorToRow(int row)
{
    m_cursorY = originMode ? std::clamp(row + m_scrollTop, m_scrollTop, m_scrollBottom)
                           : std::clamp(row, 0, m_rows - 1);
    m_pendingWrap = false;
}

void TerminalBuffer::cursorTo(int col, int row)
{
    if (originMode)
        m_cursorY = std::clamp(row + m_scrollTop, m_scrollTop, m_scrollBottom);
    else
        m_cursorY = std::clamp(row, 0, m_rows - 1);
    m_cursorX = std::clamp(col, 0, m_cols - 1);
    m_pendingWrap = false;
}

void TerminalBuffer::saveCursor()
{
    m_savedX = m_cursorX;
    m_savedY = m_cursorY;
    m_savedPending = m_pendingWrap;
    m_savedFg = currentFg;
    m_savedBg = currentBg;
    m_savedFlags = currentFlags;
}

void TerminalBuffer::restoreCursor()
{
    m_cursorX = std::clamp(m_savedX, 0, m_cols - 1);
    m_cursorY = std::clamp(m_savedY, 0, m_rows - 1);
    m_pendingWrap = m_savedPending;
    currentFg = m_savedFg;
    currentBg = m_savedBg;
    currentFlags = m_savedFlags;
}

void TerminalBuffer::eraseInLine(int mode)
{
    switch (mode) {
    case 0: clearLine(m_cursorY, m_cursorX, m_cols - 1); break;
    case 1: clearLine(m_cursorY, 0, m_cursorX); break;
    default: clearLine(m_cursorY, 0, m_cols - 1); break;
    }
    m_pendingWrap = false;
}

void TerminalBuffer::eraseInDisplay(int mode)
{
    switch (mode) {
    case 0:
        clearLine(m_cursorY, m_cursorX, m_cols - 1);
        for (int r = m_cursorY + 1; r < m_rows; ++r)
            clearLine(r, 0, m_cols - 1);
        break;
    case 1:
        for (int r = 0; r < m_cursorY; ++r)
            clearLine(r, 0, m_cols - 1);
        clearLine(m_cursorY, 0, m_cursorX);
        break;
    case 2:
        for (int r = 0; r < m_rows; ++r)
            clearLine(r, 0, m_cols - 1);
        break;
    case 3:
        m_scrollback.clear();
        break;
    default:
        break;
    }
    m_pendingWrap = false;
}

void TerminalBuffer::fillRow(int row, int from, int count, const Cell &cell)
{
    if (row < 0 || row >= m_rows || count <= 0)
        return;
    from = std::clamp(from, 0, m_cols);
    const int n = std::min(count, m_cols - from);
    Cell *line = linePtr(row);
    for (int i = 0; i < n; ++i)
        line[from + i] = cell;
}

void TerminalBuffer::eraseChars(int count)
{
    count = std::min(std::max(1, count), m_cols - m_cursorX);
    Cell fill = Cell::blank();
    fill.background = currentBg;
    fillRow(m_cursorY, m_cursorX, count, fill);
    m_pendingWrap = false;
}

void TerminalBuffer::insertChars(int count)
{
    count = std::min(std::max(1, count), m_cols - m_cursorX);
    Cell *line = linePtr(m_cursorY);
    if (count < m_cols - m_cursorX) {
        std::move_backward(line + m_cursorX, line + (m_cols - count), line + m_cols);
    }
    Cell fill = Cell::blank();
    fill.background = currentBg;
    for (int i = 0; i < count; ++i)
        line[m_cursorX + i] = fill;
    m_pendingWrap = false;
}

void TerminalBuffer::deleteChars(int count)
{
    count = std::min(std::max(1, count), m_cols - m_cursorX);
    Cell *line = linePtr(m_cursorY);
    if (count < m_cols - m_cursorX)
        std::move(line + m_cursorX + count, line + m_cols, line + m_cursorX);
    Cell fill = Cell::blank();
    fill.background = currentBg;
    for (int i = 0; i < count; ++i)
        line[m_cols - count + i] = fill;
    m_pendingWrap = false;
}

void TerminalBuffer::insertLines(int count)
{
    if (m_cursorY < m_scrollTop || m_cursorY > m_scrollBottom)
        return;
    count = std::min(std::max(1, count), m_scrollBottom - m_cursorY + 1);
    scrollDownInRegion(m_cursorY, count);
    m_cursorX = 0;
    m_pendingWrap = false;
}

void TerminalBuffer::deleteLines(int count)
{
    if (m_cursorY < m_scrollTop || m_cursorY > m_scrollBottom)
        return;
    count = std::min(std::max(1, count), m_scrollBottom - m_cursorY + 1);
    scrollUpInRegion(m_cursorY, count, false);
    m_cursorX = 0;
    m_pendingWrap = false;
}

void TerminalBuffer::scrollUp(int count)
{
    scrollUpInRegion(m_scrollTop, count, !m_altActive && m_scrollTop == 0 && m_scrollBottom == m_rows - 1);
}

void TerminalBuffer::scrollDown(int count)
{
    scrollDownInRegion(m_scrollTop, count);
}

void TerminalBuffer::scrollUpInRegion(int top, int count, bool saveTop)
{
    const int height = m_scrollBottom - top + 1;
    count = std::min(std::max(1, count), height);
    if (count <= 0)
        return;
    const Cell *src = active().data();
    for (int i = 0; i < count; ++i) {
        if (saveTop)
            pushScrollback(std::vector<Cell>(linePtr(top), linePtr(top) + m_cols));
        if (m_scrollBottom > top) {
            std::copy_n(active().begin() + static_cast<size_t>(top + 1) * m_cols,
                        (m_scrollBottom - top) * m_cols,
                        active().begin() + static_cast<size_t>(top) * m_cols);
        }
        std::fill_n(active().begin() + static_cast<size_t>(m_scrollBottom) * m_cols, m_cols, Cell::blank());
    }
    (void)src;
}

void TerminalBuffer::scrollDownInRegion(int top, int count)
{
    const int height = m_scrollBottom - top + 1;
    count = std::min(std::max(1, count), height);
    if (count <= 0)
        return;
    auto &scr = active();
    if (m_scrollBottom > top) {
        const int rowsToMove = m_scrollBottom - top + 1 - count;
        if (rowsToMove > 0)
            std::copy_backward(scr.begin() + static_cast<size_t>(top) * m_cols,
                               scr.begin() + static_cast<size_t>(top + rowsToMove) * m_cols,
                               scr.begin() + static_cast<size_t>(top + rowsToMove + count) * m_cols);
    }
    std::fill_n(scr.begin() + static_cast<size_t>(top) * m_cols, count * m_cols, Cell::blank());
}

void TerminalBuffer::pushScrollback(const std::vector<Cell> &line)
{
    m_scrollback.push_back(line);
    while (static_cast<int>(m_scrollback.size()) > scrollbackLimit)
        m_scrollback.erase(m_scrollback.begin());
}

void TerminalBuffer::setScrollRegion(int top, int bottom)
{
    top = std::clamp(top, 0, m_rows - 1);
    bottom = std::clamp(bottom, 0, m_rows - 1);
    if (top < bottom) {
        m_scrollTop = top;
        m_scrollBottom = bottom;
    } else {
        m_scrollTop = 0;
        m_scrollBottom = m_rows - 1;
    }
    cursorTo(0, 0);
}

void TerminalBuffer::setAlternateScreen(bool enable)
{
    if (enable == m_altActive)
        return;
    if (enable) {
        m_altSavedX = m_cursorX;
        m_altSavedY = m_cursorY;
        m_altSavedPending = m_pendingWrap;
        m_altSavedFg = currentFg;
        m_altSavedBg = currentBg;
        m_altSavedFlags = currentFlags;
        m_altActive = true;
        std::fill(m_alt.begin(), m_alt.end(), Cell::blank());
        m_cursorX = 0;
        m_cursorY = 0;
    } else {
        m_altActive = false;
        m_cursorX = std::clamp(m_altSavedX, 0, m_cols - 1);
        m_cursorY = std::clamp(m_altSavedY, 0, m_rows - 1);
        m_pendingWrap = m_altSavedPending;
        currentFg = m_altSavedFg;
        currentBg = m_altSavedBg;
        currentFlags = m_altSavedFlags;
    }
    m_scrollTop = 0;
    m_scrollBottom = m_rows - 1;
    m_pendingWrap = false;
}

void TerminalBuffer::setTabStop()
{
    if (m_cursorX >= 0 && m_cursorX < m_cols)
        m_tabStops[m_cursorX] = true;
}

void TerminalBuffer::clearTabStops(int mode)
{
    if (mode == 3)
        std::fill(m_tabStops.begin(), m_tabStops.end(), false);
    else if (mode == 0 && m_cursorX >= 0 && m_cursorX < m_cols)
        m_tabStops[m_cursorX] = false;
}

void TerminalBuffer::fullReset()
{
    std::fill(m_main.begin(), m_main.end(), Cell::blank());
    std::fill(m_alt.begin(), m_alt.end(), Cell::blank());
    m_scrollback.clear();
    m_altActive = false;
    m_cursorX = 0;
    m_cursorY = 0;
    m_pendingWrap = false;
    cursorVisible = true;
    m_scrollTop = 0;
    m_scrollBottom = m_rows - 1;
    autoWrap = true;
    originMode = false;
    insertMode = false;
    appCursorKeys = false;
    bracketedPaste = false;
    currentFg = TermColor::defaultColor();
    currentBg = TermColor::defaultColor();
    currentFlags = CellNone;
    m_tabStops = newTabStops(m_cols);
    title.clear();
    m_lastRune = 0;
    m_lastWidth = 1;
    m_savedX = m_savedY = 0;
    m_savedPending = false;
    m_savedFg = m_savedBg = TermColor::defaultColor();
    m_savedFlags = CellNone;
}

void TerminalBuffer::resetAttributes()
{
    currentFg = TermColor::defaultColor();
    currentBg = TermColor::defaultColor();
    currentFlags = CellNone;
}

void TerminalBuffer::sgr(const QString &parameters)
{
    if (parameters.isEmpty()) {
        resetAttributes();
        return;
    }
    const QStringList parts = parameters.split(QLatin1Char(';'));
    for (int i = 0; i < parts.size(); ++i) {
        const QString &token = parts[i];
        if (token.isEmpty()) {
            resetAttributes();
            continue;
        }
        if (token.contains(QLatin1Char(':'))) {
            applyColonSgr(token);
            continue;
        }
        bool ok = false;
        const int value = token.toInt(&ok);
        if (!ok)
            continue;
        switch (value) {
        case 0: resetAttributes(); break;
        case 1: currentFlags |= CellBold; break;
        case 2: currentFlags |= CellDim; break;
        case 3: currentFlags |= CellItalic; break;
        case 4: currentFlags |= CellUnderline; break;
        case 5: case 6: currentFlags |= CellBlink; break;
        case 7: currentFlags |= CellReverse; break;
        case 8: currentFlags |= CellHidden; break;
        case 9: currentFlags |= CellStrike; break;
        case 21: case 22: currentFlags &= static_cast<unsigned short>(~(CellBold | CellDim)); break;
        case 23: currentFlags &= static_cast<unsigned short>(~CellItalic); break;
        case 24: currentFlags &= static_cast<unsigned short>(~CellUnderline); break;
        case 25: currentFlags &= static_cast<unsigned short>(~CellBlink); break;
        case 27: currentFlags &= static_cast<unsigned short>(~CellReverse); break;
        case 28: currentFlags &= static_cast<unsigned short>(~CellHidden); break;
        case 29: currentFlags &= static_cast<unsigned short>(~CellStrike); break;
        case 39: currentFg = TermColor::defaultColor(); break;
        case 49: currentBg = TermColor::defaultColor(); break;
        case 38: i = applyExtendedColor(parts, i, true); break;
        case 48: i = applyExtendedColor(parts, i, false); break;
        default:
            if (value >= 30 && value <= 37) currentFg = TermColor::indexed(static_cast<unsigned char>(value - 30));
            else if (value >= 40 && value <= 47) currentBg = TermColor::indexed(static_cast<unsigned char>(value - 40));
            else if (value >= 90 && value <= 97) currentFg = TermColor::indexed(static_cast<unsigned char>(value - 90 + 8));
            else if (value >= 100 && value <= 107) currentBg = TermColor::indexed(static_cast<unsigned char>(value - 100 + 8));
            break;
        }
    }
}

int TerminalBuffer::applyExtendedColor(const QStringList &parts, int index, bool foreground)
{
    if (index + 1 >= parts.size())
        return index;
    const int mode = parseInt(parts[index + 1], 0);
    if (mode == 5) {
        if (index + 2 >= parts.size())
            return index + 1;
        const auto idx = static_cast<unsigned char>(std::clamp(parseInt(parts[index + 2], 0), 0, 255));
        if (foreground) currentFg = TermColor::indexed(idx);
        else currentBg = TermColor::indexed(idx);
        return index + 2;
    }
    if (mode == 2) {
        if (index + 4 >= parts.size())
            return index + 1;
        const auto r = static_cast<unsigned char>(std::clamp(parseInt(parts[index + 2], 0), 0, 255));
        const auto g = static_cast<unsigned char>(std::clamp(parseInt(parts[index + 3], 0), 0, 255));
        const auto b = static_cast<unsigned char>(std::clamp(parseInt(parts[index + 4], 0), 0, 255));
        if (foreground) currentFg = TermColor::rgb(r, g, b);
        else currentBg = TermColor::rgb(r, g, b);
        return index + 4;
    }
    return index + 1;
}

void TerminalBuffer::applyColonSgr(const QString &token)
{
    const QStringList sub = token.split(QLatin1Char(':'));
    if (sub.isEmpty())
        return;
    const int head = parseInt(sub[0], -1);
    if (head != 38 && head != 48)
        return;
    const bool foreground = head == 38;
    const int mode = sub.size() > 1 ? parseInt(sub[1], 0) : 0;
    if (mode == 5 && sub.size() >= 3) {
        const auto idx = static_cast<unsigned char>(std::clamp(parseInt(sub[2], 0), 0, 255));
        if (foreground) currentFg = TermColor::indexed(idx);
        else currentBg = TermColor::indexed(idx);
    } else if (mode == 2 && sub.size() >= 5) {
        const int offset = sub.size() >= 6 ? 3 : 2;
        if (sub.size() >= offset + 3) {
            const auto r = static_cast<unsigned char>(std::clamp(parseInt(sub[offset], 0), 0, 255));
            const auto g = static_cast<unsigned char>(std::clamp(parseInt(sub[offset + 1], 0), 0, 255));
            const auto b = static_cast<unsigned char>(std::clamp(parseInt(sub[offset + 2], 0), 0, 255));
            if (foreground) currentFg = TermColor::rgb(r, g, b);
            else currentBg = TermColor::rgb(r, g, b);
        }
    }
}

void TerminalBuffer::setCell(int x, int y, int rune, TermColor fg, TermColor bg, unsigned short flags)
{
    if (x < 0 || x >= m_cols || y < 0 || y >= m_rows)
        return;
    Cell &c = linePtr(y)[x];
    c.rune = rune;
    c.foreground = fg;
    c.background = bg;
    c.flags = flags;
}

void TerminalBuffer::clearLine(int row, int from, int to)
{
    if (row < 0 || row >= m_rows)
        return;
    from = std::max(0, from);
    to = std::min(m_cols - 1, to);
    if (from > to)
        return;
    Cell fill = Cell::blank();
    fill.background = currentBg;
    fillRow(row, from, to - from + 1, fill);
}

} // namespace terminal
