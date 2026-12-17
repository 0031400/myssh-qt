#include "Theme.h"

#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>

namespace Theme {

bool systemIsDark()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
    return false;
#endif
}

static QPalette buildPalette(bool dark)
{
    QPalette p;
    if (dark) {
        const QColor window(0x1e, 0x1f, 0x22);
        const QColor base(0x17, 0x18, 0x1b);
        const QColor alt(0x23, 0x25, 0x2a);
        const QColor text(0xe6, 0xe6, 0xe6);
        const QColor disabledText(0x7a, 0x7d, 0x85);
        const QColor button(0x2b, 0x2d, 0x31);
        const QColor highlight(0x3b, 0x82, 0xf6);
        const QColor border(0x3a, 0x3d, 0x44);

        p.setColor(QPalette::Window, window);
        p.setColor(QPalette::WindowText, text);
        p.setColor(QPalette::Base, base);
        p.setColor(QPalette::AlternateBase, alt);
        p.setColor(QPalette::ToolTipBase, alt);
        p.setColor(QPalette::ToolTipText, text);
        p.setColor(QPalette::Text, text);
        p.setColor(QPalette::Button, button);
        p.setColor(QPalette::ButtonText, text);
        p.setColor(QPalette::BrightText, Qt::white);
        p.setColor(QPalette::Link, QColor(0x60, 0xa5, 0xfa));
        p.setColor(QPalette::Highlight, highlight);
        p.setColor(QPalette::HighlightedText, Qt::white);
        p.setColor(QPalette::PlaceholderText, QColor(0x8a, 0x8d, 0x95));
        p.setColor(QPalette::Disabled, QPalette::Text, disabledText);
        p.setColor(QPalette::Disabled, QPalette::ButtonText, disabledText);
        p.setColor(QPalette::Disabled, QPalette::WindowText, disabledText);
        p.setColor(QPalette::Disabled, QPalette::Highlight, QColor(0x3a, 0x3d, 0x44));
        p.setColor(QPalette::Light, border);
        p.setColor(QPalette::Midlight, border);
        p.setColor(QPalette::Mid, border);
        p.setColor(QPalette::Dark, QColor(0x12, 0x13, 0x15));
        p.setColor(QPalette::Shadow, Qt::black);
    } else {
        const QColor window(0xf3, 0xf3, 0xf3);
        const QColor base(0xff, 0xff, 0xff);
        const QColor alt(0xf5, 0xf6, 0xf8);
        const QColor text(0x1f, 0x1f, 0x1f);
        const QColor disabledText(0x9a, 0x9d, 0xa3);
        const QColor button(0xff, 0xff, 0xff);
        const QColor highlight(0x25, 0x63, 0xeb);
        const QColor border(0xd4, 0xd6, 0xdb);

        p.setColor(QPalette::Window, window);
        p.setColor(QPalette::WindowText, text);
        p.setColor(QPalette::Base, base);
        p.setColor(QPalette::AlternateBase, alt);
        p.setColor(QPalette::ToolTipBase, base);
        p.setColor(QPalette::ToolTipText, text);
        p.setColor(QPalette::Text, text);
        p.setColor(QPalette::Button, button);
        p.setColor(QPalette::ButtonText, text);
        p.setColor(QPalette::BrightText, Qt::black);
        p.setColor(QPalette::Link, QColor(0x1d, 0x4e, 0xd8));
        p.setColor(QPalette::Highlight, highlight);
        p.setColor(QPalette::HighlightedText, Qt::white);
        p.setColor(QPalette::PlaceholderText, QColor(0x8a, 0x8d, 0x95));
        p.setColor(QPalette::Disabled, QPalette::Text, disabledText);
        p.setColor(QPalette::Disabled, QPalette::ButtonText, disabledText);
        p.setColor(QPalette::Disabled, QPalette::WindowText, disabledText);
        p.setColor(QPalette::Disabled, QPalette::Highlight, QColor(0xc4, 0xc7, 0xcc));
        p.setColor(QPalette::Light, Qt::white);
        p.setColor(QPalette::Midlight, border);
        p.setColor(QPalette::Mid, border);
        p.setColor(QPalette::Dark, QColor(0xb8, 0xba, 0xbf));
        p.setColor(QPalette::Shadow, QColor(0x88, 0x8a, 0x8f));
    }
    return p;
}

void apply(AppTheme theme)
{
    const bool dark = theme == AppTheme::Dark || (theme == AppTheme::System && systemIsDark());
    if (QApplication::style() == nullptr || QApplication::style()->objectName().compare(QLatin1String("fusion"), Qt::CaseInsensitive) != 0)
        QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QApplication::setPalette(buildPalette(dark));

    const QString bg = dark ? QStringLiteral("#1e1f22") : QStringLiteral("#f3f3f3");
    const QString base = dark ? QStringLiteral("#17181b") : QStringLiteral("#ffffff");
    const QString text = dark ? QStringLiteral("#e6e6e6") : QStringLiteral("#1f1f1f");
    const QString border = dark ? QStringLiteral("#3a3d44") : QStringLiteral("#d4d6db");
    const QString hover = dark ? QStringLiteral("#35373c") : QStringLiteral("#e8eaee");
    const QString disabled = dark ? QStringLiteral("#6c6f76") : QStringLiteral("#a0a3a9");

    const QString qss = QStringLiteral(R"(
QWidget { font-size: 12px; }
QMainWindow, QDialog { background: %1; }
QToolButton, QPushButton {
    background: %2; color: %3; border: 1px solid %4; border-radius: 5px;
    padding: 4px 10px;
}
QToolButton:hover, QPushButton:hover { background: %5; }
QToolButton:pressed, QPushButton:pressed { background: %4; }
QToolButton:disabled, QPushButton:disabled { color: %6; }
QLineEdit, QPlainTextEdit, QTextEdit, QSpinBox, QComboBox {
    background: %7; color: %3; border: 1px solid %4; border-radius: 4px;
    padding: 3px 6px; selection-background-color: #2563eb;
}
QTabWidget::pane { border: none; background: %8; }
QTabBar::tab {
    background: transparent; color: %9; padding: 6px 14px; border: none;
    border-top: 2px solid transparent;
}
QTabBar::tab:selected { color: %3; border-top: 2px solid #3b82f6; background: %8; }
QTabBar::tab:hover { background: %5; }
QTreeWidget, QListWidget, QTableWidget {
    background: %7; alternate-background-color: %2; color: %3;
    border: 1px solid %4; border-radius: 4px;
}
QHeaderView::section { background: %2; color: %9; border: none; border-bottom: 1px solid %4; padding: 4px 8px; }
QTreeWidget::item, QListWidget::item { padding: 3px 2px; }
QTreeWidget::item:selected, QListWidget::item:selected, QTableWidget::item:selected {
    background: #2563eb; color: white;
}
QProgressBar { background: %7; border: 1px solid %4; border-radius: 2px; text-align: center; }
QProgressBar::chunk { background: #3b82f6; border-radius: 2px; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }
QScrollBar::handle:vertical { background: %4; min-height: 24px; border-radius: 5px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QSlider::groove:horizontal { height: 4px; background: %4; border-radius: 2px; }
QSlider::handle:horizontal { width: 12px; margin: -5px 0; border-radius: 6px; background: #3b82f6; }
QStatusBar { background: %2; color: %9; border-top: 1px solid %4; }
QStatusBar::item { border: none; }
QMenu { background: %7; color: %3; border: 1px solid %4; }
QMenu::item:selected { background: #2563eb; color: white; }
QCheckBox, QRadioButton { spacing: 6px; }
QSplitter::handle { background: %4; }
QGroupBox { border: 1px solid %4; border-radius: 6px; margin-top: 10px; padding-top: 8px; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; color: %9; }
)")
        .arg(dark ? QStringLiteral("#1e1f22") : QStringLiteral("#f3f3f3"), // 1 window
             dark ? QStringLiteral("#2b2d31") : QStringLiteral("#ffffff"), // 2 button bg
             text,                                                         // 3 text
             border,                                                       // 4 border
             hover,                                                        // 5 hover
             disabled,                                                     // 6 disabled
             base,                                                         // 7 base
             dark ? QStringLiteral("#1e1f22") : QStringLiteral("#f3f3f3"), // 8 tab pane
             dark ? QStringLiteral("#a8abb2") : QStringLiteral("#5c5f66")); // 9 muted
    qApp->setStyleSheet(qss);
    // 8 和 1 相同，上面 arg 列表：共 9 个占位符
}

} // namespace Theme
