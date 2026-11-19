#include "MeshFlowTheme.h"
#include "app/UiDesign.h"
#include <QApplication>
#include <QHash>
#include <QPalette>
#include <QStyleFactory>

namespace MeshFlow::Ui::Theme {
QString styleSheet() {
    // MeshFlow-specific pieces in the same token set: window, navigation, cards, chips, log.
    static const QString extra=QStringLiteral(R"(
QMainWindow, QWidget#centralRoot { background:#0d1725; }
QWidget#windowTitleBar { background:#101c2b; border-bottom:1px solid #304962; }
QLabel#windowTitle { color:#e3edfa; font-size:13px; font-weight:700; }
QWidget#windowTitleBar QToolButton { padding:0; border-radius:5px; }
QWidget#windowTitleBar QToolButton:hover, QWidget#windowTitleBar QToolButton:focus { background:#163e60; }
QWidget#windowTitleBar QToolButton:checked { background:#153553; border-color:#258bc3; }
QWidget#windowTitleBar QToolButton#windowClose:hover { background:#911e30; }
QWidget#windowTitleBar QToolButton:disabled { background:#101c2b; }
QWidget#navPanel { background:#111e2e; border-right:1px solid #253a50; }
QLabel#appTitle { color:#e3edfa; font-size:14px; font-weight:700; padding:2px 0; }
QLabel#appVersion { color:#91a9c3; font-size:11px; }
QLabel#navSection { color:#91a9c3; font-size:10px; font-weight:700; letter-spacing:1px; padding:12px 10px 4px 10px; }
QPushButton#navButton { text-align:left; background:transparent; color:#a6bdd7; border:1px solid transparent; border-radius:7px; padding:7px 10px; font-weight:600; min-height:18px; }
QPushButton#navButton:hover { background:#1b3651; color:#ffffff; }
QPushButton#navButton:checked { background:#153553; color:#ffffff; border-color:#29628a; }
QWidget#pageHeader { background:#111e2e; border-bottom:1px solid #253a50; }
QLabel#pageTitle { color:#eef5ff; font-size:17px; font-weight:700; }
QLabel#pageSubtitle { color:#9db2cb; font-size:12px; }
QFrame#card { background:#142438; border:1px solid #253a50; border-radius:10px; }
QFrame#card:hover { border-color:#36506c; }
QFrame#card[active="true"] { border-color:#1f6f96; }
QLabel#cardTitle { color:#e3edfa; font-size:13px; font-weight:700; }
QLabel#cardText { color:#9db2cb; }
QLabel#chainArrow { color:#7694b1; font-size:16px; }
QLabel[chip="true"] { border-radius:9px; padding:2px 9px; font-size:11px; font-weight:700; }
QLabel[chip="true"][state="ready"] { background:#0f2e26; color:#34d399; }
QLabel[chip="true"][state="idle"] { background:#1b3651; color:#9db2cb; }
QLabel[chip="true"][state="warning"] { background:#33280f; color:#f5b84b; }
QLabel[chip="true"][state="error"] { background:#3a1820; color:#f0687a; }
QLabel[chip="true"][state="busy"] { background:#0d2a3a; color:#38bdf8; }
QWidget#aiPanel { background:#111e2e; border-left:1px solid #253a50; }
QPlainTextEdit#log { font-family:Consolas,'Cascadia Mono',monospace; font-size:11px; background:#0b1420; }
QProgressBar { background:#0b1420; border:1px solid #253a50; border-radius:6px; height:14px; text-align:center; color:#d6e4f5; font-size:11px; }
QProgressBar::chunk { background:#007dbd; border-radius:5px; }
QTableWidget { background:#101b2a; alternate-background-color:#132236; }
QTableWidget::item { padding:4px 6px; }
QHeaderView::section { padding:6px 8px; }
QSplitter::handle { background:#0d1725; }
QSplitter::handle:hover { background:#29628a; }
QToolButton { color:#d6e4f5; background:transparent; border:1px solid transparent; border-radius:6px; padding:4px; }
QToolButton:hover { background:#1b3651; }
QToolButton:checked { background:#153553; border-color:#29628a; }
QScrollBar:horizontal { background:#0d1725; height:8px; margin:0; }
QScrollBar::handle:horizontal { background:#36506c; min-width:24px; border-radius:4px; }
QScrollBar::add-line:horizontal,QScrollBar::sub-line:horizontal { width:0; }
QPushButton { padding:6px 12px; }
QLineEdit,QComboBox,QSpinBox { padding:5px 8px; }
QGroupBox { margin-top:16px; padding:12px 8px 8px; }
)");
    return UI::Design::content()+extra;
}
void apply(QApplication& app) {
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QPalette palette;
    palette.setColor(QPalette::Window,QColor("#0d1725"));
    palette.setColor(QPalette::Base,QColor("#101b2a"));
    palette.setColor(QPalette::AlternateBase,QColor("#132236"));
    palette.setColor(QPalette::Text,text);
    palette.setColor(QPalette::WindowText,text);
    palette.setColor(QPalette::ButtonText,text);
    palette.setColor(QPalette::Button,QColor("#1b3651"));
    palette.setColor(QPalette::Highlight,accentStrong);
    palette.setColor(QPalette::HighlightedText,Qt::white);
    palette.setColor(QPalette::ToolTipBase,QColor("#1b3651"));
    palette.setColor(QPalette::ToolTipText,text);
    palette.setColor(QPalette::PlaceholderText,muted);
    app.setPalette(palette);
    app.setStyleSheet(styleSheet());
    UI::Design::KeyboardFocusHighlight::install();
}
UI::IconType iconType(const QString& key) {
    using UI::IconType;
    static const QHash<QString,IconType> map{
        {"home",IconType::HomeHouse},{"folder",IconType::Folder},{"archive",IconType::ArchiveBox},{"box",IconType::ArchiveBox},
        {"sparkle",IconType::SparkleLogo},{"cube",IconType::Cube3D},{"stack",IconType::Stack},{"gamepad",IconType::Gamepad},
        {"link",IconType::LinkChain},{"chain",IconType::LinkChain},{"gear",IconType::SettingsGear},{"scan",IconType::Search},
        {"play",IconType::MediaPlay},{"stop",IconType::MediaStop},{"close",IconType::WinClose},{"chevron-right",IconType::ChevronRight},
        {"chevron-left",IconType::ChevronLeft},{"console",IconType::TerminalConsole},{"reload",IconType::ReloadArrow},{"save",IconType::Save},
        {"eye",IconType::Eye},{"document",IconType::Document}};
    return map.value(key,IconType::Lines);
}
QIcon icon(const QString& key,int size,const QString& color) {
    return UI::VectorIcons::get(iconType(key),size,color,QStringLiteral("#ffffff"),QStringLiteral("#ffffff"));
}
}
