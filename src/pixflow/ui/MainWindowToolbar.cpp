#include "app/ShortcutRegistry.h"
#include "services/StoragePaths.h"
#include "MainWindow.h"
#include "../platform/windows/WindowsPlatform.h"
#include "../capture/ScreenCaptureEngine.h"
#include "../clipboard/ClipboardManager.h"
#include "../clipboard/ClipboardHistory.h"
#include "../viewer/ViewerManager.h"
#include "../selection/SelectionOps.h"
#include "../storage/ProjectSerializer.h"
#include "../hotkeys/HotkeyManager.h"
#include "../hotkeys/BlenderContextMenu.h"
#include "../hotkeys/QuickFavoritesPopup.h"
#include "ClipboardHistoryDialog.h"
#include "RecentCapturesDialog.h"
#include "KeymapWidget.h"
#include <QDialog>

#include <QMenuBar>
#include <QMenu>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QDockWidget>
#include <QTabWidget>
#include <QFileDialog>
#include <QColorDialog>
#include <QMessageBox>
#include <QCloseEvent>
#include <QApplication>
#include <QScreen>
#include <QSettings>
#include <QPainter>
#include <QPainterPath>
#include <QKeyEvent>
#include <windows.h>
#include <windowsx.h>

#include "EditorToolButtons.h"

namespace QuickCanvas {

void MainWindow::rebuildToolsLayout() {
    if (!m_toolContainer || !m_toolGridLayout)
        return;

    QLayoutItem *item;
    while ((item = m_toolGridLayout->takeAt(0)) != nullptr) {
        delete item;
    }

    int cols = m_twoColumnToolbar ? 2 : 1;
    m_toolContainer->setFixedWidth(m_twoColumnToolbar ? 86 : 48);
    m_colToggleBtn->setText(m_twoColumnToolbar ? "◀" : "▶");
    m_colToggleBtn->setToolTip(m_twoColumnToolbar ? "Свернуть в 1 столбик" : "Развернуть в 2 столбика");

    m_toolGridLayout->addWidget(m_colToggleBtn, 0, 0, 1, cols, Qt::AlignCenter);

    int row = 1;
    int col = 0;
    for (auto *btn : m_toolBtnGroup->buttons()) {
        m_toolGridLayout->addWidget(btn, row, col, Qt::AlignCenter);
        col++;
        if (col >= cols) {
            col = 0;
            row++;
        }
    }
}

void MainWindow::setupLeftToolbar() {
    auto *dock = new QDockWidget(this);
    dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    dock->setTitleBarWidget(new QWidget());
    dock->setStyleSheet("QDockWidget { border: none; background-color: #0E131F; }");

    m_toolContainer = new QWidget(dock);
    m_toolContainer->setFixedWidth(48);
    m_toolContainer->setStyleSheet("background-color: #0E131F; border-right: 1px solid #1E2738;");

    auto *mainToolLayout = new QVBoxLayout(m_toolContainer);
    mainToolLayout->setContentsMargins(4, 6, 4, 6);
    mainToolLayout->setSpacing(4);

    m_colToggleBtn = new QPushButton("▶", m_toolContainer);
    m_colToggleBtn->setFixedSize(26, 20);
    m_colToggleBtn->setCursor(Qt::PointingHandCursor);
    m_colToggleBtn->setStyleSheet(
        "QPushButton { background: transparent; border: 1px solid #1E2738; border-radius: 4px; color: "
        "#94A3B8; font-size: 10px; }"
        "QPushButton:hover { background: #1E2D4A; color: #38BDF8; border-color: #38BDF8; }");
    connect(m_colToggleBtn, &QPushButton::clicked, this, [this]() {
        m_twoColumnToolbar = !m_twoColumnToolbar;
        rebuildToolsLayout();
    });

    auto *gridWidget = new QWidget(m_toolContainer);
    gridWidget->setStyleSheet("background: transparent;");
    m_toolGridLayout = new QGridLayout(gridWidget);
    m_toolGridLayout->setContentsMargins(0, 0, 0, 0);
    m_toolGridLayout->setSpacing(4);

    m_toolBtnGroup = new QButtonGroup(this);
    m_toolBtnGroup->setExclusive(true);

    struct ToolDef {
        ToolType type;
        QString cmdId;
        QString fallbackName;
    };

    std::vector<ToolDef> tools = {{ToolType::SelectRect, "tool.select_rect", "Прямоугольное выделение"},
                                  {ToolType::SelectEllipse, "tool.select_ellipse", "Овальное выделение"},
                                  {ToolType::Move, "tool.move", "Перемещение"},
                                  {ToolType::Lasso, "tool.lasso", "Лассо"},
                                  {ToolType::MagicWand, "tool.magic_wand", "Волшебная палочка"},
                                  {ToolType::Brush, "tool.brush", "Кисть"},
                                  {ToolType::Eraser, "tool.eraser", "Ластик"},
                                  {ToolType::FillBucket, "tool.fill", "Заливка"},
                                  {ToolType::Text, "tool.text", "Текст"},
                                  {ToolType::ShapeRect, "tool.shape_rect", "Прямоугольник"},
                                  {ToolType::ShapeEllipse, "tool.shape_ellipse", "Эллипс"},
                                  {ToolType::ShapeArrow, "tool.shape_arrow", "Стрелка"},
                                  {ToolType::ShapeLine, "tool.shape_line", "Линия"},
                                  {ToolType::Crop, "tool.crop", "Обрезка"},
                                  {ToolType::Blur, "tool.blur", "Размытие"},
                                  {ToolType::Pixelate, "tool.pixelate", "Пикселизация"},
                                  {ToolType::ColorPicker, "tool.color_picker", "Пипетка"},
                                  {ToolType::Hand, "tool.hand", "Рука / Панорама"},
                                  {ToolType::Zoom, "tool.zoom", "Лупа / Долли зум"}};

    for (const auto &t : tools) {
        auto *btn = makeEditorToolButton(t.type, t.fallbackName, gridWidget);

        connect(btn, &QToolButton::clicked, this, [this, type = t.type]() {
            m_toolManager.setActiveTool(type, m_docManager.getActiveDocument().get());
        });

        // Attach Blender-style Right-Click Context Menu to tool buttons!
        BlenderContextMenu::attachToWidget(btn, t.cmdId);

        auto *command = HotkeyManager::instance(this).getCommand(t.cmdId);
        if (command && !command->action) {
            auto *shortcutAction = new QAction(this);
            shortcutAction->setProperty("commandId", t.cmdId);
            addAction(shortcutAction);
            connect(shortcutAction, &QAction::triggered, this, [this, id = QString(t.cmdId)]() {
                auto *cmd = HotkeyManager::instance(this).getCommand(id);
                if (cmd && cmd->callback)
                    cmd->callback();
            });
            HotkeyManager::instance(this).setCommandAction(t.cmdId, shortcutAction);
        }
        m_toolButtons[t.type] = btn;
        m_toolBtnGroup->addButton(btn, static_cast<int>(t.type));
    }

    connect(&m_toolManager, &ToolManager::activeToolChanged, this, [this](ITool *tool) {
        if (tool && m_toolBtnGroup) {
            auto *btn = m_toolBtnGroup->button(static_cast<int>(tool->getType()));
            if (btn)
                btn->setChecked(true);
        }
    });

    auto *defaultBtn = m_toolBtnGroup->button(static_cast<int>(ToolType::SelectRect));
    if (defaultBtn)
        defaultBtn->setChecked(true);

    rebuildToolsLayout();
    mainToolLayout->addWidget(gridWidget);
    mainToolLayout->addStretch();

    // Color Swatches
    auto *colorContainer = new QWidget(m_toolContainer);
    colorContainer->setFixedSize(40, 40);
    colorContainer->setStyleSheet("background: transparent;");

    m_bgColorBtn = new QPushButton(colorContainer);
    m_bgColorBtn->setGeometry(12, 12, 24, 24);
    m_bgColorBtn->setStyleSheet("background-color: #FFFFFF; border: 1px solid #334155; border-radius: 4px;");

    m_fgColorBtn = new QPushButton(colorContainer);
    m_fgColorBtn->setGeometry(4, 4, 24, 24);
    m_fgColorBtn->setStyleSheet("background-color: #38BDF8; border: 1px solid #334155; border-radius: 4px;");

    connect(m_fgColorBtn, &QPushButton::clicked, this, [this]() {
        QColor col =
            QColorDialog::getColor(m_toolManager.getForegroundColor(), this, "Выбор основного цвета");
        if (col.isValid())
            m_toolManager.setForegroundColor(col);
    });

    connect(m_bgColorBtn, &QPushButton::clicked, this, [this]() {
        QColor col = QColorDialog::getColor(m_toolManager.getBackgroundColor(), this, "Выбор фонового цвета");
        if (col.isValid())
            m_toolManager.setBackgroundColor(col);
    });

    connect(&m_toolManager, &ToolManager::foregroundColorChanged, this, [this](const QColor &c) {
        m_fgColorBtn->setStyleSheet(
            QString("background-color: %1; border: 1px solid #FFFFFF; border-radius: 4px;").arg(c.name()));
    });

    connect(&m_toolManager, &ToolManager::backgroundColorChanged, this, [this](const QColor &c) {
        m_bgColorBtn->setStyleSheet(
            QString("background-color: %1; border: 1px solid #64748B; border-radius: 4px;").arg(c.name()));
    });

    mainToolLayout->addWidget(colorContainer, 0, Qt::AlignCenter);

    dock->setWidget(m_toolContainer);
    addDockWidget(Qt::LeftDockWidgetArea, dock);
}

void MainWindow::updateToolButtonTooltips() {
    struct ToolMap {
        ToolType type;
        QString cmdId;
    };
    std::vector<ToolMap> mappings = {{ToolType::SelectRect, "tool.select_rect"},
                                     {ToolType::SelectEllipse, "tool.select_ellipse"},
                                     {ToolType::Move, "tool.move"},
                                     {ToolType::Lasso, "tool.lasso"},
                                     {ToolType::MagicWand, "tool.magic_wand"},
                                     {ToolType::Brush, "tool.brush"},
                                     {ToolType::Eraser, "tool.eraser"},
                                     {ToolType::FillBucket, "tool.fill"},
                                     {ToolType::Text, "tool.text"},
                                     {ToolType::ShapeRect, "tool.shape_rect"},
                                     {ToolType::ShapeEllipse, "tool.shape_ellipse"},
                                     {ToolType::ShapeArrow, "tool.shape_arrow"},
                                     {ToolType::ShapeLine, "tool.shape_line"},
                                     {ToolType::Crop, "tool.crop"},
                                     {ToolType::Blur, "tool.blur"},
                                     {ToolType::Pixelate, "tool.pixelate"},
                                     {ToolType::ColorPicker, "tool.color_picker"},
                                     {ToolType::Hand, "tool.hand"},
                                     {ToolType::Zoom, "tool.zoom"}};

    for (const auto &m : mappings) {
        auto it = m_toolButtons.find(m.type);
        if (it != m_toolButtons.end() && it->second) {
            const auto *cmd = HotkeyManager::instance(this).getCommand(m.cmdId);
            if (cmd) {
                QString tip = cmd->name;
                if (!cmd->currentShortcut.isEmpty()) {
                    tip += QString(" (%1)").arg(cmd->currentShortcut.toString(QKeySequence::NativeText));
                }
                it->second->setToolTip(tip);
                UI::ShortcutRegistry::instance().bindWidget(it->second, "pixflow." + QString(m.cmdId));
            }
        }
    }
}

} // namespace QuickCanvas
