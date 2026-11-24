#include "services/ModelCatalog.h"
#include "SpeechModelChoices.h"
#include "ShortcutRegistry.h"
#include "NotificationPreferences.h"
#include <QSignalBlocker>
#include "SettingsControls.h"
#include "FontSettingsList.h"
#include <QListWidget>
#include <QTabBar>
#include "GlassAppearance.h"
#include "HeaderAppearance.h"
#include "DialogChrome.h"
#include "services/StoragePaths.h"
#include "../services/TripoClient.h"
#include "SettingsDialog.h"
#include "VectorIcons.h"
#include "Application.h"
#include "../canvas/CanvasWidget.h"
#include "../services/GeminiClient.h"
#include <QSettings>
#include <QFileDialog>
#include <QDir>
#include <QMessageBox>
#include <QScrollArea>
#include <memory>
#include <vector>
#include "rendering/NodeAppearance.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace UI {

QWidget *SettingsDialog::createAppearanceTab() {
    auto *w = new QWidget;
    w->setObjectName("appearanceSettingsPage");
    auto *layout = new QVBoxLayout(w);
    layout->setContentsMargins(16, 12, 6, 16);
    layout->setSpacing(12);
    const auto combo = [w](const QString &name, const QStringList &values) {
        auto *c = new QComboBox(w);
        c->setObjectName(name);
        c->addItems(values);
        return c;
    };
    const auto numbers = [w](const QString &name, const QList<int> &values) {
        auto *c = new QComboBox(w);
        c->setObjectName(name);
        for (int v : values)
            c->addItem(QString("%1 px").arg(v), v);
        return c;
    };
    const auto section = [&](const QString &name, const QString &description, IconType icon) {
        QVBoxLayout *content = nullptr;
        layout->addWidget(settingSection(name, description, icon, w, &content));
        return content;
    };
    const auto choices = [&](QVBoxLayout *section, const QString &label, QComboBox *value, IconType icon,
                             int columns = 3, bool themes = false) {
        if (!label.isEmpty()) {
            auto *heading = new QLabel(label, w);
            heading->setStyleSheet("font-size:12px;font-weight:600;color:#afc7e0;");
            section->addWidget(heading);
        }
        section->addWidget(settingChoices(value, icon, w, columns, themes));
    };
    auto *panels = section("Panels & Glass", "Choose the panel material and its shared visual effects.",
                           IconType::Cube3D);
    m_panelStyleCombo = new QComboBox(w);
    m_panelStyleCombo->setObjectName("panelStyleCombo");
    m_panelStyleCombo->addItem("Flat — Solid panels", "solid");
    m_panelStyleCombo->addItem("Gradient", "flat");
    m_panelStyleCombo->addItem("Glass Effect — Blurred panels", "glass");
    choices(panels, {}, m_panelStyleCombo, IconType::TwoCapsules, 3);
    m_glassShimmerCheck = new SwitchSetting("Enable Shared Window Shimmer", w);
    m_glassShimmerCheck->setObjectName("glassShimmerEnabled");
    panels->addWidget(m_glassShimmerCheck);
    m_glassBorderCheck = new SwitchSetting("Show Glass Panel Outline", w);
    m_glassBorderCheck->setObjectName("glassBorderEnabled");
    panels->addWidget(m_glassBorderCheck);
    m_glassBorderColorCombo = new QComboBox(w);
    m_glassBorderColorCombo->setObjectName("glassBorderColorCombo");
    for (const auto &pair : {qMakePair("White / Ice Blue", "white"), qMakePair("Gray / Slate", "gray"),
                             qMakePair("Dark Blue", "navy"), qMakePair("Black / Midnight", "black")})
        m_glassBorderColorCombo->addItem(pair.first, pair.second);
    choices(panels, "Outline color", m_glassBorderColorCombo, IconType::Grid2x2, 4);
    // Outline colours only matter while the outline is shown.
    if (auto *colorCards = panels->itemAt(panels->count() - 1)->widget()) {
        colorCards->setEnabled(m_glassBorderCheck->isChecked());
        connect(m_glassBorderCheck, &QCheckBox::toggled, colorCards, &QWidget::setEnabled);
    }
    auto *toolbars = section("Tool Panels", "Shape and behavior of the canvas tool panels (tools, view controls, node palette).",
                             IconType::Grid2x2);
    m_toolbarStyleCombo = new QComboBox(w);
    m_toolbarStyleCombo->setObjectName("toolbarStyleCombo");
    m_toolbarStyleCombo->addItem("Modern (Edge-Docked & Auto-Hide)", "modern");
    m_toolbarStyleCombo->addItem("Classic (Floating)", "classic");
    m_toolbarStyleCombo->setProperty("choiceHints", QStringList{"Edge-docked compact panels: square corners on the window edge, a pin button and auto-collapse on mouse leave",
                                                                "Original floating rounded toolbars with margins from the window edges"});
    choices(toolbars, "Control Panels Style", m_toolbarStyleCombo, IconType::Grid2x2, 2);
    m_toolbarAutoHideCheck = new SwitchSetting("Auto-hide panels on mouse leave", w);
    m_toolbarAutoHideCheck->setObjectName("toolbarAutoHide");
    m_toolbarAutoHideCheck->setToolTip("Auto-hide panels on mouse leave\nModern style only: panels slide off the edge when the cursor leaves and slide back on hover. Use the pin button on a panel to keep it open.");
    toolbars->addWidget(m_toolbarAutoHideCheck);
    connect(m_toolbarStyleCombo, &QComboBox::currentIndexChanged, this, [this](int) {
        m_toolbarAutoHideCheck->setEnabled(m_toolbarStyleCombo->currentData().toString() == "modern");
    });
    auto *visual = section("Visual Theme", "Choose the application color palette.", IconType::PalettePicker);
    m_themeCombo = combo("themeCombo", Theme::names());
    choices(visual, {}, m_themeCombo, IconType::PalettePicker, 4, true);
    m_themeBackgroundCheck=new SwitchSetting("Изменять фон вместе с темой",w);
    m_themeBackgroundCheck->setObjectName("themeBackgrounds");
    m_themeBackgroundCheck->setToolTip("Изменять фон вместе с темой\nВыключено: фон окон, панелей и текстовых полей остаётся Classic; меняются только акценты.");
    visual->addWidget(m_themeBackgroundCheck);
    auto *cursors =
        section("Cursor Style", "Choose the canvas pointer appearance.", IconType::CursorSkinArrow);
    m_cursorSkinCombo = combo("cursorSkinCombo", {"System", "Rounded Gradient"});
    choices(cursors, {}, m_cursorSkinCombo, IconType::CursorSkinArrow, 2);
    auto *wires =
        section("Connections", "Choose how connections travel between nodes.", IconType::SplineWire);
    m_wireStyleCombo =
        combo("wireStyleCombo", {"Cubic Bezier Spline", "Orthogonal (Right-Angle)", "Straight Line"});
    choices(wires, {}, m_wireStyleCombo, IconType::SplineWire);
    m_evenlySpacedPortsCheck = new SwitchSetting("Evenly space node ports", w);
    m_evenlySpacedPortsCheck->setToolTip("Place ports at equal intervals along each side. Ports aligned with text or image fields keep their positions.");
    wires->addWidget(m_evenlySpacedPortsCheck);
    auto *notices =
        section("Notifications", "Popup visibility and duration. The header bell controls the same setting.",
                IconType::NotificationBell);
    // Item order matches NotificationPreferences::Mode; the cards are laid out None | All, Important below.
    m_notificationModeCombo=combo("notificationMode",{"All notifications","No notifications","Important notifications only"});
    m_notificationModeCombo->setProperty("choiceOrder",QVariantList{1,0,2});
    m_notificationModeCombo->setProperty("choiceIcons",QVariantList{int(IconType::NotificationBell),int(IconType::NotificationBellMinus),int(IconType::NotificationBellCheck)});
    m_notificationModeCombo->setProperty("choiceHints",QStringList{"Show every popup message","Hide all popup messages","Show only errors and key results"});
    choices(notices, {}, m_notificationModeCombo, IconType::NotificationBell, 2);
    auto *timing = new QHBoxLayout;
    timing->addWidget(new QLabel("Display duration", w));
    m_notificationDurationSlider = new QSlider(Qt::Horizontal, w);
    m_notificationDurationSlider->setObjectName("notificationDurationSeconds");
    m_notificationDurationSlider->setRange(1, 10);
    m_notificationDurationSlider->setSingleStep(1);
    timing->addWidget(m_notificationDurationSlider, 1);
    m_notificationDurationLabel = new QLabel(w);
    m_notificationDurationLabel->setMinimumWidth(40);
    timing->addWidget(m_notificationDurationLabel);
    connect(m_notificationDurationSlider, &QSlider::valueChanged, this,
            [this](int value) { m_notificationDurationLabel->setText(QString("%1 s").arg(value)); });
    notices->addLayout(timing);
    auto* drops=section("Image drag and drop", "Choose how images are added to empty canvas space.", IconType::Image);
    m_imageDropMenuCombo=combo("imageDropMenuCombo", {"Disabled", "Menu after dropping with Shift", "Menu while holding Shift"});
    m_imageDropMenuCombo->setToolTip("Hold Shift when releasing images over empty canvas space to choose the new node type. Dropping onto an existing node keeps its usual behavior.");
    choices(drops,"Drop menu",m_imageDropMenuCombo,IconType::MenuBurger,3);
    // Same items as the Shift drop menu; the chosen node is created by a plain drop on empty canvas.
    m_imageDropDefaultCombo=combo("imageDropDefaultCombo", {"Image Viewer", "Image Input", "AI Image Editor", "Note — References", "Image without a node", "Icon Converter"});
    m_imageDropDefaultCombo->setProperty("choiceIcons",QVariantList{int(IconType::Eye),int(IconType::Image),int(IconType::CropPen),int(IconType::Document),int(IconType::Cube3D)});
    m_imageDropDefaultCombo->setToolTip("The node created when images are dropped on empty canvas space without Shift.");
    choices(drops,"Default node",m_imageDropDefaultCombo,IconType::Image,3);
    auto *navigation = section("Canvas Navigation", "How the canvas responds to the mouse wheel.", IconType::Eye);
    m_smoothZoomCheck = new SwitchSetting("Smooth zoom (ease in / out on the mouse wheel)", w);
    m_smoothZoomCheck->setObjectName("smoothZoom");
    m_smoothZoomCheck->setToolTip("Smooth zoom\nThe wheel glides to the next zoom step in about 0.15 s instead of jumping. Off: instant steps.");
    navigation->addWidget(m_smoothZoomCheck);
    auto *nodes =
        section("Node Appearance", "Node icons, controls, corners and hover behavior.", IconType::Grid2x2);
    m_nodeIconStyleCombo = new QComboBox(w);
    m_nodeIconStyleCombo->setObjectName("nodeIconStyleCombo");
    m_nodeIconStyleCombo->addItem("Outline — Contour icons", "outline");
    m_nodeIconStyleCombo->addItem("Flat Filled — Solid icons", "filled");
    choices(nodes, "Header icons", m_nodeIconStyleCombo, IconType::Cube3D, 2);
    m_nodeButtonSizeCombo = numbers("nodeButtonSizeCombo", {32, 24, 18});
    choices(nodes, "Header button size", m_nodeButtonSizeCombo, IconType::Grid2x2);
    m_nodeButtonRadiusCombo = numbers("nodeButtonRadiusCombo", {0, 3, 7, 10});
    choices(nodes, "Button corner radius", m_nodeButtonRadiusCombo, IconType::TwoCapsules, 4);
    m_nodeFrameRadiusCombo = numbers("nodeFrameRadiusCombo", {0, 8, 15, 22});
    choices(nodes, "Node corner radius", m_nodeFrameRadiusCombo, IconType::Grid2x2, 4);
    m_hoverHighlightCheck = new SwitchSetting("Highlight nodes on hover", w);
    m_hoverHighlightCheck->setObjectName("nodeGlowEnabled");
    nodes->addWidget(m_hoverHighlightCheck);
    m_hoverBringToFrontCheck=new SwitchSetting("Bring nodes to front on hover",w);
    m_hoverBringToFrontCheck->setObjectName("nodeHoverBringToFront");
    nodes->addWidget(m_hoverBringToFrontCheck);
    auto *headers =
        section("App & Modal Headers", "Shared control sizes for the main window and modal title bars.",
                IconType::WinMaximize);
    m_windowHeaderSizeCombo = numbers("windowHeaderSizeCombo", {18, 24, 32});
    choices(headers, "Button size", m_windowHeaderSizeCombo, IconType::Grid2x2);
    m_windowHeaderRadiusCombo = numbers("windowHeaderRadiusCombo", {0, 3, 7, 10});
    choices(headers, "Button corner radius", m_windowHeaderRadiusCombo, IconType::TwoCapsules, 4);
    auto *fonts = section("Typography", "Choose text fonts and size independently from the panel controls.",
                          IconType::LetterT);
    m_fontFamilyCombo = combo("fontFamilyCombo", App::Application::getAvailableFontFamilies());
    m_fontFamilyCombo->hide();
    m_fontStyleCombo=new QComboBox(w);m_fontStyleCombo->setObjectName("fontStyleCombo");m_fontStyleCombo->addItem("Regular");m_fontStyleCombo->hide();
    fonts->addWidget(new FontSettingsList(m_fontFamilyCombo,m_fontStyleCombo,w));
    m_fontSizeCombo =
        combo("fontSizeCombo", {"9 pt (Compact)", "9.5 pt", "10 pt (Default)", "10.5 pt", "11 pt (Medium)",
                                "12 pt (Large)", "13 pt", "14 pt (Extra Large)"});
    auto* fontSizeRow=new QHBoxLayout; fontSizeRow->addWidget(new QLabel("Размер интерфейса",w));fontSizeRow->addWidget(m_fontSizeCombo,1);fonts->addLayout(fontSizeRow);
    m_nodeFieldFontSizeCombo=combo("nodeFieldFontSizeCombo",{"8 pt","9.5 pt","10 pt","11 pt","12 pt","14 pt","16 pt","18 pt","24 pt"});
    auto* fieldSizeRow=new QHBoxLayout;fieldSizeRow->addWidget(new QLabel("Текст в полях нод",w));fieldSizeRow->addWidget(m_nodeFieldFontSizeCombo,1);fonts->addLayout(fieldSizeRow);
    m_adaptiveNodeFieldFontCheck=new SwitchSetting("Адаптивный шрифт полей при отдалении холста",w);
    m_adaptiveNodeFieldFontCheck->setObjectName("adaptiveNodeFieldFont");fonts->addWidget(m_adaptiveNodeFieldFontCheck);
    m_adaptiveNodeTitleFontCheck=new SwitchSetting("Adaptive node title font when zooming out",w);
    m_adaptiveNodeTitleFontCheck->setObjectName("adaptiveNodeTitleFont");
    fonts->addWidget(m_adaptiveNodeTitleFontCheck);
    layout->addStretch();
    auto *scroll = new QScrollArea;
    scroll->setObjectName("appearanceSettingsScroll");
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(w);
    return scroll;
}

} // namespace UI
