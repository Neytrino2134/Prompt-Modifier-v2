#include "MeshFlowTheme.h"
#include "app/UiDesign.h"
#include <QApplication>
#include <QHash>
#include <QPalette>
#include <QStyleFactory>

namespace MeshFlow::Ui::Theme {
QString styleSheet() {
    // Borderless, tonal layout: no outlines between areas; each layer has its own
    // tone and the change of tone is the edge. Layers, darkest to lightest:
    //   title bar #091220 · workspace #0b1420 · side panels #0f1a29 · sections #111d2c
    //   inset content (tables, lists, fields, log) #0c1622 · cards #172839 · controls #1a2c42
    // These rules come after UI::Design::content() and switch off its 1px borders.
    static const QString extra=QStringLiteral(R"(
QMainWindow, QWidget#centralRoot { background:#0b1420; }
QWidget#windowTitleBar { background:#091220; border:0; }
QLabel#windowTitle { color:#eef5ff; font-size:16px; font-weight:700; }
QLabel#windowSubtitle { color:#7fb4dd; font-size:12px; font-weight:600; }
QScrollArea#paneScroll, QScrollArea#paneScroll > QWidget > QWidget { background:transparent; }
QWidget#pageHeaderHost { background:#0d1826; border:0; }
QFrame#taskPanel { background:#0d1826; border:0; border-top:1px solid #1f3247; }
QLabel#taskPanelTitle { color:#e6eef7; font-size:13px; font-weight:700; }
QWidget#miniWindow QLabel { background:transparent; }
QLabel#miniTitle { color:#eef5ff; font-size:14px; font-weight:700; }
QLabel#miniSection { color:#6f88a3; font-size:10px; font-weight:700; letter-spacing:1px; padding-top:2px; }
QLabel#miniText { color:#e3edfa; font-size:12px; font-weight:600; }
QLabel#miniMuted { color:#8ea6c0; font-size:11px; }
QLabel#miniTime { color:#7fb4dd; font-size:11px; }
QLabel#miniCheck { color:#34d399; font-size:13px; font-weight:700; }
QFrame#miniCard { background:#14263b; border:0; border-radius:10px; }
QPushButton#miniRecent { background:#111d2c; border:0; border-radius:8px; padding:0; }
QPushButton#miniRecent:hover, QPushButton#miniRecent:focus { background:#172c44; }
QWidget#packSourceBar { background:transparent; }
QLabel#packSourceLabel { color:#9dc7f0; font-size:12px; font-weight:700; }
QWidget#windowTitleBar QToolButton { padding:0; border:0; border-radius:6px; }
QWidget#windowTitleBar QToolButton:hover, QWidget#windowTitleBar QToolButton:focus { background:#16263a; }
QWidget#windowTitleBar QToolButton:checked { background:#123b5c; }
QWidget#windowTitleBar QToolButton#windowClose:hover { background:#911e30; }
QWidget#windowTitleBar QToolButton:disabled { background:transparent; }

QWidget#navPanel { background:#0f1a29; border:0; }
QLabel#appTitle { color:#e3edfa; font-size:14px; font-weight:700; padding:2px 0; }
QLabel#appVersion { color:#7f98b3; font-size:11px; }
QLabel#navSection { color:#6f88a3; font-size:10px; font-weight:700; letter-spacing:1px; padding:12px 10px 4px 10px; }
QPushButton#navButton { text-align:left; background:transparent; color:#a6bdd7; border:0; border-radius:8px; padding:8px 10px; font-weight:600; min-height:18px; }
QPushButton#navButton:hover { background:#16263a; color:#ffffff; }
QPushButton#navButton:checked { background:#123b5c; color:#ffffff; }
QWidget#aiPanel { background:#0f1a29; border:0; }

QWidget#pageHeader { background:transparent; border:0; }
QLabel#pageTitle { color:#eef5ff; font-size:17px; font-weight:700; }
QLabel#pageSubtitle { color:#8ea6c0; font-size:12px; }

QGroupBox { background:#111d2c; border:0; border-radius:12px; margin-top:0; padding:34px 12px 12px 12px; font-weight:600; color:#9dc7f0; }
QGroupBox::title { subcontrol-origin:margin; subcontrol-position:top left; left:14px; top:11px; padding:0; color:#9dc7f0; }

QFrame#card { background:#172839; border:0; border-radius:12px; }
QFrame#card:hover { background:#1c3046; }
QFrame#card[active="true"] { background:#133049; }
QFrame#card[active="true"]:hover { background:#173a58; }
QLabel#cardTitle { color:#e3edfa; font-size:13px; font-weight:700; }
QLabel#cardText { color:#8ea6c0; }
QLabel#chainArrow { color:#4d6680; font-size:16px; }
QLabel#statValue { color:#eef5ff; font-size:22px; font-weight:700; }
QLabel[chip="true"] { border:0; border-radius:9px; padding:2px 9px; font-size:11px; font-weight:700; }
QLabel[chip="true"][state="ready"] { background:#0f2e26; color:#34d399; }
QLabel[chip="true"][state="idle"] { background:#1a2c42; color:#8ea6c0; }
QLabel[chip="true"][state="warning"] { background:#33280f; color:#f5b84b; }
QLabel[chip="true"][state="error"] { background:#3a1820; color:#f0687a; }
QLabel[chip="true"][state="busy"] { background:#0d2a3a; color:#38bdf8; }

QAbstractItemView, QListWidget, QTreeWidget, QTableWidget { background:#0c1622; alternate-background-color:#0f1a28; border:0; border-radius:10px; gridline-color:transparent; }
QListWidget::item, QTreeWidget::item { border:0; padding:7px 9px; border-radius:6px; }
QTableWidget::item { border:0; padding:4px 6px; }
QHeaderView { background:transparent; border:0; }
QHeaderView::section { background:#142235; color:#9fbad6; border:0; padding:7px 8px; font-weight:600; }
QHeaderView::section:first { border-top-left-radius:10px; }
QHeaderView::section:last { border-top-right-radius:10px; }
QTableCornerButton::section { background:#142235; border:0; }

QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox, QTextEdit, QPlainTextEdit { background:#0c1622; border:0; border-radius:8px; padding:6px 9px; }
QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QTextEdit:focus, QPlainTextEdit:focus { background:#0f1d2e; }
QLineEdit:disabled, QComboBox:disabled, QPlainTextEdit:disabled { background:#0d1724; color:#5f7690; }
QComboBox QAbstractItemView { background:#16263a; border:0; border-radius:8px; padding:4px; }
QPlainTextEdit#log { font-family:Consolas,'Cascadia Mono',monospace; font-size:11px; background:#0a131e; }

QListWidget::indicator { width:14px; height:14px; background:#2a4260; border:0; border-radius:4px; }
QListWidget::indicator:checked { background:#00b4e6; }
QCheckBox::indicator { border:0; background:#1a2c42; border-radius:4px; }
QCheckBox::indicator:hover { background:#213a57; }
QCheckBox::indicator:checked { background:#00b4e6; border:0; }

QPushButton { border:0; padding:7px 13px; }
QPushButton:disabled { background:#111d2c; color:#4f6680; }
QPushButton#segment { background:#1a2c42; color:#a6bdd7; border-radius:6px; padding:6px 10px; font-weight:600; }
QPushButton#segment:hover { background:#213a57; color:#ffffff; }
QPushButton#segment:checked { background:#007dbd; color:#ffffff; }
QToolButton { color:#d6e4f5; background:transparent; border:0; border-radius:6px; padding:4px; }
QToolButton:hover { background:#1a2c42; }
QToolButton:checked { background:#123b5c; }

QProgressBar { background:#0c1622; border:0; border-radius:7px; height:14px; text-align:center; color:#d6e4f5; font-size:11px; }
QProgressBar::chunk { background:#007dbd; border-radius:7px; }
QTabWidget::pane { border:0; background:#111d2c; }
QTabBar::tab { border:0; }
QMenu { border:0; background:#16263a; }

QSplitter::handle { background:transparent; }
QSplitter::handle:hover { background:#123b5c; }
QScrollArea { background:transparent; border:0; }
QScrollBar:vertical { background:transparent; width:8px; margin:2px; }
QScrollBar::handle:vertical { background:#22364d; min-height:24px; border-radius:3px; }
QScrollBar::handle:vertical:hover { background:#2d6f99; }
QScrollBar:horizontal { background:transparent; height:8px; margin:2px; }
QScrollBar::handle:horizontal { background:#22364d; min-width:24px; border-radius:3px; }
QScrollBar::handle:horizontal:hover { background:#2d6f99; }
QScrollBar::add-line, QScrollBar::sub-line { width:0; height:0; }
QScrollBar::add-page, QScrollBar::sub-page { background:transparent; }
)");
    return UI::Design::content()+extra;
}
void apply(QApplication& app) {
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QPalette palette;
    palette.setColor(QPalette::Window,QColor("#0b1420"));
    palette.setColor(QPalette::Base,QColor("#0c1622"));
    palette.setColor(QPalette::AlternateBase,QColor("#0f1a28"));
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
        {"eye",IconType::Eye},{"document",IconType::Document},{"copy",IconType::Copy}};
    return map.value(key,IconType::Lines);
}
QIcon icon(const QString& key,int size,const QString& color) {
    return UI::VectorIcons::get(iconType(key),size,color,QStringLiteral("#ffffff"),QStringLiteral("#ffffff"));
}
}
