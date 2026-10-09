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

namespace QuickCanvas {

namespace {

// ============================================================================
// SettingsIconBtn (Crisp Vector Gear)
// ============================================================================
class SettingsIconBtn : public QPushButton {
public:
    SettingsIconBtn(QWidget* parent = nullptr) : QPushButton(parent) {
        setFixedSize(28, 28);
        setCursor(Qt::PointingHandCursor);
        setToolTip("Настройки редактора");
        setFocusPolicy(Qt::NoFocus);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QRect r = rect();
        bool hovered = underMouse();
        QColor bg = hovered ? QColor(30, 45, 74) : QColor(20, 28, 42);
        p.setBrush(bg);
        p.setPen(QPen(hovered ? QColor(56, 189, 248) : QColor(31, 41, 61), 1));
        p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 5, 5);

        QColor iconColor = hovered ? QColor(56, 189, 248) : QColor(148, 163, 184);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(iconColor, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        int cx = r.center().x();
        int cy = r.center().y();
        p.drawEllipse(cx - 3, cy - 3, 6, 6);
        for (int i = 0; i < 8; ++i) {
            double angle = i * 3.14159265 / 4.0;
            double x1 = cx + std::cos(angle) * 3.8;
            double y1 = cy + std::sin(angle) * 3.8;
            double x2 = cx + std::cos(angle) * 5.8;
            double y2 = cy + std::sin(angle) * 5.8;
            p.drawLine(QPointF(x1, y1), QPointF(x2, y2));
        }
    }
};

} // anonymous namespace

// ============================================================================
// EditorToolButton (Crisp Vector Tool Icons)
// ============================================================================
class EditorToolButton : public QToolButton {
public:
    EditorToolButton(ToolType type, const QString& tooltip, QWidget* parent = nullptr)
        : QToolButton(parent), m_type(type) {
        setToolTip(tooltip);
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFixedSize(36, 32);
    }

    ToolType getToolType() const { return m_type; }

protected:
    void paintEvent(QPaintEvent* /*event*/) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        QRect r = rect();
        bool checked = isChecked();
        bool hovered = underMouse();

        QColor bg = checked ? QColor(30, 64, 175) : (hovered ? QColor(26, 36, 54) : Qt::transparent);
        QColor border = checked ? QColor(56, 189, 248) : (hovered ? QColor(43, 60, 90) : Qt::transparent);

        if (bg != Qt::transparent) {
            p.setBrush(bg);
            p.setPen(QPen(border, 1));
            p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 5, 5);
        }

        QColor iconColor = checked ? QColor(255, 255, 255) : (hovered ? QColor(241, 245, 249) : QColor(148, 163, 184));
        p.setPen(QPen(iconColor, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

        int cx = r.center().x();
        int cy = r.center().y();

        switch (m_type) {
            case ToolType::SelectRect: {
                p.setPen(QPen(iconColor, 1.3, Qt::DashLine));
                p.drawRect(cx - 6, cy - 6, 12, 12);
                break;
            }
            case ToolType::SelectEllipse: {
                p.setPen(QPen(iconColor, 1.3, Qt::DashLine));
                p.drawEllipse(cx - 6, cy - 6, 12, 12);
                break;
            }
            case ToolType::Move: {
                p.drawLine(cx - 6, cy, cx + 6, cy);
                p.drawLine(cx, cy - 6, cx, cy + 6);
                p.drawLine(cx - 6, cy, cx - 4, cy - 2);
                p.drawLine(cx - 6, cy, cx - 4, cy + 2);
                p.drawLine(cx + 6, cy, cx + 4, cy - 2);
                p.drawLine(cx + 6, cy, cx + 4, cy + 2);
                p.drawLine(cx, cy - 6, cx - 2, cy - 4);
                p.drawLine(cx, cy - 6, cx + 2, cy - 4);
                p.drawLine(cx, cy + 6, cx - 2, cy + 4);
                p.drawLine(cx, cy + 6, cx + 2, cy + 4);
                break;
            }
            case ToolType::Lasso: {
                p.drawEllipse(cx - 5, cy - 4, 10, 9);
                p.drawLine(cx + 2, cy + 4, cx + 5, cy + 7);
                break;
            }
            case ToolType::MagicWand: {
                p.drawLine(cx - 5, cy + 5, cx + 3, cy - 3);
                p.drawLine(cx + 3, cy - 6, cx + 3, cy - 3);
                p.drawLine(cx + 3, cy - 3, cx + 6, cy - 3);
                break;
            }
            case ToolType::Brush: {
                p.drawLine(cx - 4, cy + 4, cx + 3, cy - 3);
                p.drawEllipse(cx + 1, cy - 6, 4, 4);
                break;
            }
            case ToolType::Eraser: {
                p.drawRect(cx - 5, cy - 4, 10, 8);
                p.drawLine(cx - 2, cy - 4, cx - 2, cy + 4);
                break;
            }
            case ToolType::FillBucket: {
                p.drawRect(cx - 4, cy - 4, 8, 8);
                p.drawLine(cx - 4, cy - 4, cx - 2, cy - 7);
                p.drawEllipse(cx + 4, cy + 3, 2, 2);
                break;
            }
            case ToolType::Text: {
                QFont f = p.font();
                f.setBold(true);
                f.setPointSize(11);
                p.setFont(f);
                p.drawText(r, Qt::AlignCenter, "T");
                break;
            }
            case ToolType::ShapeRect: {
                p.drawRect(cx - 6, cy - 5, 12, 10);
                break;
            }
            case ToolType::ShapeEllipse: {
                p.drawEllipse(cx - 6, cy - 5, 12, 10);
                break;
            }
            case ToolType::ShapeArrow: {
                p.drawLine(cx - 6, cy, cx + 6, cy);
                p.drawLine(cx + 6, cy, cx + 2, cy - 4);
                p.drawLine(cx + 6, cy, cx + 2, cy + 4);
                break;
            }
            case ToolType::ShapeLine: {
                p.drawLine(cx - 6, cy + 5, cx + 6, cy - 5);
                break;
            }
            case ToolType::Crop: {
                p.drawRect(cx - 4, cy - 4, 8, 8);
                p.drawLine(cx - 7, cy - 4, cx + 3, cy - 4);
                p.drawLine(cx + 4, cy - 7, cx + 4, cy + 3);
                break;
            }
            case ToolType::Blur: {
                p.drawArc(cx - 4, cy - 2, 8, 8, 0, 180 * 16);
                p.drawLine(cx - 4, cy + 2, cx, cy - 6);
                p.drawLine(cx + 4, cy + 2, cx, cy - 6);
                break;
            }
            case ToolType::Pixelate: {
                p.drawRect(cx - 5, cy - 5, 5, 5);
                p.drawRect(cx, cy - 5, 5, 5);
                p.drawRect(cx - 5, cy, 5, 5);
                p.drawRect(cx, cy, 5, 5);
                break;
            }
            case ToolType::ColorPicker: {
                p.drawLine(cx - 4, cy + 4, cx + 3, cy - 3);
                p.drawLine(cx + 1, cy - 5, cx + 5, cy - 1);
                p.drawPoint(cx - 5, cy + 5);
                break;
            }
            case ToolType::Hand: {
                // Open hand: palm and fingers
                p.drawRoundedRect(cx - 5, cy - 1, 10, 7, 2, 2); // palm
                p.drawLine(cx - 4, cy - 1, cx - 4, cy - 6); // index
                p.drawLine(cx - 1, cy - 1, cx - 1, cy - 7); // middle
                p.drawLine(cx + 2, cy - 1, cx + 2, cy - 6); // ring
                p.drawLine(cx + 5, cy - 1, cx + 5, cy - 4); // pinky
                p.drawLine(cx - 5, cy + 3, cx - 7, cy + 1); // thumb
                break;
            }
            case ToolType::Zoom: {
                // Magnifying glass with + in center
                p.drawEllipse(cx - 6, cy - 6, 9, 9);
                p.drawLine(cx + 1, cy + 1, cx + 6, cy + 6); // handle
                p.drawLine(cx - 3, cy - 1.5, cx + 0, cy - 1.5); // + horizontal
                p.drawLine(cx - 1.5, cy - 3, cx - 1.5, cy + 0); // + vertical
                break;
            }
        }
    }

private:
    ToolType m_type;
};

// ============================================================================
// MainWindow implementation
// ============================================================================
MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent) {
    setWindowFlags(Qt::Widget);
    auto* keymap = new HotkeyManager(this);
    keymap->setObjectName("pixflowKeymap");
    setObjectName("rasterEditor");
    setStyleSheet("QWidget { background: #111827; color: #e2e8f0; } QMenu { background: #111827; border: 1px solid #28374d; } QMenu::item:selected { background: #0284c7; } QToolButton, QPushButton { background: #1e293b; border: 1px solid #334155; border-radius: 4px; padding: 4px; } QToolButton:checked { background: #0284c7; } QDockWidget::title { background: #1e293b; padding: 5px; } QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox { min-width: 0px; background: #0f172a; color: #e2e8f0; border: 1px solid #334155; padding: 3px; }");
    setWindowTitle("Image Editor");
    setWindowIcon(QIcon(":/app.ico"));
    resize(1400, 880);
    setMinimumSize(640, 420);

    setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowNestedDocks);
    setCorner(Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);
    setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);

    m_autosaveManager = std::make_unique<AutosaveManager>(&m_docManager, this);

    setupTopBar();
    setupCentralCanvas();
    setupLeftToolbar();
    setupRightDock();
    setupStatusBar();
    // Tray and global shortcuts belong to Prompt Modifier.

    connect(&m_docManager, &DocumentManager::documentAdded, this, &MainWindow::onDocumentAdded);
    connect(&m_docManager, &DocumentManager::documentClosed, this, &MainWindow::onDocumentClosed);
    connect(&m_docManager, &DocumentManager::activeDocumentChanged, this, &MainWindow::onActiveDocumentChanged);

    connect(&HotkeyManager::instance(this), &HotkeyManager::shortcutChanged, this, &MainWindow::updateToolButtonTooltips);
    connect(&HotkeyManager::instance(this), &HotkeyManager::allShortcutsReset, this, &MainWindow::updateToolButtonTooltips);

    ClipboardHistory::instance().initialize();
    updateToolButtonTooltips();
}

MainWindow::~MainWindow() {
    if (m_autosaveManager) m_autosaveManager->stop();
}

void MainWindow::registerAllCommands(QMenuBar* menuBarWidget) {
    auto& hk = HotkeyManager::instance(this);

    // 1. Tools registration
    hk.registerCommand("tool.select_rect", "Инструменты", "Прямоугольное выделение", "Выделение прямоугольной области", QKeySequence("M"), [this]() {
        m_toolManager.setActiveTool(ToolType::SelectRect, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.select_ellipse", "Инструменты", "Овальное выделение", "Выделение овальной/эллиптической области", QKeySequence("Shift+M"), [this]() {
        m_toolManager.setActiveTool(ToolType::SelectEllipse, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.move", "Инструменты", "Перемещение (Move)", "Перемещение слоев и содержимого", QKeySequence("V"), [this]() {
        m_toolManager.setActiveTool(ToolType::Move, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.lasso", "Инструменты", "Лассо (Lasso)", "Свободное выделение контура", QKeySequence("L"), [this]() {
        m_toolManager.setActiveTool(ToolType::Lasso, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.magic_wand", "Инструменты", "Волшебная палочка (Magic Wand)", "Выделение смежных пикселей по цвету", QKeySequence("W"), [this]() {
        m_toolManager.setActiveTool(ToolType::MagicWand, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.brush", "Инструменты", "Кисть (Brush)", "Рисование кистью по активному слою", QKeySequence("B"), [this]() {
        m_toolManager.setActiveTool(ToolType::Brush, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.eraser", "Инструменты", "Ластик (Eraser)", "Стирание пикселей", QKeySequence("E"), [this]() {
        m_toolManager.setActiveTool(ToolType::Eraser, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.fill", "Инструменты", "Заливка (Fill Bucket)", "Заливка сплошным цветом", QKeySequence("G"), [this]() {
        m_toolManager.setActiveTool(ToolType::FillBucket, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.text", "Инструменты", "Текст (Text Tool)", "Добавление текстовых блоков", QKeySequence("T"), [this]() {
        m_toolManager.setActiveTool(ToolType::Text, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.shape_rect", "Инструменты", "Прямоугольник (Shape)", "Рисование векторного прямоугольника", QKeySequence("U"), [this]() {
        m_toolManager.setActiveTool(ToolType::ShapeRect, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.shape_ellipse", "Инструменты", "Эллипс (Shape)", "Рисование векторного эллипса", QKeySequence("Shift+U"), [this]() {
        m_toolManager.setActiveTool(ToolType::ShapeEllipse, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.shape_arrow", "Инструменты", "Стрелка (Arrow)", "Рисование направляющей стрелки", QKeySequence("A"), [this]() {
        m_toolManager.setActiveTool(ToolType::ShapeArrow, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.shape_line", "Инструменты", "Линия (Line)", "Рисование прямой линии", QKeySequence(), [this]() {
        m_toolManager.setActiveTool(ToolType::ShapeLine, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.crop", "Инструменты", "Обрезка холста (Crop)", "Кадрирование холста", QKeySequence("C"), [this]() {
        m_toolManager.setActiveTool(ToolType::Crop, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.blur", "Инструменты", "Размытие (Blur Censor)", "Цензурирование размытием", QKeySequence("Ctrl+B"), [this]() {
        m_toolManager.setActiveTool(ToolType::Blur, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.pixelate", "Инструменты", "Пикселизация (Pixelate Censor)", "Цензурирование пикселизацией", QKeySequence("Ctrl+P"), [this]() {
        m_toolManager.setActiveTool(ToolType::Pixelate, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.color_picker", "Инструменты", "Пипетка (Color Picker)", "Взятие цвета с холста", QKeySequence("I"), [this]() {
        m_toolManager.setActiveTool(ToolType::ColorPicker, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.hand", "Инструменты", "Рука / Панорама (Hand)", "Перемещение холста", QKeySequence("H"), [this]() {
        m_toolManager.setActiveTool(ToolType::Hand, m_docManager.getActiveDocument().get());
    });
    hk.registerCommand("tool.zoom", "Инструменты", "Лупа / Долли зум (Zoom)", "Масштабирование холста", QKeySequence("Z"), [this]() {
        m_toolManager.setActiveTool(ToolType::Zoom, m_docManager.getActiveDocument().get());
    });

    // Helper macro to register QAction
    auto addMenuAction = [&](QMenu* menu, const QString& id, const QString& category, const QString& name, const QString& desc, const QKeySequence& defSeq, auto memberSlot) -> QAction* {
        auto* act = menu->addAction(name, this, memberSlot);
        act->setProperty("commandId", id);
        addAction(act);
        hk.registerAction(id, category, name, desc, defSeq, act);
        return act;
    };

    // Файл
    auto* menuFile = menuBarWidget->addMenu("Файл");
    addMenuAction(menuFile, "file.new", "Файл", "Создать новый...", "Создать новый пустой холст", QKeySequence::New, &MainWindow::newDocument);
    addMenuAction(menuFile, "file.capture_area", "Файл", "Сделать скриншот области", "Захватить выделенную область экрана", QKeySequence("Ctrl+Shift+S"), &MainWindow::startRegionCapture);
    addMenuAction(menuFile, "file.capture_full", "Файл", "Снимок всего экрана", "Захватить полный экран", QKeySequence("Ctrl+Shift+3"), &MainWindow::captureFullScreen);
    menuFile->addSeparator();
    addMenuAction(menuFile, "file.open", "Файл", "Открыть изображение...", "Открыть изображение или проект", QKeySequence::Open, &MainWindow::openFile);
    addMenuAction(menuFile, "file.recent", "Файл", "Недавние снимки и проекты...", "Открыть менеджер недавних снимков", QKeySequence(), &MainWindow::showRecentCaptures);
    menuFile->addSeparator();
    addMenuAction(menuFile, "file.save", "Файл", "Сохранить", "Сохранить текущий проект или изображение", QKeySequence::Save, &MainWindow::saveFile);
    addMenuAction(menuFile, "file.save_as", "Файл", "Сохранить как...", "Сохранить проект под новым именем", QKeySequence("Ctrl+Shift+Alt+S"), &MainWindow::saveFileAs);
    addMenuAction(menuFile, "file.export", "Файл", "Экспорт в PNG...", "Экспорт готового изображения в файл", QKeySequence("Ctrl+E"), &MainWindow::exportImage);
    menuFile->addSeparator();
    addMenuAction(menuFile, "file.quick_favorites", "Файл", "Быстрое избранное (Quick Favorites)", "Открыть меню быстрого избранного", QKeySequence("Q"), &MainWindow::showQuickFavorites);
    menuFile->addSeparator();
    addMenuAction(menuFile, "file.quit", "Файл", "Выход", "Закрыть редактор PixFlow", QKeySequence(), [this]() { window()->close(); });
    BlenderContextMenu::attachToMenu(menuFile);

    // Правка
    auto* menuEdit = menuBarWidget->addMenu("Правка");
    addMenuAction(menuEdit, "edit.undo", "Правка", "Отменить", "Отменить предыдущее действие", QKeySequence::Undo, [this]() {
        auto doc = m_docManager.getActiveDocument();
        if (doc) doc->getUndoStack().undo();
    });
    addMenuAction(menuEdit, "edit.redo", "Правка", "Повторить", "Повторить отмененное действие", QKeySequence::Redo, [this]() {
        auto doc = m_docManager.getActiveDocument();
        if (doc) doc->getUndoStack().redo();
    });
    menuEdit->addSeparator();
    addMenuAction(menuEdit, "edit.copy", "Правка", "Копировать сведено (Merged Copy)", "Скопировать композитное изображение в буфер", QKeySequence::Copy, &MainWindow::copyMerged);
    addMenuAction(menuEdit, "edit.paste", "Правка", "Вставить как слой", "Вставить изображение из буфера как новый слой", QKeySequence::Paste, &MainWindow::pasteClipboard);
    addMenuAction(menuEdit, "edit.clipboard_history", "Правка", "История буфера обмена...", "Открыть панель истории буфера обмена", QKeySequence("Ctrl+Shift+V"), &MainWindow::showClipboardHistory);
    menuEdit->addSeparator();
    addMenuAction(menuEdit, "edit.cut_to_layer", "Правка", "Вырезать выделение в новый слой", "Вырезать пиксели в отдельный слой", QKeySequence("Ctrl+Shift+J"), &MainWindow::cutSelectionToLayer);
    addMenuAction(menuEdit, "edit.delete", "Правка", "Очистить выделенное / Удалить слой", "Очистить пиксели или удалить слой", QKeySequence::Delete, &MainWindow::deleteSelection);
    BlenderContextMenu::attachToMenu(menuEdit);

    // Изображение
    auto* menuImage = menuBarWidget->addMenu("Изображение");
    addMenuAction(menuImage, "image.crop_to_selection", "Изображение", "Обрезать по выделению", "Кадрировать весь холст по границам текущего выделения", QKeySequence(), [this]() {
        auto doc = m_docManager.getActiveDocument();
        if (doc && !doc->getSelectionMask().isEmpty()) {
            QRect r = doc->getSelectionMask().getBoundingRect();
            if (!r.isEmpty()) {
                for (const auto& layer : doc->getLayerStack().getLayers()) {
                    layer->setPosition(layer->getPosition() - r.topLeft());
                }
                doc->setSize(r.size());
                doc->getSelectionMask().clear();
                emit doc->contentChanged();
            }
        }
    });
    BlenderContextMenu::attachToMenu(menuImage);

    // Слой
    auto* menuLayer = menuBarWidget->addMenu("Слой");
    addMenuAction(menuLayer, "layer.extract", "Слой", "Создать слой из выделения", "Скопировать выделенную область в новый слой", QKeySequence("Ctrl+J"), &MainWindow::extractSelectionToLayer);
    addMenuAction(menuLayer, "layer.duplicate", "Слой", "Дублировать слой", "Создать копию активного слоя", QKeySequence(), [this]() {
        auto doc = m_docManager.getActiveDocument();
        if (doc) {
            int idx = doc->getLayerStack().getActiveIndex();
            if (idx >= 0) doc->getLayerStack().duplicateLayer(idx);
        }
    });
    addMenuAction(menuLayer, "layer.merge_down", "Слой", "Объединить с предыдущим", "Слить активный слой со слоем ниже", QKeySequence(), [this]() {
        auto doc = m_docManager.getActiveDocument();
        if (doc) {
            int idx = doc->getLayerStack().getActiveIndex();
            if (idx > 0) doc->getLayerStack().mergeDown(idx, doc->getSize());
        }
    });
    addMenuAction(menuLayer, "layer.flatten", "Слой", "Свести все слои (Flatten)", "Объединить все слои в один", QKeySequence(), [this]() {
        auto doc = m_docManager.getActiveDocument();
        if (doc) doc->getLayerStack().flatten(doc->getSize());
    });
    BlenderContextMenu::attachToMenu(menuLayer);

    // Выделение
    auto* menuSelect = menuBarWidget->addMenu("Выделение");
    addMenuAction(menuSelect, "select.all", "Выделение", "Выделить всё", "Выделить весь холст", QKeySequence("Ctrl+A"), [this]() {
        auto doc = m_docManager.getActiveDocument();
        if (doc) {
            doc->getSelectionMask().selectAll();
            emit doc->contentChanged();
        }
    });
    addMenuAction(menuSelect, "select.deselect", "Выделение", "Снять выделение", "Сбросить текущее выделение", QKeySequence("Ctrl+D"), [this]() {
        auto doc = m_docManager.getActiveDocument();
        if (doc) {
            doc->getSelectionMask().clear();
            emit doc->contentChanged();
        }
    });
    addMenuAction(menuSelect, "select.invert", "Выделение", "Инвертировать", "Инвертировать область выделения", QKeySequence("Ctrl+Shift+I"), [this]() {
        auto doc = m_docManager.getActiveDocument();
        if (doc) {
            doc->getSelectionMask().invert();
            emit doc->contentChanged();
        }
    });
    BlenderContextMenu::attachToMenu(menuSelect);

    // Вид
    auto* menuView = menuBarWidget->addMenu("Вид");
    addMenuAction(menuView, "view.actual_size", "Вид", "100% масштаб", "Установить 100% масштаб холста", QKeySequence("1"), [this]() {
        if (m_canvasWidget) m_canvasWidget->zoomToActual();
    });
    addMenuAction(menuView, "view.fit", "Вид", "Поместить в окно", "Масштабировать холст по размеру окна", QKeySequence("0"), [this]() {
        if (m_canvasWidget) m_canvasWidget->zoomToFit();
    });
    addMenuAction(menuView, "view.mini_viewer", "Вид", "Плавающий просмотрщик", "Открыть изображение в плавающем мини-окне", QKeySequence(), [this]() {
        auto doc = m_docManager.getActiveDocument();
        if (doc) {
            openViewer(doc->renderComposite(), doc->getTitle());
        }
    });
    BlenderContextMenu::attachToMenu(menuView);

    // Инструменты в меню
    auto* menuTools = menuBarWidget->addMenu("Инструменты");
    addMenuAction(menuTools, "tool.move", "Инструменты", "Перемещение (V)", "Выбрать инструмент Перемещение", QKeySequence("V"), [this]() { m_toolManager.setActiveTool(ToolType::Move, m_docManager.getActiveDocument().get()); });
    addMenuAction(menuTools, "tool.select_rect", "Инструменты", "Выделение (M)", "Выбрать инструмент Прямоугольное выделение", QKeySequence("M"), [this]() { m_toolManager.setActiveTool(ToolType::SelectRect, m_docManager.getActiveDocument().get()); });
    addMenuAction(menuTools, "tool.magic_wand", "Инструменты", "Волшебная палочка (W)", "Выбрать инструмент Волшебная палочка", QKeySequence("W"), [this]() { m_toolManager.setActiveTool(ToolType::MagicWand, m_docManager.getActiveDocument().get()); });
    addMenuAction(menuTools, "tool.brush", "Инструменты", "Кисть (B)", "Выбрать инструмент Кисть", QKeySequence("B"), [this]() { m_toolManager.setActiveTool(ToolType::Brush, m_docManager.getActiveDocument().get()); });
    addMenuAction(menuTools, "tool.eraser", "Инструменты", "Ластик (E)", "Выбрать инструмент Ластик", QKeySequence("E"), [this]() { m_toolManager.setActiveTool(ToolType::Eraser, m_docManager.getActiveDocument().get()); });
    addMenuAction(menuTools, "tool.fill", "Инструменты", "Заливка (G)", "Выбрать инструмент Заливка", QKeySequence("G"), [this]() { m_toolManager.setActiveTool(ToolType::FillBucket, m_docManager.getActiveDocument().get()); });
    addMenuAction(menuTools, "tool.text", "Инструменты", "Текст (T)", "Выбрать инструмент Текст", QKeySequence("T"), [this]() { m_toolManager.setActiveTool(ToolType::Text, m_docManager.getActiveDocument().get()); });
    addMenuAction(menuTools, "tool.shape_rect", "Инструменты", "Прямоугольник (U)", "Выбрать инструмент Фигура: Прямоугольник", QKeySequence("U"), [this]() { m_toolManager.setActiveTool(ToolType::ShapeRect, m_docManager.getActiveDocument().get()); });
    addMenuAction(menuTools, "tool.shape_arrow", "Инструменты", "Стрелка (A)", "Выбрать инструмент Стрелка", QKeySequence("A"), [this]() { m_toolManager.setActiveTool(ToolType::ShapeArrow, m_docManager.getActiveDocument().get()); });
    addMenuAction(menuTools, "tool.color_picker", "Инструменты", "Пипетка (I)", "Выбрать инструмент Пипетка", QKeySequence("I"), [this]() { m_toolManager.setActiveTool(ToolType::ColorPicker, m_docManager.getActiveDocument().get()); });
    addMenuAction(menuTools, "tool.hand", "Инструменты", "Рука (H)", "Выбрать инструмент Рука", QKeySequence("H"), [this]() { m_toolManager.setActiveTool(ToolType::Hand, m_docManager.getActiveDocument().get()); });
    addMenuAction(menuTools, "tool.zoom", "Инструменты", "Лупа (Z)", "Выбрать инструмент Лупа", QKeySequence("Z"), [this]() { m_toolManager.setActiveTool(ToolType::Zoom, m_docManager.getActiveDocument().get()); });
    BlenderContextMenu::attachToMenu(menuTools);

    // Настройки & Справка
    auto* menuSettings = menuBarWidget->addMenu("Настройки");
    addMenuAction(menuSettings, "app.settings", "Настройки", "Параметры программы...", "Открыть окно настроек и горячих клавиш", QKeySequence(), &MainWindow::showSettings);
    BlenderContextMenu::attachToMenu(menuSettings);

    auto* menuHelp = menuBarWidget->addMenu("Справка");
    addMenuAction(menuHelp, "app.about", "Справка", "О программе PixFlow", "Информация о версии и возможностях программы", QKeySequence("F1"), [this]() {
        QMessageBox msg(this);
        msg.setWindowTitle("About PixFlow");
        msg.setText("<h2>PixFlow Editor</h2><p><b>Capture • Edit • Compose • Create</b></p><p>Version 1.0.0</p><p>Native Windows Screenshot & Layer Editor with Blender-style Keymap.</p>");
        msg.setIconPixmap(QPixmap(":/logo.png").scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        msg.exec();
    });
    BlenderContextMenu::attachToMenu(menuHelp);

    // Global hotkeys registration (for UI settings visibility)
    hk.registerCommand("global.capture_area", "Глобальные снимки", "Захват области экрана (Global)", "Системный снимок области", QKeySequence("Ctrl+Shift+S"), nullptr, nullptr, true);
    hk.registerCommand("global.toggle_hub", "Глобальные снимки", "Открыть/скрыть PixFlow Hub", "Системный вызов хаба буфера", QKeySequence("Ctrl+Shift+V"), nullptr, nullptr, true);
    hk.registerCommand("global.capture_full", "Глобальные снимки", "Захват всего экрана (Global)", "Системный снимок экрана", QKeySequence("Ctrl+Shift+3"), nullptr, nullptr, true);
    hk.registerCommand("global.capture_window", "Глобальные снимки", "Захват активного окна (Global)", "Системный снимок активного окна", QKeySequence("Ctrl+Shift+W"), nullptr, nullptr, true);
    hk.registerCommand("global.open_editor", "Глобальные снимки", "Запуск редактора (Global)", "Системный запуск окна редактора", QKeySequence("Ctrl+Shift+E"), nullptr, nullptr, true);

    hk.loadFromSettings();
}

void MainWindow::setupTopBar() {
    auto* topContainer = new QWidget(this);
    topContainer->setObjectName("unifiedEditorHeader");
    topContainer->setStyleSheet(
        "#unifiedEditorHeader {"
        "  background-color: #0B0E14;"
        "  border-bottom: 1px solid #1E2738;"
        "}"
    );

    auto* topLayout = new QVBoxLayout(topContainer);
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(0);

    // ========================================================================
    // ROW 1: Logo + MenuBar + Window Drag Area + Window Controls (36px)
    // ========================================================================
    m_headerTopRow = new QWidget(topContainer);
    m_headerTopRow->setFixedHeight(36);
    m_headerTopRow->setStyleSheet("background-color: #0B0E14; border-bottom: 1px solid #161F2E;");


    auto* row1Layout = new QHBoxLayout(m_headerTopRow);
    row1Layout->setContentsMargins(10, 0, 4, 0);
    row1Layout->setSpacing(10);
    row1Layout->setAlignment(Qt::AlignVCenter);

    // 2. Embedded MenuBar
    auto* menuBarWidget = new QMenuBar(m_headerTopRow);
    menuBarWidget->setStyleSheet(
        "QMenuBar { background: transparent; border: none; font-size: 12px; font-family: 'Segoe UI', sans-serif; color: #CBD5E1; margin: 0px; padding: 0px; }"
        "QMenuBar::item { background: transparent; padding: 4px 8px; margin: 0px; border-radius: 4px; }"
        "QMenuBar::item:selected { background-color: #1E2D4A; color: #38BDF8; }"
    );

    registerAllCommands(menuBarWidget);

    row1Layout->addWidget(menuBarWidget);
    row1Layout->addStretch(1);

    topLayout->addWidget(m_headerTopRow);

    // ========================================================================
    // ROW 2: Document Tabs + Action Buttons Row (38px)
    // ========================================================================
    m_tabsRow = new QWidget(topContainer);
    m_tabsRow->setFixedHeight(38);
    m_tabsRow->setStyleSheet("background-color: #0E131F; border-bottom: 1px solid #1E2738;");


    auto* tabsLayout = new QHBoxLayout(m_tabsRow);
    tabsLayout->setContentsMargins(8, 2, 8, 2);
    tabsLayout->setSpacing(8);

    m_docTabBar = new QTabBar(m_tabsRow);
    m_docTabBar->setTabsClosable(true);
    m_docTabBar->setMovable(true);
    m_docTabBar->setExpanding(false);
    m_docTabBar->setUsesScrollButtons(true);

    connect(m_docTabBar, &QTabBar::currentChanged, this, &MainWindow::onTabCurrentChanged);
    connect(m_docTabBar, &QTabBar::tabCloseRequested, this, &MainWindow::onTabCloseRequested);

    auto* btnNewDoc = new QPushButton("+", m_tabsRow);
    btnNewDoc->setFixedSize(28, 28);
    btnNewDoc->setToolTip("Создать новый документ");
    btnNewDoc->setCursor(Qt::PointingHandCursor);
    btnNewDoc->setStyleSheet(
        "QPushButton { background: #141C2A; border: 1px solid #1F293D; border-radius: 6px; color: #94A3B8; font-weight: bold; font-size: 14px; }"
        "QPushButton:hover { background: #1E2D4A; color: #38BDF8; border-color: #38BDF8; }"
    );
    connect(btnNewDoc, &QPushButton::clicked, this, &MainWindow::newDocument);

    tabsLayout->addWidget(m_docTabBar);
    tabsLayout->addWidget(btnNewDoc);
    tabsLayout->addStretch(1);

    // Action Buttons
    auto* btnFavorites = new QPushButton("★  Избранное (Q)", m_tabsRow);
    btnFavorites->setToolTip("Открыть быстрое избранное (Quick Favorites)");
    btnFavorites->setCursor(Qt::PointingHandCursor);
    btnFavorites->setFixedHeight(28);
    btnFavorites->setStyleSheet(
        "QPushButton { background: #182232; border: 1px solid #233148; border-radius: 6px; padding: 0 10px; color: #FBBF24; font-size: 11px; font-weight: 600; }"
        "QPushButton:hover { background: #1E2D4A; color: #FFFFFF; border-color: #FBBF24; }"
    );
    connect(btnFavorites, &QPushButton::clicked, this, &MainWindow::showQuickFavorites);

    auto* btnScreenshot = new QPushButton("📷  Скриншот", m_tabsRow);
    btnScreenshot->setObjectName("primaryActionBtn");
    btnScreenshot->setToolTip("Сделать скриншот области");
    btnScreenshot->setCursor(Qt::PointingHandCursor);
    btnScreenshot->setFixedHeight(28);
    connect(btnScreenshot, &QPushButton::clicked, this, &MainWindow::startRegionCapture);

    auto* btnCopy = new QPushButton("📋  Копировать", m_tabsRow);
    btnCopy->setToolTip("Скопировать сведено в буфер");
    btnCopy->setCursor(Qt::PointingHandCursor);
    btnCopy->setFixedHeight(28);
    connect(btnCopy, &QPushButton::clicked, this, &MainWindow::copyMerged);

    auto* btnSave = new QPushButton("💾  Сохранить", m_tabsRow);
    btnSave->setToolTip("Сохранить документ");
    btnSave->setCursor(Qt::PointingHandCursor);
    btnSave->setFixedHeight(28);
    connect(btnSave, &QPushButton::clicked, this, &MainWindow::saveFile);

    auto* btnSettings = new SettingsIconBtn(m_tabsRow);
    connect(btnSettings, &QPushButton::clicked, this, &MainWindow::showSettings);

    tabsLayout->addWidget(btnFavorites);
    tabsLayout->addWidget(btnScreenshot);
    tabsLayout->addWidget(btnCopy);
    tabsLayout->addWidget(btnSave);
    tabsLayout->addWidget(btnSettings);

    topLayout->addWidget(m_tabsRow);

    // Contextual Tool Options Bar directly underneath
    m_toolOptionsBar = new ToolOptionsBar(&m_toolManager, this);
    topLayout->addWidget(m_toolOptionsBar);

    setMenuWidget(topContainer);
}

void MainWindow::rebuildToolsLayout() {
    if (!m_toolContainer || !m_toolGridLayout) return;

    QLayoutItem* item;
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
    for (auto* btn : m_toolBtnGroup->buttons()) {
        m_toolGridLayout->addWidget(btn, row, col, Qt::AlignCenter);
        col++;
        if (col >= cols) {
            col = 0;
            row++;
        }
    }
}

void MainWindow::setupLeftToolbar() {
    auto* dock = new QDockWidget(this);
    dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    dock->setTitleBarWidget(new QWidget());
    dock->setStyleSheet("QDockWidget { border: none; background-color: #0E131F; }");

    m_toolContainer = new QWidget(dock);
    m_toolContainer->setFixedWidth(48);
    m_toolContainer->setStyleSheet("background-color: #0E131F; border-right: 1px solid #1E2738;");

    auto* mainToolLayout = new QVBoxLayout(m_toolContainer);
    mainToolLayout->setContentsMargins(4, 6, 4, 6);
    mainToolLayout->setSpacing(4);

    m_colToggleBtn = new QPushButton("▶", m_toolContainer);
    m_colToggleBtn->setFixedSize(26, 20);
    m_colToggleBtn->setCursor(Qt::PointingHandCursor);
    m_colToggleBtn->setStyleSheet(
        "QPushButton { background: transparent; border: 1px solid #1E2738; border-radius: 4px; color: #94A3B8; font-size: 10px; }"
        "QPushButton:hover { background: #1E2D4A; color: #38BDF8; border-color: #38BDF8; }"
    );
    connect(m_colToggleBtn, &QPushButton::clicked, this, [this]() {
        m_twoColumnToolbar = !m_twoColumnToolbar;
        rebuildToolsLayout();
    });

    auto* gridWidget = new QWidget(m_toolContainer);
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

    std::vector<ToolDef> tools = {
        { ToolType::SelectRect,   "tool.select_rect",    "Прямоугольное выделение" },
        { ToolType::SelectEllipse,"tool.select_ellipse", "Овальное выделение" },
        { ToolType::Move,         "tool.move",           "Перемещение" },
        { ToolType::Lasso,        "tool.lasso",          "Лассо" },
        { ToolType::MagicWand,    "tool.magic_wand",     "Волшебная палочка" },
        { ToolType::Brush,        "tool.brush",          "Кисть" },
        { ToolType::Eraser,       "tool.eraser",         "Ластик" },
        { ToolType::FillBucket,   "tool.fill",           "Заливка" },
        { ToolType::Text,         "tool.text",           "Текст" },
        { ToolType::ShapeRect,    "tool.shape_rect",     "Прямоугольник" },
        { ToolType::ShapeEllipse, "tool.shape_ellipse",  "Эллипс" },
        { ToolType::ShapeArrow,   "tool.shape_arrow",    "Стрелка" },
        { ToolType::ShapeLine,    "tool.shape_line",     "Линия" },
        { ToolType::Crop,         "tool.crop",           "Обрезка" },
        { ToolType::Blur,         "tool.blur",           "Размытие" },
        { ToolType::Pixelate,     "tool.pixelate",       "Пикселизация" },
        { ToolType::ColorPicker,  "tool.color_picker",   "Пипетка" },
        { ToolType::Hand,         "tool.hand",           "Рука / Панорама" },
        { ToolType::Zoom,         "tool.zoom",           "Лупа / Долли зум" }
    };

    for (const auto& t : tools) {
        auto* btn = new EditorToolButton(t.type, t.fallbackName, gridWidget);

        connect(btn, &QToolButton::clicked, this, [this, type = t.type]() {
            m_toolManager.setActiveTool(type, m_docManager.getActiveDocument().get());
        });

        // Attach Blender-style Right-Click Context Menu to tool buttons!
        BlenderContextMenu::attachToWidget(btn, t.cmdId);

        auto* command = HotkeyManager::instance(this).getCommand(t.cmdId);
        if (command && !command->action) {
            auto* shortcutAction = new QAction(this);
            shortcutAction->setProperty("commandId", t.cmdId);
            addAction(shortcutAction);
            connect(shortcutAction, &QAction::triggered, this, [this, id = QString(t.cmdId)]() {
                auto* cmd = HotkeyManager::instance(this).getCommand(id);
                if (cmd && cmd->callback) cmd->callback();
            });
            HotkeyManager::instance(this).setCommandAction(t.cmdId, shortcutAction);
        }
        m_toolButtons[t.type] = btn;
        m_toolBtnGroup->addButton(btn, static_cast<int>(t.type));
    }

    connect(&m_toolManager, &ToolManager::activeToolChanged, this, [this](ITool* tool) {
        if (tool && m_toolBtnGroup) {
            auto* btn = m_toolBtnGroup->button(static_cast<int>(tool->getType()));
            if (btn) btn->setChecked(true);
        }
    });

    auto* defaultBtn = m_toolBtnGroup->button(static_cast<int>(ToolType::SelectRect));
    if (defaultBtn) defaultBtn->setChecked(true);

    rebuildToolsLayout();
    mainToolLayout->addWidget(gridWidget);
    mainToolLayout->addStretch();

    // Color Swatches
    auto* colorContainer = new QWidget(m_toolContainer);
    colorContainer->setFixedSize(40, 40);
    colorContainer->setStyleSheet("background: transparent;");

    m_bgColorBtn = new QPushButton(colorContainer);
    m_bgColorBtn->setGeometry(12, 12, 24, 24);
    m_bgColorBtn->setStyleSheet("background-color: #FFFFFF; border: 1px solid #334155; border-radius: 4px;");

    m_fgColorBtn = new QPushButton(colorContainer);
    m_fgColorBtn->setGeometry(4, 4, 24, 24);
    m_fgColorBtn->setStyleSheet("background-color: #38BDF8; border: 1px solid #334155; border-radius: 4px;");

    connect(m_fgColorBtn, &QPushButton::clicked, this, [this]() {
        QColor col = QColorDialog::getColor(m_toolManager.getForegroundColor(), this, "Выбор основного цвета");
        if (col.isValid()) m_toolManager.setForegroundColor(col);
    });

    connect(m_bgColorBtn, &QPushButton::clicked, this, [this]() {
        QColor col = QColorDialog::getColor(m_toolManager.getBackgroundColor(), this, "Выбор фонового цвета");
        if (col.isValid()) m_toolManager.setBackgroundColor(col);
    });

    connect(&m_toolManager, &ToolManager::foregroundColorChanged, this, [this](const QColor& c) {
        m_fgColorBtn->setStyleSheet(QString("background-color: %1; border: 1px solid #FFFFFF; border-radius: 4px;").arg(c.name()));
    });

    connect(&m_toolManager, &ToolManager::backgroundColorChanged, this, [this](const QColor& c) {
        m_bgColorBtn->setStyleSheet(QString("background-color: %1; border: 1px solid #64748B; border-radius: 4px;").arg(c.name()));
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
    std::vector<ToolMap> mappings = {
        { ToolType::SelectRect,   "tool.select_rect" },
        { ToolType::SelectEllipse,"tool.select_ellipse" },
        { ToolType::Move,         "tool.move" },
        { ToolType::Lasso,        "tool.lasso" },
        { ToolType::MagicWand,    "tool.magic_wand" },
        { ToolType::Brush,        "tool.brush" },
        { ToolType::Eraser,       "tool.eraser" },
        { ToolType::FillBucket,   "tool.fill" },
        { ToolType::Text,         "tool.text" },
        { ToolType::ShapeRect,    "tool.shape_rect" },
        { ToolType::ShapeEllipse, "tool.shape_ellipse" },
        { ToolType::ShapeArrow,   "tool.shape_arrow" },
        { ToolType::ShapeLine,    "tool.shape_line" },
        { ToolType::Crop,         "tool.crop" },
        { ToolType::Blur,         "tool.blur" },
        { ToolType::Pixelate,     "tool.pixelate" },
        { ToolType::ColorPicker,  "tool.color_picker" },
        { ToolType::Hand,         "tool.hand" },
        { ToolType::Zoom,         "tool.zoom" }
    };

    for (const auto& m : mappings) {
        auto it = m_toolButtons.find(m.type);
        if (it != m_toolButtons.end() && it->second) {
            const auto* cmd = HotkeyManager::instance(this).getCommand(m.cmdId);
            if (cmd) {
                QString tip = cmd->name;
                if (!cmd->currentShortcut.isEmpty()) {
                    tip += QString(" (%1)").arg(cmd->currentShortcut.toString(QKeySequence::NativeText));
                }
                it->second->setToolTip(tip);
                UI::ShortcutRegistry::instance().bindWidget(it->second,"pixflow."+QString(m.cmdId));
            }
        }
    }
}

void MainWindow::setupCentralCanvas() {
    m_canvasWidget = new CanvasWidget(&m_toolManager, this);
    setCentralWidget(m_canvasWidget);

    m_floatingQuickToolbar = new FloatingQuickToolbar(m_canvasWidget);
    m_floatingQuickToolbar->hide();

    connect(m_floatingQuickToolbar, &FloatingQuickToolbar::extractLayerRequested, this, &MainWindow::extractSelectionToLayer);
    connect(m_floatingQuickToolbar, &FloatingQuickToolbar::copyRequested, this, &MainWindow::copyMerged);
    connect(m_floatingQuickToolbar, &FloatingQuickToolbar::cutRequested, this, &MainWindow::cutSelectionToLayer);
    connect(m_floatingQuickToolbar, &FloatingQuickToolbar::deleteRequested, this, &MainWindow::deleteSelection);

    connect(m_canvasWidget, &CanvasWidget::zoomChanged, this, [this](double zoom) {
        m_zoomLabel->setText(QString("%1%").arg(static_cast<int>(zoom * 100)));
        m_zoomSlider->blockSignals(true);
        m_zoomSlider->setValue(static_cast<int>(zoom * 100));
        m_zoomSlider->blockSignals(false);
    });

    connect(m_canvasWidget, &CanvasWidget::mousePositionChanged, this, [this](const QPoint& pt) {
        m_coordLabel->setText(QString("X: %1  Y: %2").arg(pt.x()).arg(pt.y()));
    });

    connect(&m_docManager, &DocumentManager::activeDocumentChanged, this, [this](std::shared_ptr<Document> doc) {
        disconnect(m_selectionConnection);
        m_floatingQuickToolbar->hide();
        if (doc) {
            m_selectionConnection = connect(doc.get(), &Document::contentChanged, this, [this, doc]() {
                if (!doc->getSelectionMask().isEmpty()) {
                    QRect r = doc->getSelectionMask().getBoundingRect();
                    QPoint screenPos = m_canvasWidget->docToScreen(QPointF(r.center().x(), r.top()));
                    m_floatingQuickToolbar->move(screenPos.x() - m_floatingQuickToolbar->width() / 2, screenPos.y() - 45);
                    m_floatingQuickToolbar->show();
                } else {
                    m_floatingQuickToolbar->hide();
                }
            });
        } else {
            m_floatingQuickToolbar->hide();
        }
    });
}

void MainWindow::setupRightDock() {
    auto* dock = new QDockWidget(this);
    dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    dock->setTitleBarWidget(new QWidget());
    dock->setStyleSheet("QDockWidget { border: none; background-color: #0E131F; }");

    auto* rightTabs = new QTabWidget(dock);
    rightTabs->setFixedWidth(340);
    rightTabs->setStyleSheet(
        "QTabWidget::pane { border-left: 1px solid #1E2738; background-color: #0E131F; }"
        "QTabBar::tab { background: #0B0E14; color: #94A3B8; padding: 6px 14px; border: 1px solid #1E2738; border-bottom: none; }"
        "QTabBar::tab:selected { background: #0E131F; color: #38BDF8; font-weight: bold; border-color: #38BDF8; }"
    );

    m_layersPanel = new LayersPanel(this);
    m_propertiesPanel = new PropertiesPanel(this);

    rightTabs->addTab(m_layersPanel, "Слои");
    rightTabs->addTab(m_propertiesPanel, "Свойства");

    dock->setWidget(rightTabs);
    addDockWidget(Qt::RightDockWidgetArea, dock);
}

void MainWindow::setupStatusBar() {
    auto* bar = statusBar();
    bar->setStyleSheet("background-color: #0B0E14; border-top: 1px solid #1E2738; color: #94A3B8; font-size: 11px;");

    m_dimensionLabel = new QLabel("0 × 0 px", this);
    m_dimensionLabel->setStyleSheet("color: #94A3B8; padding-left: 8px; font-weight: 500;");
    bar->addWidget(m_dimensionLabel);

    m_coordLabel = new QLabel("X: 0  Y: 0", this);
    m_coordLabel->setStyleSheet("color: #64748B; padding-left: 14px;");
    bar->addWidget(m_coordLabel);

    auto* rightStatusWidget = new QWidget(this);
    rightStatusWidget->setStyleSheet("background: transparent;");
    auto* rightLayout = new QHBoxLayout(rightStatusWidget);
    rightLayout->setContentsMargins(0, 0, 8, 0);
    rightLayout->setSpacing(10);

    m_zoomLabel = new QLabel("100%", this);
    m_zoomLabel->setFixedWidth(44);
    m_zoomLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_zoomLabel->setStyleSheet("color: #38BDF8; font-weight: bold;");

    m_zoomSlider = new QSlider(Qt::Horizontal, this);
    m_zoomSlider->setRange(10, 1000);
    m_zoomSlider->setValue(100);
    m_zoomSlider->setFixedWidth(110);

    connect(m_zoomSlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_canvasWidget) {
            m_canvasWidget->setZoom(val / 100.0);
        }
    });

    m_actualSizeBtn = new QPushButton("100%", this);
    m_actualSizeBtn->setFixedSize(54, 24);
    m_actualSizeBtn->setCursor(Qt::PointingHandCursor);
    m_actualSizeBtn->setStyleSheet(
        "QPushButton { background: #121824; border: 1px solid #1F293D; border-radius: 4px; color: #CBD5E1; font-size: 11px; }"
        "QPushButton:hover { background: #1E2D4A; color: #38BDF8; border-color: #38BDF8; }"
    );
    connect(m_actualSizeBtn, &QPushButton::clicked, this, [this]() {
        if (m_canvasWidget) m_canvasWidget->zoomToActual();
    });

    m_fitBtn = new QPushButton("Поместить в окно", this);
    m_fitBtn->setFixedSize(130, 24);
    m_fitBtn->setCursor(Qt::PointingHandCursor);
    m_fitBtn->setStyleSheet(
        "QPushButton { background: #121824; border: 1px solid #1F293D; border-radius: 4px; color: #CBD5E1; font-size: 11px; padding: 0 8px; }"
        "QPushButton:hover { background: #1E2D4A; color: #38BDF8; border-color: #38BDF8; }"
    );
    connect(m_fitBtn, &QPushButton::clicked, this, [this]() {
        if (m_canvasWidget) m_canvasWidget->zoomToFit();
    });

    rightLayout->addWidget(m_zoomLabel);
    rightLayout->addWidget(m_zoomSlider);
    rightLayout->addWidget(m_actualSizeBtn);
    rightLayout->addWidget(m_fitBtn);

    bar->addPermanentWidget(rightStatusWidget);
}

void MainWindow::startRegionCapture() {
    emit captureRequested();
}

void MainWindow::captureFullScreen() { emit fullScreenCaptureRequested(); }

void MainWindow::onRegionCaptured(const QImage& img) {
    if (img.isNull()) return;

    auto doc = m_docManager.addDocumentFromImage(img, "Скриншот");
    ClipboardManager::instance().copyDocument(*doc);

    show();
    raise();
    activateWindow();
}

void MainWindow::newDocument() {
    m_docManager.createDocument(1920, 1080, "Новый документ");
}

void MainWindow::openImageInNewDocument(const QImage& img, const QString& title) {
    if (img.isNull()) return;
    m_docManager.addDocumentFromImage(img, title);
    show();
    raise();
    activateWindow();
}

void MainWindow::openFile() {
    QString path = QFileDialog::getOpenFileName(this, "Открыть изображение или проект", Services::StoragePaths::root(),
        "Изображения и проекты (*.png *.jpg *.jpeg *.webp *.bmp *.qcanvas);;Все файлы (*.*)");
    if (!path.isEmpty()) {
        if (path.endsWith(".qcanvas", Qt::CaseInsensitive)) {
            auto doc = ProjectSerializer::loadProject(path);
            if (doc) m_docManager.addDocument(doc);
        } else {
            m_docManager.openImage(path);
        }
    }
}

void MainWindow::saveFile() {
    auto doc = m_docManager.getActiveDocument();
    if (!doc) return;

    if (doc->getFilePath().isEmpty()) {
        saveFileAs();
    } else {
        if (doc->getFilePath().endsWith(".qcanvas", Qt::CaseInsensitive)) {
            ProjectSerializer::saveProject(*doc, doc->getFilePath());
        } else {
            doc->savePng(doc->getFilePath());
        }
        doc->setModified(false);
    }
}

void MainWindow::saveFileAs() {
    auto doc = m_docManager.getActiveDocument();
    if (!doc) return;

    QString path = QFileDialog::getSaveFileName(this, "Сохранить проект или изображение", QDir(Services::StoragePaths::directory(Services::StoragePaths::Category::Projects)).filePath(doc->getTitle()),
        "Проект QuickCanvas (*.qcanvas);;PNG изображение (*.png);;JPEG изображение (*.jpg);;WebP (*.webp)");
    if (!path.isEmpty()) {
        if (path.endsWith(".qcanvas", Qt::CaseInsensitive)) {
            ProjectSerializer::saveProject(*doc, path);
        } else {
            doc->savePng(path);
        }
        doc->setFilePath(path);
        doc->setModified(false);
    }
}

void MainWindow::exportImage() {
    auto doc = m_docManager.getActiveDocument();
    if (!doc) return;

    QString path = Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Images, doc->getTitle() + ".png");
    if (!path.isEmpty()) {
        if (doc->savePng(path)) Services::Notifications::fileSaved(path,"Изображение сохранено");
        else Services::Notifications::post("Не удалось сохранить изображение","error");
    }
}

void MainWindow::copyMerged() {
    auto doc = m_docManager.getActiveDocument();
    if (doc) {
        if (!doc->getSelectionMask().isEmpty()) {
            ClipboardManager::instance().copySelection(*doc);
        } else {
            ClipboardManager::instance().copyDocument(*doc);
        }
        statusBar()->showMessage("Изображение скопировано в буфер обмена", 2500);
    }
}

void MainWindow::pasteClipboard() {
    auto doc = m_docManager.getActiveDocument();
    if (!doc) {
        if (ClipboardManager::instance().hasImage()) {
            QImage img = ClipboardManager::instance().getImage();
            m_docManager.addDocumentFromImage(img, "Из буфера");
        }
        return;
    }

    auto layer = ClipboardManager::instance().pasteLayer();
    if (layer) {
        doc->getLayerStack().addLayer(layer);
        doc->setModified(true);
        emit doc->contentChanged();
        statusBar()->showMessage("Слой вставлен из буфера обмена", 2500);
    }
}

void MainWindow::extractSelectionToLayer() {
    auto doc = m_docManager.getActiveDocument();
    if (doc) {
        auto newLayer = SelectionOps::extractToLayer(*doc);
        if (newLayer) {
            statusBar()->showMessage("Выделение извлечено в новый слой (Ctrl+J)", 2500);
        }
    }
}

void MainWindow::cutSelectionToLayer() {
    auto doc = m_docManager.getActiveDocument();
    if (doc) {
        auto newLayer = SelectionOps::cutToLayer(*doc);
        if (newLayer) {
            statusBar()->showMessage("Выделение вырезано в новый слой", 2500);
        }
    }
}

void MainWindow::deleteSelection() {
    auto doc = m_docManager.getActiveDocument();
    if (doc) {
        if (!doc->getSelectionMask().isEmpty()) {
            SelectionOps::deleteSelection(*doc);
        } else {
            int activeIdx = doc->getLayerStack().getActiveIndex();
            if (activeIdx >= 0) {
                doc->getLayerStack().removeLayer(activeIdx);
            }
        }
    }
}

void MainWindow::showClipboardHistory() {
    ClipboardHistoryDialog dlg(this);
    connect(&dlg, &ClipboardHistoryDialog::pasteItemRequested, this, [this](const QImage& img) {
        auto doc = m_docManager.getActiveDocument();
        if (doc) {
            auto layer = std::make_shared<BitmapLayer>("Из истории буфера", img);
            doc->getLayerStack().addLayer(layer);
            doc->setModified(true);
        } else {
            m_docManager.addDocumentFromImage(img, "Из истории буфера");
        }
    });
    connect(&dlg, &ClipboardHistoryDialog::openInViewerRequested, this, [this](const QImage& img) {
        openViewer(img, "История буфера");
    });
    connect(&dlg, &ClipboardHistoryDialog::openAsDocumentRequested, this, [this](const QImage& img) {
        m_docManager.addDocumentFromImage(img, "Из истории");
    });
    dlg.exec();
}

void MainWindow::showRecentCaptures() {
    RecentCapturesDialog dlg(m_autosaveManager.get(), this);
    connect(&dlg, &RecentCapturesDialog::openProjectRequested, this, [this](const QString& path) {
        auto doc = ProjectSerializer::loadProject(path);
        if (doc) m_docManager.addDocument(doc);
    });
    dlg.exec();
}

void MainWindow::showSettings() {
    QDialog dialog(this);
    dialog.setWindowTitle("Image Editor — горячие клавиши");
    dialog.resize(740, 580);
    auto* layout = new QVBoxLayout(&dialog);
    layout->addWidget(new KeymapWidget(&dialog));
    dialog.exec();
}

void MainWindow::showQuickFavorites() {
    UI::ShortcutRegistry::instance().showFavorites(this,QCursor::pos());
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
    if (UI::ShortcutRegistry::instance().matches("app.favorites",event)) {
        showQuickFavorites();
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

void MainWindow::onDocumentAdded(int index, std::shared_ptr<Document> doc) {
    int tabIdx = m_docTabBar->insertTab(index, doc->getTitle());
    m_docTabBar->setCurrentIndex(tabIdx);
}

void MainWindow::onDocumentClosed(int index, std::shared_ptr<Document> doc) {
    Q_UNUSED(doc);
    m_docTabBar->removeTab(index);
}

void MainWindow::onActiveDocumentChanged(std::shared_ptr<Document> doc) {
    m_canvasWidget->setDocument(doc);
    m_layersPanel->setDocument(doc);
    m_propertiesPanel->setDocument(doc);

    int idx = m_docManager.indexOf(doc);
    if (idx >= 0 && m_docTabBar->currentIndex() != idx) {
        m_docTabBar->setCurrentIndex(idx);
    }

    updateStatusBarInfo();
}

void MainWindow::onTabCurrentChanged(int index) {
    m_docManager.setActiveIndex(index);
}

void MainWindow::onTabCloseRequested(int index) {
    m_autosaveManager->autosaveNow();
    m_docManager.closeDocument(index);
}

void MainWindow::updateStatusBarInfo() {
    auto doc = m_docManager.getActiveDocument();
    if (doc) {
        m_dimensionLabel->setText(QString("%1 × %2 px").arg(doc->getWidth()).arg(doc->getHeight()));
    } else {
        m_dimensionLabel->setText("0 × 0 px");
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (m_autosaveManager) {
        m_autosaveManager->autosaveNow();
    }
    QMainWindow::closeEvent(event);
}

} // namespace QuickCanvas

namespace QuickCanvas {
QImage MainWindow::compositeImage() const {
    auto doc = m_docManager.getActiveDocument();
    return doc ? doc->renderComposite() : QImage();
}
void MainWindow::replaceActiveImage(const QImage& image) {
    // Keep the source document and its layers as a recovery point.
    openImageInNewDocument(image, "AI result");
}
}

namespace QuickCanvas {
void MainWindow::openViewer(const QImage& image, const QString& title) {
    auto* viewer = ViewerManager::instance().openViewer(image, title);
    connect(viewer, &MiniImageViewer::openInEditorRequested, this, [this](const QImage& result) {
        openImageInNewDocument(result, "Из просмотрщика");
        window()->show(); window()->raise(); window()->activateWindow();
    });
}
}
