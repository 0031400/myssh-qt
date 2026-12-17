#include "TerminalWidget.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFontMetricsF>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QStringList>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

using namespace terminal;

namespace {

const QColor kDefaultFg(0xD4, 0xD4, 0xD4);
const QColor kDefaultBg(0x10, 0x10, 0x14);
const QColor kCursorColor(0xD4, 0xD4, 0xD4);
const QColor kCursorTextColor(0x10, 0x10, 0x14);
const QColor kSelectionColor(0x3B, 0x6F, 0xD4);

const QColor kAnsi16[16] = {
    QColor(0x00, 0x00, 0x00), QColor(0xcd, 0x31, 0x31), QColor(0x0d, 0xbc, 0x79), QColor(0xe5, 0xe5, 0x10),
    QColor(0x24, 0x72, 0xc8), QColor(0xbc, 0x3f, 0xbc), QColor(0x11, 0xa8, 0xcd), QColor(0xe5, 0xe5, 0xe5),
    QColor(0x66, 0x66, 0x66), QColor(0xf1, 0x4c, 0x4c), QColor(0x23, 0xd1, 0x8b), QColor(0xf5, 0xf5, 0x43),
    QColor(0x3b, 0x8e, 0xea), QColor(0xd6, 0x70, 0xd6), QColor(0x29, 0xb8, 0xdb), QColor(0xe5, 0xe5, 0xe5),
};

QColor indexedColor(int index)
{
    index = std::clamp(index, 0, 255);
    if (index < 16)
        return kAnsi16[index];
    if (index < 232) {
        const int i = index - 16;
        static const int levels[6] = { 0, 95, 135, 175, 215, 255 };
        return QColor(levels[i / 36], levels[(i / 6) % 6], levels[i % 6]);
    }
    const int gray = 8 + (index - 232) * 10;
    return QColor(gray, gray, gray);
}

QColor blend(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t,
                            a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

QString codePointToString(uint cp)
{
    if (cp <= 0xFFFF)
        return QString(QChar(static_cast<ushort>(cp)));
    cp -= 0x10000;
    const QChar chars[2] = {
        QChar(static_cast<ushort>(0xD800 + (cp >> 10))),
        QChar(static_cast<ushort>(0xDC00 + (cp & 0x3FF)))
    };
    return QString(chars, 2);
}

} // namespace

TerminalWidget::TerminalWidget(QWidget *parent)
    : QWidget(parent)
    , m_buffer(80, 24)
    , m_parser(m_buffer)
{
    setObjectName(QStringLiteral("terminal"));
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_InputMethodEnabled, true);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setMinimumSize(320, 180);
    setCursor(Qt::IBeamCursor);

    m_baseFont.setFamilies({ QStringLiteral("Cascadia Mono"), QStringLiteral("Consolas"),
                             QStringLiteral("DejaVu Sans Mono"), QStringLiteral("Courier New") });
    m_baseFont.setStyleHint(QFont::Monospace);
    m_baseFont.setFixedPitch(true);
    m_baseFont.setPixelSize(15);
    m_boldFont = m_baseFont;
    m_boldFont.setBold(true);
    m_italicFont = m_baseFont;
    m_italicFont.setItalic(true);
    m_boldItalicFont = m_boldFont;
    m_boldItalicFont.setItalic(true);

    const QFontMetricsF fm(m_baseFont);
    m_cellWidth = std::ceil(fm.horizontalAdvance(QLatin1Char('M')));
    if (m_cellWidth < 6)
        m_cellWidth = 8;
    m_cellHeight = std::ceil(fm.height());
    if (m_cellHeight < 12)
        m_cellHeight = 18;

    m_scrollBar = new QScrollBar(Qt::Vertical, this);
    m_scrollBar->setSingleStep(1);
    connect(m_scrollBar, &QScrollBar::valueChanged, this, [this](int value) {
        const int sb = m_buffer.scrollbackCount();
        m_viewOffset = std::clamp(sb - value, 0, sb);
        update();
    });

    m_flushTimer.setSingleShot(true);
    m_flushTimer.setInterval(8);
    connect(&m_flushTimer, &QTimer::timeout, this, &TerminalWidget::flushPending);

    m_blinkTimer.setInterval(530);
    connect(&m_blinkTimer, &QTimer::timeout, this, [this] {
        if (hasFocus()) {
            m_cursorOn = !m_cursorOn;
            update();
        }
    });
    m_blinkTimer.start();

    m_scrollTimer.setInterval(50);
    connect(&m_scrollTimer, &QTimer::timeout, this, &TerminalWidget::autoScrollTick);

    m_parser.titleChanged = [this](const QString &title) { emit titleChanged(title); };
}

QString TerminalWidget::screenText() const
{
    const int scrollback = m_buffer.scrollbackCount();
    const int first = scrollback - m_viewOffset;
    return m_buffer.getText(first, 0, first + m_buffer.rows() - 1, m_buffer.cols() - 1);
}

QString TerminalWidget::tailText() const
{
    // 最后若干行非空内容（供调试工具/Sonde 读取时避免过长被截断）
    QStringList lines;
    const int last = m_buffer.virtualLineCount() - 1;
    for (int line = last; line >= 0 && lines.size() < 3; --line) {
        const QString text = m_buffer.getText(line, 0, line, m_buffer.cols() - 1).trimmed();
        if (!text.isEmpty())
            lines.prepend(text.left(60));
    }
    return lines.join(QLatin1Char('\n'));
}

void TerminalWidget::enqueueOutput(const QByteArray &data)
{
    if (data.isEmpty())
        return;
    m_pending.append(data);
    if (!m_flushTimer.isActive())
        m_flushTimer.start();
}

void TerminalWidget::flushPending()
{
    if (m_pending.isEmpty())
        return;
    const QByteArray data = std::move(m_pending);
    m_pending.clear();
    const int sbBefore = m_buffer.scrollbackCount();
    m_parser.feed(data);
    const QByteArray responses = m_parser.takeResponses();
    if (!responses.isEmpty())
        emit output(responses);
    const int delta = m_buffer.scrollbackCount() - sbBefore;
    if (delta > 0 && m_viewOffset > 0)
        m_viewOffset = std::min(m_buffer.scrollbackCount(), m_viewOffset + delta);
    updateScrollBar();
    update();
}

void TerminalWidget::updateScrollBar()
{
    const QSignalBlocker blocker(m_scrollBar);
    const int sb = m_buffer.scrollbackCount();
    m_viewOffset = std::clamp(m_viewOffset, 0, sb);
    m_scrollBar->setRange(0, sb);
    m_scrollBar->setPageStep(m_buffer.rows());
    m_scrollBar->setValue(sb - m_viewOffset);
    m_scrollBar->setVisible(sb > 0);
}

void TerminalWidget::updateGridSize()
{
    const int availW = static_cast<int>(width() - m_scrollBarWidth - m_padX * 2);
    const int availH = static_cast<int>(height() - m_padY * 2);
    const int newCols = std::max(1, static_cast<int>(std::floor(availW / m_cellWidth)));
    const int newRows = std::max(1, static_cast<int>(std::floor(availH / m_cellHeight)));
    if (newCols != m_buffer.cols() || newRows != m_buffer.rows()) {
        m_buffer.resize(newCols, newRows);
        m_viewOffset = std::clamp(m_viewOffset, 0, m_buffer.scrollbackCount());
        updateScrollBar();
        emit resized(newCols, newRows);
    }
}

void TerminalWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    m_scrollBar->setGeometry(width() - m_scrollBarWidth, 0, m_scrollBarWidth, height());
    updateGridSize();
}

double TerminalWidget::baselineForRow(int row) const
{
    const QFontMetricsF fm(m_baseFont);
    return m_padY + row * m_cellHeight + (m_cellHeight - fm.height()) / 2.0 + fm.ascent();
}

QColor TerminalWidget::resolveColor(const TermColor &spec, bool foreground, unsigned short flags,
                                    const QColor &defaultColor) const
{
    if (spec.kind == ColorRgb)
        return QColor(spec.r, spec.g, spec.b);
    if (spec.kind == ColorIndexed) {
        int idx = spec.r;
        if (foreground && (flags & CellBold) && idx < 8)
            idx += 8;
        return indexedColor(idx);
    }
    return defaultColor;
}

TerminalWidget::Style TerminalWidget::resolveStyle(const Cell &cell, bool selected, bool cursorFilled) const
{
    Style st;
    st.fg = resolveColor(cell.foreground, true, cell.flags, kDefaultFg);
    st.bg = resolveColor(cell.background, false, cell.flags, kDefaultBg);
    st.bold = (cell.flags & CellBold) != 0;
    st.italic = (cell.flags & CellItalic) != 0;
    st.underline = (cell.flags & CellUnderline) != 0;
    st.strike = (cell.flags & CellStrike) != 0;
    st.hidden = (cell.flags & CellHidden) != 0;
    if (cell.flags & CellReverse)
        std::swap(st.fg, st.bg);
    if (cell.flags & CellDim)
        st.fg = blend(st.fg, st.bg, 0.5);
    if (st.hidden)
        st.fg = st.bg;
    if (selected) {
        st.bg = blend(st.bg, kSelectionColor, 0.45);
        st.selected = true;
    }
    if (cursorFilled) {
        st.fg = kCursorTextColor;
        st.bg = kCursorColor;
        st.cursor = true;
        st.hidden = false;
    }
    return st;
}

QFont TerminalWidget::fontFor(bool bold, bool italic) const
{
    if (bold && italic) return m_boldItalicFont;
    if (bold) return m_boldFont;
    if (italic) return m_italicFont;
    return m_baseFont;
}

void TerminalWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), kDefaultBg);

    int selSL = 0, selSC = 0, selEL = 0, selEC = 0;
    const bool hasSel = selectionOrdered(selSL, selSC, selEL, selEC);
    const int scrollback = m_buffer.scrollbackCount();
    const int cols = m_buffer.cols();
    const int rows = m_buffer.rows();
    const int cursorX = m_buffer.cursorX();
    const int cursorY = m_buffer.cursorY();
    const bool cursorBlinkOn = m_cursorOn && hasFocus();

    for (int row = 0; row < rows; ++row) {
        const int vline = scrollback - m_viewOffset + row;
        const Cell *cells = m_buffer.virtualLine(vline);
        if (!cells)
            continue;
        const double y = m_padY + row * m_cellHeight;
        const double baseline = baselineForRow(row);

        int col = 0;
        while (col < cols) {
            const Cell &cell = cells[col];
            if (cell.isWideContinuation()) {
                ++col;
                continue;
            }
            const bool wide = (col + 1 < cols && cells[col + 1].isWideContinuation());
            const bool cursorHere = (m_viewOffset == 0 && row == cursorY && col == cursorX);
            const bool cursorFilled = cursorHere && cursorBlinkOn && m_buffer.cursorVisible;
            const bool selectedHere = hasSel && vline >= selSL && vline <= selEL
                && col >= (vline == selSL ? selSC : 0) && col <= (vline == selEL ? selEC : cols - 1);

            if (wide) {
                Style st = resolveStyle(cell, selectedHere, cursorFilled);
                const double x = m_padX + col * m_cellWidth;
                p.fillRect(QRectF(x, y, m_cellWidth * 2, m_cellHeight), st.bg);
                if (!st.hidden) {
                    p.setFont(fontFor(st.bold, st.italic));
                    p.setPen(st.fg);
                    const QString ch = codePointToString(static_cast<uint>(cell.rune));
                    const double adv = QFontMetricsF(fontFor(st.bold, st.italic)).horizontalAdvance(ch);
                    p.drawText(QPointF(x + (m_cellWidth * 2 - adv) / 2.0, baseline), ch);
                }
                if (st.underline) {
                    p.setPen(st.fg);
                    p.drawLine(QPointF(x, y + m_cellHeight - 2), QPointF(x + m_cellWidth * 2, y + m_cellHeight - 2));
                }
                if (st.strike) {
                    p.setPen(st.fg);
                    p.drawLine(QPointF(x, y + m_cellHeight / 2), QPointF(x + m_cellWidth * 2, y + m_cellHeight / 2));
                }
                col += 2;
                continue;
            }

            // 合并连续、同样式的窄字符画背景；字形按单元格位置逐个绘制，
            // 保证字形步进与网格（选区、光标、鼠标命中）严格对齐，不会因字体
            // 实际 advance 与单元格宽度有小数差而累积偏移。
            const Style runStyle = resolveStyle(cell, selectedHere, cursorFilled);
            const int startCol = col;
            while (col < cols) {
                const Cell &c = cells[col];
                if (c.isWideContinuation())
                    break;
                if (col + 1 < cols && cells[col + 1].isWideContinuation())
                    break;
                const bool cur = (m_viewOffset == 0 && row == cursorY && col == cursorX);
                const bool sel = hasSel && vline >= selSL && vline <= selEL
                    && col >= (vline == selSL ? selSC : 0) && col <= (vline == selEL ? selEC : cols - 1);
                const bool curFill = cur && cursorBlinkOn && m_buffer.cursorVisible;
                const Style s2 = resolveStyle(c, sel, curFill);
                if (s2 != runStyle)
                    break;
                ++col;
            }
            const double x = m_padX + startCol * m_cellWidth;
            const double w = (col - startCol) * m_cellWidth;
            p.fillRect(QRectF(x, y, w, m_cellHeight), runStyle.bg);
            if (!runStyle.hidden) {
                p.setFont(fontFor(runStyle.bold, runStyle.italic));
                p.setPen(runStyle.fg);
                for (int c = startCol; c < col; ++c) {
                    int cp = cells[c].rune <= 0 ? ' ' : cells[c].rune;
                    if (cp == ' ')
                        continue;
                    const QString ch = codePointToString(static_cast<uint>(cp));
                    p.drawText(QPointF(m_padX + c * m_cellWidth, baseline), ch);
                }
            }
            if (runStyle.underline) {
                p.setPen(runStyle.fg);
                p.drawLine(QPointF(x, y + m_cellHeight - 2), QPointF(x + w, y + m_cellHeight - 2));
            }
            if (runStyle.strike) {
                p.setPen(runStyle.fg);
                p.drawLine(QPointF(x, y + m_cellHeight / 2), QPointF(x + w, y + m_cellHeight / 2));
            }
        }
    }

    // 光标：失去焦点时画空心框（有焦点时闪烁熄灭阶段不画）
    if (m_viewOffset == 0 && m_buffer.cursorVisible && !hasFocus()) {
        const double x = m_padX + cursorX * m_cellWidth;
        const double y = m_padY + cursorY * m_cellHeight;
        p.setPen(QPen(kCursorColor, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(x + 0.5, y + 0.5, m_cellWidth - 1, m_cellHeight - 1));
    }
}

void TerminalWidget::sendBytes(const QByteArray &data)
{
    if (data.isEmpty())
        return;
    if (m_viewOffset != 0) {
        m_viewOffset = 0;
        updateScrollBar();
        update();
    }
    m_cursorOn = true;
    emit output(data);
}

void TerminalWidget::keyPressEvent(QKeyEvent *event)
{
    const Qt::KeyboardModifiers mods = event->modifiers();
    const bool ctrl = mods & Qt::ControlModifier;
    const bool shift = mods & Qt::ShiftModifier;
    const bool alt = mods & Qt::AltModifier;
    const int key = event->key();

    if ((ctrl && shift && key == Qt::Key_C) || (ctrl && key == Qt::Key_Insert)) {
        copySelection();
        return;
    }
    if ((ctrl && shift && key == Qt::Key_V) || (shift && key == Qt::Key_Insert)) {
        pasteClipboard();
        return;
    }

    if (ctrl && !alt) {
        if (key >= Qt::Key_A && key <= Qt::Key_Z) {
            sendBytes(QByteArray(1, static_cast<char>(key - Qt::Key_A + 1)));
            return;
        }
        switch (key) {
        case Qt::Key_Space: sendBytes(QByteArray(1, '\0')); return;
        case Qt::Key_BracketLeft: sendBytes(QByteArray(1, 27)); return;
        case Qt::Key_Backslash: sendBytes(QByteArray(1, 28)); return;
        case Qt::Key_BracketRight: sendBytes(QByteArray(1, 29)); return;
        case Qt::Key_AsciiCircum: sendBytes(QByteArray(1, 30)); return;
        case Qt::Key_Underscore: case Qt::Key_Minus: sendBytes(QByteArray(1, 31)); return;
        default: break;
        }
    }
    if (ctrl || alt) {
        event->ignore();
        return;
    }

    const bool appCursor = m_buffer.appCursorKeys;
    QByteArray seq;
    switch (key) {
    case Qt::Key_Return:
    case Qt::Key_Enter: seq = "\r"; break;
    case Qt::Key_Tab: seq = shift ? QByteArray("\x1b[Z") : QByteArray("\t"); break;
    case Qt::Key_Backtab: seq = "\x1b[Z"; break;
    case Qt::Key_Backspace: seq = "\x7f"; break;
    case Qt::Key_Escape: seq = "\x1b"; break;
    case Qt::Key_Up: seq = appCursor ? "\x1bOA" : "\x1b[A"; break;
    case Qt::Key_Down: seq = appCursor ? "\x1bOB" : "\x1b[B"; break;
    case Qt::Key_Right: seq = appCursor ? "\x1bOC" : "\x1b[C"; break;
    case Qt::Key_Left: seq = appCursor ? "\x1bOD" : "\x1b[D"; break;
    case Qt::Key_Home: seq = "\x1b[H"; break;
    case Qt::Key_End: seq = "\x1b[F"; break;
    case Qt::Key_Insert: seq = "\x1b[2~"; break;
    case Qt::Key_Delete: seq = "\x1b[3~"; break;
    case Qt::Key_PageUp: seq = "\x1b[5~"; break;
    case Qt::Key_PageDown: seq = "\x1b[6~"; break;
    case Qt::Key_F1: seq = "\x1bOP"; break;
    case Qt::Key_F2: seq = "\x1bOQ"; break;
    case Qt::Key_F3: seq = "\x1bOR"; break;
    case Qt::Key_F4: seq = "\x1bOS"; break;
    case Qt::Key_F5: seq = "\x1b[15~"; break;
    case Qt::Key_F6: seq = "\x1b[17~"; break;
    case Qt::Key_F7: seq = "\x1b[18~"; break;
    case Qt::Key_F8: seq = "\x1b[19~"; break;
    case Qt::Key_F9: seq = "\x1b[20~"; break;
    case Qt::Key_F10: seq = "\x1b[21~"; break;
    case Qt::Key_F11: seq = "\x1b[23~"; break;
    case Qt::Key_F12: seq = "\x1b[24~"; break;
    default: break;
    }
    if (!seq.isEmpty()) {
        sendBytes(seq);
        return;
    }

    const QString text = event->text();
    if (!text.isEmpty()) {
        const QChar first = text.at(0);
        if (first.unicode() >= 0x20 && first.unicode() != 0x7F) {
            sendBytes(text.toUtf8());
            return;
        }
    }
    QWidget::keyPressEvent(event);
}

void TerminalWidget::inputMethodEvent(QInputMethodEvent *event)
{
    if (!event->commitString().isEmpty())
        sendBytes(event->commitString().toUtf8());
    event->accept();
}

QVariant TerminalWidget::inputMethodQuery(Qt::InputMethodQuery query) const
{
    switch (query) {
    case Qt::ImEnabled:
        return true;
    case Qt::ImCursorRectangle: {
        const QRectF r(m_padX + m_buffer.cursorX() * m_cellWidth,
                       m_padY + m_buffer.cursorY() * m_cellHeight,
                       m_cellWidth, m_cellHeight);
        return r.toRect();
    }
    case Qt::ImFont:
        return m_baseFont;
    case Qt::ImHints:
        return static_cast<int>(Qt::ImhNoPredictiveText);
    default:
        return QWidget::inputMethodQuery(query);
    }
}

QPoint TerminalWidget::cellAt(const QPoint &pos) const
{
    const int col = std::clamp(static_cast<int>((pos.x() - m_padX) / m_cellWidth), 0, m_buffer.cols() - 1);
    const int row = std::clamp(static_cast<int>((pos.y() - m_padY) / m_cellHeight), 0, m_buffer.rows() - 1);
    return QPoint(col, row);
}

int TerminalWidget::hitLine(const QPoint &pos) const
{
    const int row = std::clamp(static_cast<int>((pos.y() - m_padY) / m_cellHeight), 0, m_buffer.rows() - 1);
    return m_buffer.scrollbackCount() - m_viewOffset + row;
}

int TerminalWidget::hitCol(const QPoint &pos) const
{
    return std::clamp(static_cast<int>((pos.x() - m_padX) / m_cellWidth), 0, m_buffer.cols() - 1);
}

bool TerminalWidget::selectionOrdered(int &startLine, int &startCol, int &endLine, int &endCol) const
{
    if (!m_hasSelection)
        return false;
    startLine = m_selAnchorLine;
    startCol = m_selAnchorCol;
    endLine = m_selEndLine;
    endCol = m_selEndCol;
    if (startLine > endLine || (startLine == endLine && startCol > endCol)) {
        std::swap(startLine, endLine);
        std::swap(startCol, endCol);
    }
    return true;
}

void TerminalWidget::clearSelection()
{
    if (m_hasSelection) {
        m_hasSelection = false;
        update();
    }
}

void TerminalWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        focusTerminal();
        m_selecting = true;
        m_hasSelection = false;
        m_selAnchorLine = m_selEndLine = hitLine(event->pos());
        m_selAnchorCol = m_selEndCol = hitCol(event->pos());
        m_lastMousePos = event->pos();
        update();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void TerminalWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_selecting) {
        m_lastMousePos = event->pos();
        m_selEndLine = std::clamp(hitLine(event->pos()), 0, std::max(0, m_buffer.virtualLineCount() - 1));
        m_selEndCol = hitCol(event->pos());
        m_hasSelection = !(m_selAnchorLine == m_selEndLine && m_selAnchorCol == m_selEndCol);
        if (event->pos().y() < m_padY || event->pos().y() > height() - m_padY) {
            if (!m_scrollTimer.isActive())
                m_scrollTimer.start();
        } else {
            m_scrollTimer.stop();
        }
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void TerminalWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_selecting) {
        m_selecting = false;
        m_scrollTimer.stop();
        if (m_selAnchorLine == m_selEndLine && m_selAnchorCol == m_selEndCol)
            m_hasSelection = false;
        update();
    }
    QWidget::mouseReleaseEvent(event);
}

void TerminalWidget::autoScrollTick()
{
    if (!m_selecting) {
        m_scrollTimer.stop();
        return;
    }
    const int sb = m_buffer.scrollbackCount();
    if (m_lastMousePos.y() < m_padY)
        m_viewOffset = std::clamp(m_viewOffset + 1, 0, sb);
    else if (m_lastMousePos.y() > height() - m_padY)
        m_viewOffset = std::clamp(m_viewOffset - 1, 0, sb);
    m_selEndLine = std::clamp(m_buffer.scrollbackCount() - m_viewOffset
                                  + std::clamp(static_cast<int>((m_lastMousePos.y() - m_padY) / m_cellHeight), 0, m_buffer.rows() - 1),
                              0, std::max(0, m_buffer.virtualLineCount() - 1));
    m_selEndCol = hitCol(m_lastMousePos);
    m_hasSelection = true;
    updateScrollBar();
    update();
}

void TerminalWidget::wheelEvent(QWheelEvent *event)
{
    const int dy = event->angleDelta().y();
    if (dy == 0) {
        QWidget::wheelEvent(event);
        return;
    }
    const int lines = (dy / 120) * 3;
    m_viewOffset = std::clamp(m_viewOffset + lines, 0, m_buffer.scrollbackCount());
    updateScrollBar();
    update();
    event->accept();
}

void TerminalWidget::focusInEvent(QFocusEvent *event)
{
    QWidget::focusInEvent(event);
    m_cursorOn = true;
    update();
}

void TerminalWidget::focusOutEvent(QFocusEvent *event)
{
    QWidget::focusOutEvent(event);
    update();
}

void TerminalWidget::copySelection()
{
    int sl, sc, el, ec;
    if (!selectionOrdered(sl, sc, el, ec))
        return;
    const QString text = m_buffer.getText(sl, sc, el, ec);
    if (!text.isEmpty())
        QApplication::clipboard()->setText(text);
}

void TerminalWidget::pasteClipboard()
{
    QString text = QApplication::clipboard()->text();
    if (text.isEmpty())
        return;
    text.replace(QLatin1String("\r\n"), QLatin1String("\r"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\r'));
    text.replace(QLatin1Char('\n'), QLatin1Char('\r'));
    QByteArray bytes = text.toUtf8();
    if (m_buffer.bracketedPaste)
        bytes = QByteArray("\x1b[200~") + bytes + QByteArray("\x1b[201~");
    sendBytes(bytes);
}

void TerminalWidget::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);
    QAction *copy = menu.addAction(QStringLiteral("复制"));
    copy->setEnabled(m_hasSelection);
    QAction *paste = menu.addAction(QStringLiteral("粘贴"));
    QAction *chosen = menu.exec(event->globalPos());
    if (chosen == copy)
        copySelection();
    else if (chosen == paste)
        pasteClipboard();
}
