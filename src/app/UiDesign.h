#pragma once
#include "VectorIcons.h"
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QTabWidget>
#include <QStyle>
#include <QRegularExpression>
#include <QPalette>

namespace UI::Design {
inline constexpr int controlSize = 40;
inline constexpr int iconSize = 24;
inline constexpr int windowRadius = 14;

// Shared by native chrome and dialog content. Glass remains owned by the canvas;
// these tokens do not start another backdrop capture or animation pipeline.
inline QString buttons() {
    return QStringLiteral(R"(
QPushButton { color:#d6e4f5; background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #172b40,stop:1 #0d1928); border:1px solid #304962; border-radius:8px; padding:8px 14px; font-size:12px; font-weight:600; }
QPushButton:hover { background:#163e60; border-color:#47b9ed; color:white; }
QPushButton:pressed { background:#075e98; border-color:#00d2ff; }
QPushButton:checked, QPushButton[role="primary"] { background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #008dd8,stop:1 #0068ac); border-color:#22c6ff; color:white; }
QPushButton[role="primary"]:hover { background:#009fea; }
QPushButton[role="danger"] { background:#251b29; border-color:#602b35; color:#f4a1ad; }
QPushButton[role="danger"]:hover, QPushButton[role="danger"]:focus { background:#401b27; border-color:#8f3444; color:#ffced5; }
QPushButton[role="danger"]:pressed { background:#662334; border-color:#f15a70; }
QPushButton:disabled { color:#53677d; background:#101c2a; border-color:#223247; }
QPushButton::menu-indicator { subcontrol-position:bottom right; right:5px; bottom:5px; }
)");
}
inline QString content() {
    return QStringLiteral(R"(
QWidget { background:transparent; color:#d6e4f5; font-size:12px; }
QDialog { background:#0d1725; color:#d6e4f5; border:1px solid #304962; border-radius:14px; }
QLabel { background:transparent; }
QTabWidget::pane { background:#101c2b; border:1px solid #2b4158; border-radius:8px; top:4px; }
QTabBar::tab { background:#142438; color:#a6bdd7; border:1px solid #2b4158; border-radius:7px; padding:9px 14px; margin-right:4px; margin-bottom:5px; min-height:18px; font-weight:600; }
QTabBar::tab:hover { background:#1b3651; color:white; }
QTabBar::tab:selected { background:#007dbd; color:white; border-color:#24c4f5; }
QGroupBox { border:1px solid #2b4158; border-radius:10px; margin-top:18px; padding:14px 10px 10px; font-weight:600; color:#9dc7f0; }
QGroupBox::title { subcontrol-origin:margin; left:12px; padding:0 6px; }
QLineEdit,QComboBox,QSpinBox,QDoubleSpinBox,QTextEdit,QPlainTextEdit { background:#0b1420; color:#e2ecfa; border:1px solid #304962; border-radius:7px; padding:7px 10px; selection-background-color:#007dbd; }
QLineEdit:focus,QComboBox:focus,QTextEdit:focus,QPlainTextEdit:focus { border-color:#25baf0; }
QComboBox QAbstractItemView { background:#142438; color:#e2ecfa; selection-background-color:#007dbd; border:1px solid #304962; }
QAbstractItemView { background:#101b2a; alternate-background-color:#132236; color:#d6e4f5; border:1px solid #2b4158; border-radius:8px; outline:0; selection-background-color:#095b89; gridline-color:#22354a; }
QListWidget::item,QTreeWidget::item { padding:9px; border-bottom:1px solid #203148; }
QListWidget::item:selected,QTreeWidget::item:selected { background:#095b89; color:white; }
QHeaderView::section { background:#16283d; color:#adc9e6; padding:10px; border:0; border-bottom:1px solid #304962; font-weight:600; }
QScrollArea { background:transparent; border:0; }
QScrollBar:vertical { background:#0d1725; width:8px; margin:0; }
QScrollBar::handle:vertical { background:#36506c; min-height:24px; border-radius:4px; }
QScrollBar::handle:vertical:hover { background:#259dd0; }
QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical { height:0; }
QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical { background:transparent; }
QCheckBox { spacing:8px; }
QCheckBox::indicator { width:16px; height:16px; border:1px solid #536b87; border-radius:4px; background:#0b1420; }
QCheckBox::indicator:checked { background:#00d2ff; border-color:#38bdf8; image:url(:/icons/checkbox-check.svg); }
QSlider::groove:horizontal { height:6px; border-radius:3px; background:#304962; }
QSlider::sub-page:horizontal { background:#09bdeb; border-radius:3px; }
QSlider::handle:horizontal { background:#9ed8ff; border:1px solid #25baf0; width:14px; margin:-5px 0; border-radius:7px; }
QMenu { background:#101e30; color:#d6e4f5; border:1px solid #304962; padding:6px; }
QMenu::item { padding:9px 24px; border-radius:6px; }
QMenu::item:selected { background:#126391; }
)") + buttons();
}
inline void role(QPushButton* button, const char* value) {
    button->setProperty("role",value);
    button->style()->unpolish(button); button->style()->polish(button);
}
inline void iconButton(QPushButton* button, IconType icon, int size=controlSize) {
    button->setText({}); button->setFixedSize(size,size);
    button->setIcon(VectorIcons::get(icon,iconSize,"#b8d2f0","#ffffff","#e3f4ff"));
    button->setIconSize(QSize(iconSize,iconSize));
    button->setCursor(Qt::PointingHandCursor); button->setAutoDefault(false);
    button->setStyleSheet(buttons()+"QPushButton { padding:0; }");
}
inline QString plainLabel(QString text) {
    // Strip decorative emoji only; action names and hotkeys remain unchanged.
    return text.remove(QRegularExpression(QStringLiteral("^[^A-Za-z0-9А-Яа-яЁё]+"))).trimmed();
}
inline void polishActions(QWidget* root) {
    for(auto* button:root->findChildren<QPushButton*>()) {
        if(button->property("designIconOnly").toBool())continue;
        // The raster editor owns tool-option and typography buttons with compact
        // hit targets; only its surrounding dialog shell uses these action sizes.
        bool embedded=false;
        for(auto* owner=button->parentWidget();owner && owner!=root;owner=owner->parentWidget())
            if(QString::fromLatin1(owner->metaObject()->className()).startsWith("QuickCanvas::")){embedded=true;break;}
        if(embedded)continue;
        button->setCursor(Qt::PointingHandCursor);button->setAutoDefault(false);
        QString text=plainLabel(button->text());
        if(text.isEmpty())continue; // Preserve tools, colour swatches and embedded editor controls.
        button->setText(text);button->setStyleSheet(buttons());button->setMinimumHeight(38);
        IconType icon=IconType::ChevronRight;
        const auto lower=text.toLower();
        if(lower.contains("close") || lower.contains("cancel") || lower=="закрыть" || lower=="отмена") { icon=IconType::WinClose;role(button,"danger"); }
        else if(lower.contains("clear") || lower.contains("delete") || lower.contains("remove")) {icon=IconType::TrashCan;role(button,"danger");}
        else if(lower.contains("save") || lower.contains("export"))icon=IconType::Save;
        else if(lower.contains("copy"))icon=IconType::Copy;
        else if(lower.contains("folder") || lower.contains("browse") || lower.contains("import") || lower.contains("open"))icon=IconType::Folder;
        else if(lower.contains("refresh") || lower.contains("poll"))icon=IconType::ReloadArrow;
        else if(lower.contains("add") || lower.contains("new"))icon=IconType::Plus;
        else if(lower.contains("up"))icon=IconType::ChevronUp;
        else if(lower.contains("down"))icon=IconType::ChevronDown;
        else if(lower.contains("generate") || lower.contains("apply") || lower.contains("применить") || lower.contains("use prompt"))role(button,"primary");
        if(button->objectName()=="addBtn")role(button,"primary");
        button->setIcon(VectorIcons::get(icon,22,"#b8d2f0","#ffffff","#e3f4ff"));button->setIconSize(QSize(22,22));
    }
    for(auto* tabs:root->findChildren<QTabWidget*>())for(int i=0;i<tabs->count();++i)tabs->setTabText(i,plainLabel(tabs->tabText(i)));
}
inline void applyDialog(QDialog* dialog) {
    dialog->setProperty("designSystem","midnight-cyan");
    dialog->setAttribute(Qt::WA_StyledBackground);
    auto palette=dialog->palette();
    palette.setColor(QPalette::Window,QColor("#0d1725"));
    palette.setColor(QPalette::Base,QColor("#101c2b"));
    palette.setColor(QPalette::AlternateBase,QColor("#132236"));
    palette.setColor(QPalette::Text,QColor("#d6e4f5"));
    palette.setColor(QPalette::WindowText,QColor("#d6e4f5"));
    dialog->setPalette(palette);
    dialog->setStyleSheet(content());
    polishActions(dialog);
}
inline QString badge(const QString& color="#b8d2f0") {
    return QString("background:#102034;color:%1;border:1px solid #304962;border-radius:8px;padding:8px 12px;font-size:12px;font-weight:600;").arg(color);
}
}
