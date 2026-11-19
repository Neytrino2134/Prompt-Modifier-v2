#include "MeshFlowTheme.h"
#include "app/UiDesign.h"
#include <QApplication>
#include <QHash>
#include <QPalette>
#include <QRegularExpression>
#include <QStyleFactory>

namespace MeshFlow::Ui::Theme {
QColor graphite(const QColor& color) {
    const int hue=color.hsvHue();
    // Bright accents (cyan buttons, focus rings, light text) keep their PM2 colour.
    if(hue<170 || hue>270 || color.valueF()>0.62f)return color;
    return QColor::fromHsvF(color.hsvHueF(),color.hsvSaturationF()*0.14f,qMin(1.0f,color.valueF()*1.04f),color.alphaF());
}
QString graphiteStyleSheet(QString css) {
    static const QRegularExpression hex(QStringLiteral("#[0-9a-fA-F]{6}\\b"));
    QString result;
    qsizetype last=0;
    for(auto it=hex.globalMatch(css);it.hasNext();) {
        const auto match=it.next();
        result+=css.mid(last,match.capturedStart()-last);
        result+=graphite(QColor(match.captured())).name();
        last=match.capturedEnd();
    }
    result+=css.mid(last);
    return result;
}
QString styleSheet() {
    // MeshFlow-specific pieces in the same token set: window, navigation, cards, chips, log.
    static const QString extra=QStringLiteral(R"(
QMainWindow, QWidget#centralRoot { background:#0f1114; }
QWidget#navPanel { background:#14171b; border-right:1px solid #262b31; }
QLabel#appTitle { color:#e8ebef; font-size:14px; font-weight:700; padding:2px 0; }
QLabel#appVersion { color:#6f7782; font-size:11px; }
QLabel#navSection { color:#6f7782; font-size:10px; font-weight:700; letter-spacing:1px; padding:12px 10px 4px 10px; }
QPushButton#navButton { text-align:left; background:transparent; color:#b9c0c8; border:1px solid transparent; border-radius:7px; padding:7px 10px; font-weight:600; min-height:18px; }
QPushButton#navButton:hover { background:#1d2126; color:#ffffff; }
QPushButton#navButton:checked { background:#1b2a35; color:#ffffff; border-color:#1f4b63; }
QWidget#pageHeader { background:#14171b; border-bottom:1px solid #262b31; }
QLabel#pageTitle { color:#eef1f4; font-size:17px; font-weight:700; }
QLabel#pageSubtitle { color:#8a929c; font-size:12px; }
QFrame#card { background:#16191d; border:1px solid #262b31; border-radius:10px; }
QFrame#card:hover { border-color:#36506c; }
QFrame#card[active="true"] { border-color:#1f6f96; }
QLabel#cardTitle { color:#e8ebef; font-size:13px; font-weight:700; }
QLabel#cardText { color:#8a929c; }
QLabel#chainArrow { color:#4a525c; font-size:16px; }
QLabel[chip="true"] { border-radius:9px; padding:2px 9px; font-size:11px; font-weight:700; }
QLabel[chip="true"][state="ready"] { background:#0f2e26; color:#34d399; }
QLabel[chip="true"][state="idle"] { background:#1d2126; color:#8a929c; }
QLabel[chip="true"][state="warning"] { background:#33280f; color:#f5b84b; }
QLabel[chip="true"][state="error"] { background:#3a1820; color:#f0687a; }
QLabel[chip="true"][state="busy"] { background:#0d2a3a; color:#38bdf8; }
QWidget#aiPanel { background:#14171b; border-left:1px solid #262b31; }
QPlainTextEdit#log { font-family:Consolas,'Cascadia Mono',monospace; font-size:11px; background:#0c0e11; }
QProgressBar { background:#0c0e11; border:1px solid #262b31; border-radius:6px; height:14px; text-align:center; color:#d9dde3; font-size:11px; }
QProgressBar::chunk { background:#007dbd; border-radius:5px; }
QTableWidget { background:#121418; alternate-background-color:#15181c; }
QTableWidget::item { padding:4px 6px; }
QHeaderView::section { padding:6px 8px; }
QSplitter::handle { background:#0f1114; }
QSplitter::handle:hover { background:#1f4b63; }
QToolButton { color:#d9dde3; background:transparent; border:1px solid transparent; border-radius:6px; padding:4px; }
QToolButton:hover { background:#1d2126; }
QToolButton:checked { background:#1b2a35; border-color:#1f4b63; }
QScrollBar:horizontal { background:#0f1114; height:8px; margin:0; }
QScrollBar::handle:horizontal { background:#3a4048; min-width:24px; border-radius:4px; }
QScrollBar::add-line:horizontal,QScrollBar::sub-line:horizontal { width:0; }
QPushButton { padding:6px 12px; }
QLineEdit,QComboBox,QSpinBox { padding:5px 8px; }
QGroupBox { margin-top:16px; padding:12px 8px 8px; }
)");
    return graphiteStyleSheet(UI::Design::content())+extra;
}
void apply(QApplication& app) {
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QPalette palette;
    palette.setColor(QPalette::Window,QColor("#0f1114"));
    palette.setColor(QPalette::Base,QColor("#121418"));
    palette.setColor(QPalette::AlternateBase,QColor("#15181c"));
    palette.setColor(QPalette::Text,text);
    palette.setColor(QPalette::WindowText,text);
    palette.setColor(QPalette::ButtonText,text);
    palette.setColor(QPalette::Button,QColor("#1d2126"));
    palette.setColor(QPalette::Highlight,accentStrong);
    palette.setColor(QPalette::HighlightedText,Qt::white);
    palette.setColor(QPalette::ToolTipBase,QColor("#1d2126"));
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
