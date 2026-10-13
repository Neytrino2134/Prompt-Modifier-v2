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

void MainWindow::registerAllCommands(QMenuBar *menuBarWidget) {
    auto &hk = HotkeyManager::instance(this);

    // 1. Tools registration
    hk.registerCommand("tool.select_rect", "Инструменты", "Прямоугольное выделение",
                       "Выделение прямоугольной области", QKeySequence("M"), [this]() {
                           m_toolManager.setActiveTool(ToolType::SelectRect,
                                                       m_docManager.getActiveDocument().get());
                       });
    hk.registerCommand("tool.select_ellipse", "Инструменты", "Овальное выделение",
                       "Выделение овальной/эллиптической области", QKeySequence("Shift+M"), [this]() {
                           m_toolManager.setActiveTool(ToolType::SelectEllipse,
                                                       m_docManager.getActiveDocument().get());
                       });
    hk.registerCommand(
        "tool.move", "Инструменты", "Перемещение (Move)", "Перемещение слоев и содержимого",
        QKeySequence("V"),
        [this]() { m_toolManager.setActiveTool(ToolType::Move, m_docManager.getActiveDocument().get()); });
    hk.registerCommand(
        "tool.lasso", "Инструменты", "Лассо (Lasso)", "Свободное выделение контура", QKeySequence("L"),
        [this]() { m_toolManager.setActiveTool(ToolType::Lasso, m_docManager.getActiveDocument().get()); });
    hk.registerCommand("tool.magic_wand", "Инструменты", "Волшебная палочка (Magic Wand)",
                       "Выделение смежных пикселей по цвету", QKeySequence("W"), [this]() {
                           m_toolManager.setActiveTool(ToolType::MagicWand,
                                                       m_docManager.getActiveDocument().get());
                       });
    hk.registerCommand(
        "tool.brush", "Инструменты", "Кисть (Brush)", "Рисование кистью по активному слою", QKeySequence("B"),
        [this]() { m_toolManager.setActiveTool(ToolType::Brush, m_docManager.getActiveDocument().get()); });
    hk.registerCommand(
        "tool.eraser", "Инструменты", "Ластик (Eraser)", "Стирание пикселей", QKeySequence("E"),
        [this]() { m_toolManager.setActiveTool(ToolType::Eraser, m_docManager.getActiveDocument().get()); });
    hk.registerCommand("tool.fill", "Инструменты", "Заливка (Fill Bucket)", "Заливка сплошным цветом",
                       QKeySequence("G"), [this]() {
                           m_toolManager.setActiveTool(ToolType::FillBucket,
                                                       m_docManager.getActiveDocument().get());
                       });
    hk.registerCommand(
        "tool.text", "Инструменты", "Текст (Text Tool)", "Добавление текстовых блоков", QKeySequence("T"),
        [this]() { m_toolManager.setActiveTool(ToolType::Text, m_docManager.getActiveDocument().get()); });
    hk.registerCommand("tool.shape_rect", "Инструменты", "Прямоугольник (Shape)",
                       "Рисование векторного прямоугольника", QKeySequence("U"), [this]() {
                           m_toolManager.setActiveTool(ToolType::ShapeRect,
                                                       m_docManager.getActiveDocument().get());
                       });
    hk.registerCommand("tool.shape_ellipse", "Инструменты", "Эллипс (Shape)", "Рисование векторного эллипса",
                       QKeySequence("Shift+U"), [this]() {
                           m_toolManager.setActiveTool(ToolType::ShapeEllipse,
                                                       m_docManager.getActiveDocument().get());
                       });
    hk.registerCommand("tool.shape_arrow", "Инструменты", "Стрелка (Arrow)", "Рисование направляющей стрелки",
                       QKeySequence("A"), [this]() {
                           m_toolManager.setActiveTool(ToolType::ShapeArrow,
                                                       m_docManager.getActiveDocument().get());
                       });
    hk.registerCommand(
        "tool.shape_line", "Инструменты", "Линия (Line)", "Рисование прямой линии", QKeySequence(), [this]() {
            m_toolManager.setActiveTool(ToolType::ShapeLine, m_docManager.getActiveDocument().get());
        });
    hk.registerCommand(
        "tool.crop", "Инструменты", "Обрезка холста (Crop)", "Кадрирование холста", QKeySequence("C"),
        [this]() { m_toolManager.setActiveTool(ToolType::Crop, m_docManager.getActiveDocument().get()); });
    hk.registerCommand(
        "tool.blur", "Инструменты", "Размытие (Blur Censor)", "Цензурирование размытием",
        QKeySequence("Ctrl+B"),
        [this]() { m_toolManager.setActiveTool(ToolType::Blur, m_docManager.getActiveDocument().get()); });
    hk.registerCommand("tool.pixelate", "Инструменты", "Пикселизация (Pixelate Censor)",
                       "Цензурирование пикселизацией", QKeySequence("Ctrl+P"), [this]() {
                           m_toolManager.setActiveTool(ToolType::Pixelate,
                                                       m_docManager.getActiveDocument().get());
                       });
    hk.registerCommand("tool.color_picker", "Инструменты", "Пипетка (Color Picker)", "Взятие цвета с холста",
                       QKeySequence("I"), [this]() {
                           m_toolManager.setActiveTool(ToolType::ColorPicker,
                                                       m_docManager.getActiveDocument().get());
                       });
    hk.registerCommand(
        "tool.hand", "Инструменты", "Рука / Панорама (Hand)", "Перемещение холста", QKeySequence("H"),
        [this]() { m_toolManager.setActiveTool(ToolType::Hand, m_docManager.getActiveDocument().get()); });
    hk.registerCommand(
        "tool.zoom", "Инструменты", "Лупа / Долли зум (Zoom)", "Масштабирование холста", QKeySequence("Z"),
        [this]() { m_toolManager.setActiveTool(ToolType::Zoom, m_docManager.getActiveDocument().get()); });

    // Helper macro to register QAction
    auto addMenuAction = [&](QMenu *menu, const QString &id, const QString &category, const QString &name,
                             const QString &desc, const QKeySequence &defSeq, auto memberSlot) -> QAction * {
        auto *act = menu->addAction(name, this, memberSlot);
        act->setProperty("commandId", id);
        addAction(act);
        hk.registerAction(id, category, name, desc, defSeq, act);
        return act;
    };

    // Файл
    auto *menuFile = menuBarWidget->addMenu("Файл");
    addMenuAction(menuFile, "file.new", "Файл", "Создать новый...", "Создать новый пустой холст",
                  QKeySequence::New, &MainWindow::newDocument);
    addMenuAction(menuFile, "file.capture_area", "Файл", "Сделать скриншот области",
                  "Захватить выделенную область экрана", QKeySequence("Ctrl+Shift+S"),
                  &MainWindow::startRegionCapture);
    addMenuAction(menuFile, "file.capture_full", "Файл", "Снимок всего экрана", "Захватить полный экран",
                  QKeySequence("Ctrl+Shift+3"), &MainWindow::captureFullScreen);
    menuFile->addSeparator();
    addMenuAction(menuFile, "file.open", "Файл", "Открыть изображение...", "Открыть изображение или проект",
                  QKeySequence::Open, &MainWindow::openFile);
    addMenuAction(menuFile, "file.recent", "Файл", "Недавние снимки и проекты...",
                  "Открыть менеджер недавних снимков", QKeySequence(), &MainWindow::showRecentCaptures);
    menuFile->addSeparator();
    addMenuAction(menuFile, "file.save", "Файл", "Сохранить", "Сохранить текущий проект или изображение",
                  QKeySequence::Save, &MainWindow::saveFile);
    addMenuAction(menuFile, "file.save_as", "Файл", "Сохранить как...", "Сохранить проект под новым именем",
                  QKeySequence("Ctrl+Shift+Alt+S"), &MainWindow::saveFileAs);
    addMenuAction(menuFile, "file.export", "Файл", "Экспорт в PNG...", "Экспорт готового изображения в файл",
                  QKeySequence("Ctrl+E"), &MainWindow::exportImage);
    menuFile->addSeparator();
    addMenuAction(menuFile, "file.quick_favorites", "Файл", "Быстрое избранное (Quick Favorites)",
                  "Открыть меню быстрого избранного", QKeySequence("Q"), &MainWindow::showQuickFavorites);
    menuFile->addSeparator();
    addMenuAction(menuFile, "file.quit", "Файл", "Выход", "Закрыть редактор PixFlow", QKeySequence(),
                  [this]() { window()->close(); });
    BlenderContextMenu::attachToMenu(menuFile);

    // Правка
    auto *menuEdit = menuBarWidget->addMenu("Правка");
    addMenuAction(menuEdit, "edit.undo", "Правка", "Отменить", "Отменить предыдущее действие",
                  QKeySequence::Undo, [this]() {
                      auto doc = m_docManager.getActiveDocument();
                      if (doc)
                          doc->getUndoStack().undo();
                  });
    addMenuAction(menuEdit, "edit.redo", "Правка", "Повторить", "Повторить отмененное действие",
                  QKeySequence::Redo, [this]() {
                      auto doc = m_docManager.getActiveDocument();
                      if (doc)
                          doc->getUndoStack().redo();
                  });
    menuEdit->addSeparator();
    addMenuAction(menuEdit, "edit.copy", "Правка", "Копировать сведено (Merged Copy)",
                  "Скопировать композитное изображение в буфер", QKeySequence::Copy, &MainWindow::copyMerged);
    addMenuAction(menuEdit, "edit.paste", "Правка", "Вставить как слой",
                  "Вставить изображение из буфера как новый слой", QKeySequence::Paste,
                  &MainWindow::pasteClipboard);
    addMenuAction(menuEdit, "edit.clipboard_history", "Правка", "История буфера обмена...",
                  "Открыть панель истории буфера обмена", QKeySequence("Ctrl+Shift+V"),
                  &MainWindow::showClipboardHistory);
    menuEdit->addSeparator();
    addMenuAction(menuEdit, "edit.cut_to_layer", "Правка", "Вырезать выделение в новый слой",
                  "Вырезать пиксели в отдельный слой", QKeySequence("Ctrl+Shift+J"),
                  &MainWindow::cutSelectionToLayer);
    addMenuAction(menuEdit, "edit.delete", "Правка", "Очистить выделенное / Удалить слой",
                  "Очистить пиксели или удалить слой", QKeySequence::Delete, &MainWindow::deleteSelection);
    BlenderContextMenu::attachToMenu(menuEdit);

    // Изображение
    auto *menuImage = menuBarWidget->addMenu("Изображение");
    addMenuAction(menuImage, "image.crop_to_selection", "Изображение", "Обрезать по выделению",
                  "Кадрировать весь холст по границам текущего выделения", QKeySequence(), [this]() {
                      auto doc = m_docManager.getActiveDocument();
                      if (doc && !doc->getSelectionMask().isEmpty()) {
                          QRect r = doc->getSelectionMask().getBoundingRect();
                          if (!r.isEmpty()) {
                              for (const auto &layer : doc->getLayerStack().getLayers()) {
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
    auto *menuLayer = menuBarWidget->addMenu("Слой");
    addMenuAction(menuLayer, "layer.extract", "Слой", "Создать слой из выделения",
                  "Скопировать выделенную область в новый слой", QKeySequence("Ctrl+J"),
                  &MainWindow::extractSelectionToLayer);
    addMenuAction(menuLayer, "layer.duplicate", "Слой", "Дублировать слой", "Создать копию активного слоя",
                  QKeySequence(), [this]() {
                      auto doc = m_docManager.getActiveDocument();
                      if (doc) {
                          int idx = doc->getLayerStack().getActiveIndex();
                          if (idx >= 0)
                              doc->getLayerStack().duplicateLayer(idx);
                      }
                  });
    addMenuAction(menuLayer, "layer.merge_down", "Слой", "Объединить с предыдущим",
                  "Слить активный слой со слоем ниже", QKeySequence(), [this]() {
                      auto doc = m_docManager.getActiveDocument();
                      if (doc) {
                          int idx = doc->getLayerStack().getActiveIndex();
                          if (idx > 0)
                              doc->getLayerStack().mergeDown(idx, doc->getSize());
                      }
                  });
    addMenuAction(menuLayer, "layer.flatten", "Слой", "Свести все слои (Flatten)",
                  "Объединить все слои в один", QKeySequence(), [this]() {
                      auto doc = m_docManager.getActiveDocument();
                      if (doc)
                          doc->getLayerStack().flatten(doc->getSize());
                  });
    BlenderContextMenu::attachToMenu(menuLayer);

    // Выделение
    auto *menuSelect = menuBarWidget->addMenu("Выделение");
    addMenuAction(menuSelect, "select.all", "Выделение", "Выделить всё", "Выделить весь холст",
                  QKeySequence("Ctrl+A"), [this]() {
                      auto doc = m_docManager.getActiveDocument();
                      if (doc) {
                          doc->getSelectionMask().selectAll();
                          emit doc->contentChanged();
                      }
                  });
    addMenuAction(menuSelect, "select.deselect", "Выделение", "Снять выделение", "Сбросить текущее выделение",
                  QKeySequence("Ctrl+D"), [this]() {
                      auto doc = m_docManager.getActiveDocument();
                      if (doc) {
                          doc->getSelectionMask().clear();
                          emit doc->contentChanged();
                      }
                  });
    addMenuAction(menuSelect, "select.invert", "Выделение", "Инвертировать",
                  "Инвертировать область выделения", QKeySequence("Ctrl+Shift+I"), [this]() {
                      auto doc = m_docManager.getActiveDocument();
                      if (doc) {
                          doc->getSelectionMask().invert();
                          emit doc->contentChanged();
                      }
                  });
    BlenderContextMenu::attachToMenu(menuSelect);

    // Вид
    auto *menuView = menuBarWidget->addMenu("Вид");
    addMenuAction(menuView, "view.actual_size", "Вид", "100% масштаб", "Установить 100% масштаб холста",
                  QKeySequence("1"), [this]() {
                      if (m_canvasWidget)
                          m_canvasWidget->zoomToActual();
                  });
    addMenuAction(menuView, "view.fit", "Вид", "Поместить в окно", "Масштабировать холст по размеру окна",
                  QKeySequence("0"), [this]() {
                      if (m_canvasWidget)
                          m_canvasWidget->zoomToFit();
                  });
    addMenuAction(menuView, "view.mini_viewer", "Вид", "Плавающий просмотрщик",
                  "Открыть изображение в плавающем мини-окне", QKeySequence(), [this]() {
                      auto doc = m_docManager.getActiveDocument();
                      if (doc) {
                          openViewer(doc->renderComposite(), doc->getTitle());
                      }
                  });
    BlenderContextMenu::attachToMenu(menuView);

    // Инструменты в меню
    auto *menuTools = menuBarWidget->addMenu("Инструменты");
    addMenuAction(menuTools, "tool.move", "Инструменты", "Перемещение (V)", "Выбрать инструмент Перемещение",
                  QKeySequence("V"), [this]() {
                      m_toolManager.setActiveTool(ToolType::Move, m_docManager.getActiveDocument().get());
                  });
    addMenuAction(menuTools, "tool.select_rect", "Инструменты", "Выделение (M)",
                  "Выбрать инструмент Прямоугольное выделение", QKeySequence("M"), [this]() {
                      m_toolManager.setActiveTool(ToolType::SelectRect,
                                                  m_docManager.getActiveDocument().get());
                  });
    addMenuAction(menuTools, "tool.magic_wand", "Инструменты", "Волшебная палочка (W)",
                  "Выбрать инструмент Волшебная палочка", QKeySequence("W"), [this]() {
                      m_toolManager.setActiveTool(ToolType::MagicWand,
                                                  m_docManager.getActiveDocument().get());
                  });
    addMenuAction(
        menuTools, "tool.brush", "Инструменты", "Кисть (B)", "Выбрать инструмент Кисть", QKeySequence("B"),
        [this]() { m_toolManager.setActiveTool(ToolType::Brush, m_docManager.getActiveDocument().get()); });
    addMenuAction(
        menuTools, "tool.eraser", "Инструменты", "Ластик (E)", "Выбрать инструмент Ластик", QKeySequence("E"),
        [this]() { m_toolManager.setActiveTool(ToolType::Eraser, m_docManager.getActiveDocument().get()); });
    addMenuAction(menuTools, "tool.fill", "Инструменты", "Заливка (G)", "Выбрать инструмент Заливка",
                  QKeySequence("G"), [this]() {
                      m_toolManager.setActiveTool(ToolType::FillBucket,
                                                  m_docManager.getActiveDocument().get());
                  });
    addMenuAction(
        menuTools, "tool.text", "Инструменты", "Текст (T)", "Выбрать инструмент Текст", QKeySequence("T"),
        [this]() { m_toolManager.setActiveTool(ToolType::Text, m_docManager.getActiveDocument().get()); });
    addMenuAction(menuTools, "tool.shape_rect", "Инструменты", "Прямоугольник (U)",
                  "Выбрать инструмент Фигура: Прямоугольник", QKeySequence("U"), [this]() {
                      m_toolManager.setActiveTool(ToolType::ShapeRect,
                                                  m_docManager.getActiveDocument().get());
                  });
    addMenuAction(menuTools, "tool.shape_arrow", "Инструменты", "Стрелка (A)", "Выбрать инструмент Стрелка",
                  QKeySequence("A"), [this]() {
                      m_toolManager.setActiveTool(ToolType::ShapeArrow,
                                                  m_docManager.getActiveDocument().get());
                  });
    addMenuAction(menuTools, "tool.color_picker", "Инструменты", "Пипетка (I)", "Выбрать инструмент Пипетка",
                  QKeySequence("I"), [this]() {
                      m_toolManager.setActiveTool(ToolType::ColorPicker,
                                                  m_docManager.getActiveDocument().get());
                  });
    addMenuAction(
        menuTools, "tool.hand", "Инструменты", "Рука (H)", "Выбрать инструмент Рука", QKeySequence("H"),
        [this]() { m_toolManager.setActiveTool(ToolType::Hand, m_docManager.getActiveDocument().get()); });
    addMenuAction(
        menuTools, "tool.zoom", "Инструменты", "Лупа (Z)", "Выбрать инструмент Лупа", QKeySequence("Z"),
        [this]() { m_toolManager.setActiveTool(ToolType::Zoom, m_docManager.getActiveDocument().get()); });
    BlenderContextMenu::attachToMenu(menuTools);

    // Настройки & Справка
    auto *menuSettings = menuBarWidget->addMenu("Настройки");
    addMenuAction(menuSettings, "app.settings", "Настройки", "Параметры программы...",
                  "Открыть окно настроек и горячих клавиш", QKeySequence(), &MainWindow::showSettings);
    BlenderContextMenu::attachToMenu(menuSettings);

    auto *menuHelp = menuBarWidget->addMenu("Справка");
    addMenuAction(
        menuHelp, "app.about", "Справка", "О программе PixFlow",
        "Информация о версии и возможностях программы", QKeySequence("F1"), [this]() {
            QMessageBox msg(this);
            msg.setWindowTitle("About PixFlow");
            msg.setText(
                "<h2>PixFlow Editor</h2><p><b>Capture • Edit • Compose • Create</b></p><p>Version "
                "1.0.0</p><p>Native Windows Screenshot & Layer Editor with Blender-style Keymap.</p>");
            msg.setIconPixmap(
                QPixmap(":/logo.png").scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            msg.exec();
        });
    BlenderContextMenu::attachToMenu(menuHelp);

    // Global hotkeys registration (for UI settings visibility)
    hk.registerCommand("global.capture_area", "Глобальные снимки", "Захват области экрана (Global)",
                       "Системный снимок области", QKeySequence("Ctrl+Shift+S"), nullptr, nullptr, true);
    hk.registerCommand("global.toggle_hub", "Глобальные снимки", "Открыть/скрыть PixFlow Hub",
                       "Системный вызов хаба буфера", QKeySequence("Ctrl+Shift+V"), nullptr, nullptr, true);
    hk.registerCommand("global.capture_full", "Глобальные снимки", "Захват всего экрана (Global)",
                       "Системный снимок экрана", QKeySequence("Ctrl+Shift+3"), nullptr, nullptr, true);
    hk.registerCommand("global.capture_window", "Глобальные снимки", "Захват активного окна (Global)",
                       "Системный снимок активного окна", QKeySequence("Ctrl+Shift+W"), nullptr, nullptr,
                       true);
    hk.registerCommand("global.open_editor", "Глобальные снимки", "Запуск редактора (Global)",
                       "Системный запуск окна редактора", QKeySequence("Ctrl+Shift+E"), nullptr, nullptr,
                       true);

    hk.loadFromSettings();
}

void MainWindow::showSettings() {
    QDialog dialog(this);
    dialog.setWindowTitle("Image Editor — горячие клавиши");
    dialog.resize(740, 580);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(new KeymapWidget(&dialog));
    dialog.exec();
}

void MainWindow::showQuickFavorites() {
    UI::ShortcutRegistry::instance().showFavorites(this, QCursor::pos());
}

void MainWindow::keyPressEvent(QKeyEvent *event) {
    if (UI::ShortcutRegistry::instance().matches("app.favorites", event)) {
        showQuickFavorites();
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

} // namespace QuickCanvas
