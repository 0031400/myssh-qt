#pragma once

#include "../terminal/TerminalBuffer.h"
#include "../terminal/VtParser.h"

#include <QByteArray>
#include <QColor>
#include <QFont>
#include <QTimer>
#include <QWidget>

class QScrollBar;

// 自绘终端控件：负责渲染、键盘/输入法、选区复制粘贴和滚动回看。
class TerminalWidget : public QWidget
{
    Q_OBJECT
    // 供自动化/调试工具（如 Sonde）读取当前屏幕内容，无需截图
    Q_PROPERTY(QString screenText READ screenText)
    Q_PROPERTY(QString tailText READ tailText)
    Q_PROPERTY(QString terminalTitle READ terminalTitle)
public:
    explicit TerminalWidget(QWidget *parent = nullptr);

    terminal::TerminalBuffer &buffer() { return m_buffer; }
    QString screenText() const;
    QString tailText() const;
    QString terminalTitle() const { return m_buffer.title; }
    int cols() const { return m_buffer.cols(); }
    int rows() const { return m_buffer.rows(); }

    void enqueueOutput(const QByteArray &data);
    void focusTerminal() { setFocus(Qt::OtherFocusReason); }

signals:
    void output(const QByteArray &data);
    void resized(int cols, int rows);
    void titleChanged(const QString &title);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    struct Style {
        QColor fg;
        QColor bg;
        bool bold = false;
        bool italic = false;
        bool underline = false;
        bool strike = false;
        bool hidden = false;
        bool selected = false;
        bool cursor = false;
        bool operator==(const Style &o) const
        {
            return fg == o.fg && bg == o.bg && bold == o.bold && italic == o.italic
                && underline == o.underline && strike == o.strike && hidden == o.hidden
                && selected == o.selected && cursor == o.cursor;
        }
        bool operator!=(const Style &o) const { return !(*this == o); }
    };

    void flushPending();
    void updateScrollBar();
    void updateGridSize();
    void sendBytes(const QByteArray &data);
    void copySelection();
    void pasteClipboard();
    void clearSelection();
    QPoint cellAt(const QPoint &pos) const; // 返回 (col, rowOnScreen)
    int hitLine(const QPoint &pos) const;
    int hitCol(const QPoint &pos) const;
    bool selectionOrdered(int &startLine, int &startCol, int &endLine, int &endCol) const;
    Style resolveStyle(const terminal::Cell &cell, bool selected, bool cursorFilled) const;
    QColor resolveColor(const terminal::TermColor &spec, bool foreground, unsigned short flags, const QColor &defaultColor) const;
    QFont fontFor(bool bold, bool italic) const;
    double baselineForRow(int row) const;
    void autoScrollTick();

    terminal::TerminalBuffer m_buffer;
    terminal::VtParser m_parser;
    QByteArray m_pending;
    QTimer m_flushTimer;
    QTimer m_blinkTimer;
    QTimer m_scrollTimer;
    QScrollBar *m_scrollBar = nullptr;

    QFont m_baseFont;
    QFont m_boldFont;
    QFont m_italicFont;
    QFont m_boldItalicFont;
    double m_cellWidth = 8;
    double m_cellHeight = 18;
    double m_padX = 6;
    double m_padY = 4;
    int m_scrollBarWidth = 12;

    int m_viewOffset = 0;
    bool m_cursorOn = true;
    bool m_hasSelection = false;
    bool m_selecting = false;
    int m_selAnchorLine = 0, m_selAnchorCol = 0;
    int m_selEndLine = 0, m_selEndCol = 0;
    QPoint m_lastMousePos;
};
