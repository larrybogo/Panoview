#include "theme.h"

#include <QPainter>
#include <QStringLiteral>

namespace Theme {

namespace {
const QColor kMuted(QStringLiteral("#a0a8af"));
const QColor kText(QStringLiteral("#edf0f1"));
const QColor kDisabled(QStringLiteral("#838b92"));
const QColor kAccent(QStringLiteral("#c3f36a"));
const QColor kAccentBright(QStringLiteral("#d2ff83"));
}

QPalette palette()
{
    QPalette p;
    p.setColor(QPalette::Window, QColor(QStringLiteral("#111315")));
    p.setColor(QPalette::WindowText, QColor(QStringLiteral("#edf0f1")));
    p.setColor(QPalette::Base, QColor(QStringLiteral("#15181a")));
    p.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#1c1f22")));
    p.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#23272a")));
    p.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#edf0f1")));
    p.setColor(QPalette::Text, QColor(QStringLiteral("#edf0f1")));
    p.setColor(QPalette::Button, QColor(QStringLiteral("#282c30")));
    p.setColor(QPalette::ButtonText, QColor(QStringLiteral("#edf0f1")));
    p.setColor(QPalette::BrightText, QColor(QStringLiteral("#ffffff")));
    p.setColor(QPalette::Highlight, kAccent);
    p.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#18210d")));
    p.setColor(QPalette::Link, QColor(QStringLiteral("#86cebc")));
    p.setColor(QPalette::PlaceholderText, kMuted);

    p.setColor(QPalette::Disabled, QPalette::Text, kDisabled);
    p.setColor(QPalette::Disabled, QPalette::WindowText, kDisabled);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, kDisabled);
    p.setColor(QPalette::Disabled, QPalette::HighlightedText, kDisabled);
    return p;
}

QPixmap tintedPixmap(const QString &name, const QColor &color)
{
    QPixmap source = QPixmap(QStringLiteral(":/icons/%1.png").arg(name));
    if (source.isNull())
        return {};
    QPixmap tinted(source.size());
    tinted.fill(Qt::transparent);
    QPainter painter(&tinted);
    painter.drawPixmap(0, 0, source);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(tinted.rect(), color);
    painter.end();
    tinted.setDevicePixelRatio(source.devicePixelRatio());
    return tinted;
}

QIcon icon(const QString &name)
{
    QIcon result;
    result.addPixmap(tintedPixmap(name, kMuted), QIcon::Normal, QIcon::Off);
    result.addPixmap(tintedPixmap(name, kText), QIcon::Active, QIcon::Off);
    result.addPixmap(tintedPixmap(name, kText), QIcon::Selected, QIcon::Off);
    result.addPixmap(tintedPixmap(name, kDisabled), QIcon::Disabled, QIcon::Off);
    return result;
}

QIcon accentIcon(const QString &name)
{
    QIcon result;
    result.addPixmap(tintedPixmap(name, kAccent), QIcon::Normal, QIcon::Off);
    result.addPixmap(tintedPixmap(name, kAccentBright), QIcon::Active, QIcon::Off);
    result.addPixmap(tintedPixmap(name, kAccent), QIcon::Selected, QIcon::Off);
    result.addPixmap(tintedPixmap(name, kDisabled), QIcon::Disabled, QIcon::Off);
    return result;
}

QString styleSheet()
{
    return QStringLiteral(R"QSS(
QMainWindow, QDialog { background-color: #111315; }
QToolTip {
    background-color: #23272a; color: #edf0f1; border: 1px solid #43494f;
    border-radius: 4px; padding: 4px 7px; font-size: 12px;
}
QMenu {
    background-color: #23272a; color: #edf0f1; border: 1px solid #43494f;
    border-radius: 9px; padding: 5px; font-size: 13px;
}
QMenu::item { padding: 7px 24px 7px 10px; border-radius: 5px; }
QMenu::item:selected { background-color: #32373c; }
QMenu::item:disabled { color: #838b92; }
QMenu::separator { height: 1px; background-color: #32363a; margin: 5px 4px; }

QPushButton {
    min-height: 23px; padding: 5px 12px; border-radius: 6px;
    background-color: #282c30; color: #edf0f1; border: 1px solid transparent;
    font-size: 13px; font-weight: 500;
}
QPushButton:hover { background-color: #32373c; }
QPushButton:pressed { background-color: #43494f; }
QPushButton:focus { border-color: #c3f36a; }
QPushButton:disabled { color: #838b92; }
QPushButton[primary="true"] { background-color: #c3f36a; color: #18210d; font-weight: 600; }
QPushButton[primary="true"]:hover { background-color: #d2ff83; }
QPushButton[primary="true"]:pressed { background-color: #afe254; }
QPushButton[primary="true"]:disabled { background-color: #282c30; color: #838b92; }

QLineEdit, QAbstractSpinBox, QComboBox {
    background-color: #15181a; color: #edf0f1; border: 1px solid #32363a;
    border-radius: 5px; padding: 5px 8px; min-height: 21px;
    selection-background-color: #c3f36a; selection-color: #18210d;
}
QAbstractSpinBox { padding-right: 24px; }
QAbstractSpinBox::up-button, QAbstractSpinBox::down-button {
    subcontrol-origin: border; width: 20px; background-color: transparent;
    border-left: 1px solid #32363a;
}
QAbstractSpinBox::up-button { subcontrol-position: top right; }
QAbstractSpinBox::down-button { subcontrol-position: bottom right; }
QAbstractSpinBox::up-button:hover, QAbstractSpinBox::down-button:hover {
    background-color: #32373c;
}
QAbstractSpinBox::up-arrow { image: url(:/icons/up-muted.png); width: 10px; height: 10px; }
QAbstractSpinBox::down-arrow { image: url(:/icons/down-muted.png); width: 10px; height: 10px; }
QLineEdit:focus, QAbstractSpinBox:focus, QComboBox:focus { border-color: #43494f; }
QLineEdit:hover, QAbstractSpinBox:hover, QComboBox:hover { border-color: #43494f; }
QComboBox::drop-down { border: none; width: 22px; }
QComboBox QAbstractItemView {
    background-color: #23272a; color: #edf0f1; border: 1px solid #43494f;
    selection-background-color: #32373c;
}
QPlainTextEdit, QTextEdit {
    background-color: #15181a; color: #edf0f1; border: 1px solid #32363a;
    border-radius: 5px; padding: 8px; font-size: 12.5px;
    selection-background-color: #c3f36a; selection-color: #18210d;
}

QCheckBox { color: #edf0f1; spacing: 8px; font-size: 13px; }
QCheckBox::indicator {
    width: 16px; height: 16px; border: 1px solid #43494f; border-radius: 4px;
    background-color: #15181a;
}
QCheckBox::indicator:hover { border-color: #c3f36a; }
QCheckBox::indicator:checked {
    background-color: #c3f36a; border-color: #c3f36a;
    image: url(:/icons/check-ink.png);
}
QCheckBox::indicator:disabled { background-color: #1c1f22; border-color: #32363a; }

QSlider::groove:horizontal { height: 4px; background-color: #32363a; border-radius: 2px; }
QSlider::sub-page:horizontal { background-color: #c3f36a; border-radius: 2px; }
QSlider::handle:horizontal {
    width: 14px; height: 14px; margin: -5px 0; border-radius: 7px;
    background-color: #c3f36a;
}

QScrollBar:horizontal { height: 7px; background: transparent; margin: 0 8px; }
QScrollBar::handle:horizontal { background-color: #4b5257; border-radius: 3px; min-width: 36px; }
QScrollBar::handle:horizontal:hover { background-color: #5c646a; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; }
QScrollBar:vertical { width: 7px; background: transparent; margin: 8px 0; }
QScrollBar::handle:vertical { background-color: #4b5257; border-radius: 3px; min-height: 36px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }

QStatusBar {
    background-color: #191c1f; color: #c6cace; border-top: 1px solid #32363a;
    font-size: 12px;
}
QStatusBar::item { border: none; }
QLabel#statusHint { color: #a0a8af; font-size: 12px; }

QMessageBox { background-color: #1c1f22; }
QMessageBox QLabel { color: #edf0f1; font-size: 13px; }
QDialogButtonBox QPushButton { min-width: 78px; }
QLabel#dialogTitle { color: #edf0f1; font-size: 18px; font-weight: 600; }
QLabel#dialogSubtitle { color: #c6cace; font-size: 13px; }
QLabel#sectionTitle { color: #a0a8af; font-size: 11px; font-weight: 600; }
QFrame#dialogSeparator { background-color: #32363a; border: none; }

QWidget#topBar { background-color: #191c1f; border-bottom: 1px solid #32363a; }
QLabel#brandMark { background: transparent; }
QLabel#brandTitle { color: #edf0f1; font-size: 18px; font-weight: 600; }
QFrame#topSeparator { background-color: #32363a; border: none; }
QToolButton#topMenuButton {
    background: transparent; color: #c6cace; border: none; border-radius: 6px;
    padding: 5px 11px; font-size: 13px; font-weight: 500;
}
QToolButton#topMenuButton:hover, QToolButton#topMenuButton:pressed {
    background-color: #32373c; color: #edf0f1;
}
QToolButton#topMenuButton::menu-indicator { image: none; width: 0px; }
QLabel#titleLabel { color: #c6cace; font-size: 13px; font-weight: 500; }
QLabel#versionLabel { color: #a0a8af; font-size: 12px; }

QToolButton#iconButton {
    background: transparent; color: #a0a8af; border: 1px solid transparent;
    border-radius: 6px; padding: 5px;
}
QToolButton#iconButton:hover { background-color: #32373c; }
QToolButton#iconButton:pressed { background-color: #43494f; }
QToolButton#iconButton:focus { border-color: #c3f36a; }
QToolButton#closeButton {
    background: transparent; color: #a0a8af; border: 1px solid transparent;
    border-radius: 6px; padding: 5px;
}
QToolButton#closeButton:hover { background-color: #7a2a2a; }
QToolButton#closeButton:pressed { background-color: #5a1f1f; }
QToolButton#closeButton:focus { border-color: #c3f36a; }
QToolButton#outlineButton {
    background: transparent; color: #edf0f1; border: 1px solid #43494f;
    border-radius: 6px; padding: 5px 12px; font-size: 13px; font-weight: 500;
}
QToolButton#outlineButton:hover { background-color: #32373c; }
QToolButton#outlineButton:pressed { background-color: #43494f; }
QToolButton#outlineButton:disabled { color: #838b92; border-color: #32363a; }
QToolButton#outlineButton:focus { border-color: #c3f36a; }

QToolButton#navButton {
    background-color: rgba(17, 19, 21, 190); border: 1px solid #32363a;
    border-radius: 8px; padding: 8px;
}
QToolButton#navButton:hover { background-color: #32373c; border-color: #43494f; }
QToolButton#navButton:pressed { background-color: #43494f; }

QWidget#filmStrip {
    background-color: rgba(25, 28, 31, 238); border-top: 1px solid #32363a;
}
QScrollArea#filmStripScroll { background: transparent; border: none; }
QScrollArea#filmStripScroll > QWidget > QWidget { background: transparent; }
QLabel#filmStripMessage { color: #a0a8af; font-size: 12.5px; }

QFrame#infoPanel {
    background-color: rgba(17, 19, 21, 230); border: 1px solid #32363a;
    border-radius: 9px;
}
QLabel#infoTitle { color: #a0a8af; font-size: 11px; font-weight: 600; }
QLabel#infoKey { color: #a0a8af; font-size: 12px; }
QLabel#infoValue { color: #edf0f1; font-size: 12px; }

QWidget#emptyState { background: transparent; }
QLabel#emptyTitle { color: #edf0f1; font-size: 18px; font-weight: 600; }
QLabel#emptySubtitle { color: #a0a8af; font-size: 13px; }

QFrame#dropOverlay {
    background-color: rgba(17, 19, 21, 222); border: 2px dashed #c3f36a;
    border-radius: 12px;
}
QLabel#dropTitle { color: #edf0f1; font-size: 18px; font-weight: 600; }
QLabel#dropSubtitle { color: #c6cace; font-size: 13px; }

QDialog#preferencesDialog { background-color: #1c1f22; }
QLabel#prefHint { color: #a0a8af; font-size: 12px; }
)QSS");
}

} // namespace Theme
