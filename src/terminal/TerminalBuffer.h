#pragma once

#include <QString>
#include <vector>

namespace terminal {

enum ColorKind : unsigned char { ColorDefault = 0, ColorIndexed = 1, ColorRgb = 2 };

struct TermColor {
    unsigned char kind = ColorDefault;
    unsigned char r = 0, g = 0, b = 0;

    static TermColor defaultColor() { return {}; }
    static TermColor indexed(unsigned char i) { return { ColorIndexed, i, 0, 0 }; }
    static TermColor rgb(unsigned char rr, unsigned char gg, unsigned char bb) { return { ColorRgb, rr, gg, bb }; }
    bool isDefault() const { return kind == ColorDefault; }
    bool operator==(const TermColor &o) const { return kind == o.kind && r == o.r && g == o.g && b == o.b; }
};

enum CellFlags : unsigned short {
    CellNone = 0,
    CellBold = 1 << 0,
    CellDim = 1 << 1,
    CellItalic = 1 << 2,
    CellUnderline = 1 << 3,
    CellBlink = 1 << 4,
    CellReverse = 1 << 5,
    CellHidden = 1 << 6,
    CellStrike = 1 << 7,
    CellWideContinuation = 1 << 8,
};

// 屏幕上的一个字符格。宽字符占两格，第二格 rune = -1。
struct Cell {
    static constexpr int Continuation = -1;
    int rune = ' ';
    TermColor foreground;
    TermColor background;
    unsigned short flags = CellNone;

    bool isWideContinuation() const { return rune == Continuation; }
    static Cell blank() { return Cell{}; }
};

// 终端屏幕模型：主/备用屏、游标、滚动区域、滚动回看历史和当前 SGR 属性。
class TerminalBuffer
{
public:
    TerminalBuffer(int cols, int rows);

    int cols() const { return m_cols; }
    int rows() const { return m_rows; }
    void resize(int cols, int rows);

    int scrollbackLimit = 2000;
    int scrollbackCount() const { return static_cast<int>(m_scrollback.size()); }
    bool altScreenActive() const { return m_altActive; }

    int cursorX() const { return m_cursorX; }
    int cursorY() const { return m_cursorY; }
    bool pendingWrap() const { return m_pendingWrap; }
    bool cursorVisible = true;
    int scrollTop() const { return m_scrollTop; }
    int scrollBottom() const { return m_scrollBottom; }
    bool autoWrap = true;
    bool originMode = false;
    bool insertMode = false;
    bool appCursorKeys = false;
    bool bracketedPaste = false;
    QString title;

    TermColor currentFg;
    TermColor currentBg;
    unsigned short currentFlags = CellNone;

    int virtualLineCount() const { return scrollbackCount() + m_rows; }

    // 取“回看历史 + 当前屏幕”的绝对行；越界返回 nullptr。行内有效宽度为 cols()。
    const Cell *virtualLine(int line) const;

    // 取选区文本（起止行列都包含），行间用 '\n'，行尾空白去掉。
    QString getText(int startLine, int startCol, int endLine, int endCol) const;

    // 输出
    void print(int rune, int width);
    void repeatLast(int count);
    void carriageReturn();
    void lineFeed();
    void reverseIndex();
    void backspace();
    void tab();

    // 光标移动
    void cursorUp(int count);
    void cursorDown(int count);
    void cursorForward(int count);
    void cursorBack(int count);
    void cursorToColumn(int col);
    void cursorToRow(int row);
    void cursorTo(int col, int row);
    void saveCursor();
    void restoreCursor();

    // 擦除 / 插入 / 删除
    void eraseInLine(int mode);
    void eraseInDisplay(int mode);
    void eraseChars(int count);
    void insertChars(int count);
    void deleteChars(int count);
    void insertLines(int count);
    void deleteLines(int count);

    // 滚动
    void scrollUp(int count);
    void scrollDown(int count);
    void setScrollRegion(int top, int bottom);

    // 模式
    void setAlternateScreen(bool enable);
    void setTabStop();
    void clearTabStops(int mode);
    void fullReset();
    void sgr(const QString &parameters);

private:
    std::vector<Cell> &active() { return m_altActive ? m_alt : m_main; }
    const std::vector<Cell> &active() const { return m_altActive ? m_alt : m_main; }
    Cell *linePtr(int row) { return active().data() + row * m_cols; }
    const Cell *linePtr(int row) const { return active().data() + row * m_cols; }

    void scrollUpInRegion(int top, int count, bool saveTop);
    void scrollDownInRegion(int top, int count);
    void pushScrollback(const std::vector<Cell> &line);
    void setCell(int x, int y, int rune, TermColor fg, TermColor bg, unsigned short flags);
    void clearLine(int row, int from, int to);
    void resetAttributes();
    int applyExtendedColor(const QStringList &parts, int index, bool foreground);
    void applyColonSgr(const QString &token);
    void fillRow(int row, int from, int count, const Cell &cell);

    int m_cols = 80;
    int m_rows = 24;
    std::vector<Cell> m_main;
    std::vector<Cell> m_alt;
    bool m_altActive = false;
    std::vector<std::vector<Cell>> m_scrollback;
    std::vector<bool> m_tabStops;

    int m_cursorX = 0;
    int m_cursorY = 0;
    bool m_pendingWrap = false;
    int m_scrollTop = 0;
    int m_scrollBottom = 23;

    int m_savedX = 0, m_savedY = 0;
    bool m_savedPending = false;
    TermColor m_savedFg, m_savedBg;
    unsigned short m_savedFlags = CellNone;

    int m_altSavedX = 0, m_altSavedY = 0;
    bool m_altSavedPending = false;
    TermColor m_altSavedFg, m_altSavedBg;
    unsigned short m_altSavedFlags = CellNone;

    int m_lastRune = 0;
    int m_lastWidth = 1;
};

} // namespace terminal
