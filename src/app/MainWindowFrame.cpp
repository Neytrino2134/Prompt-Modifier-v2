#include "debug/IdleCpuProfiler.h"
#include "ShortcutRegistry.h"
#include "ToolbarStyle.h"
#include "GenerationPanels.h"
#include "NotificationCenter.h"
#include "MainWindow.h"
#include <QTextEdit>
#include <QPlainTextEdit>
#include "MainWindowUiTypes.h"
#include "WindowPin.h"
#include "ImageEditorSettingsDialog.h"
#include "../rendering/NodeUiRenderer.h"
#include "../canvas/EditorCanvasPaging.h"
#include "Application.h"
#include "ApiKeyDialog.h"
#include "SettingsDialog.h"
#include "HistoryModal.h"
#include "CatalogModal.h"
#include "TaskQueueModal.h"
#include "StatisticsModal.h"
#include "WelcomeScreenDialog.h"
#include "ImageViewerModal.h"
#include "HelpModal.h"
#include "HeaderAppearance.h"
#include "ThemePalette.h"
#include "../commands/EntityCommands.h"
#include "../services/GraphExecutionEngine.h"
#include "../services/ImageRecipeRestore.h"
#include "../services/BatchImageService.h"
#include "../serialization/SceneSerializer.h"
#include "../canvas/NodeFactory.h"

#include <QMenuBar>
#include <QMenu>
#include <QStatusBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QApplication>
#include <QStyleFactory>
#include <QStandardPaths>
#include <QDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>
#include <QKeyEvent>
#include <QGraphicsDropShadowEffect>
#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QLineEdit>
#include <QWindow>
#include <QScreen>
#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

namespace App {

void MainWindow::cycleWindowSize() {
    // A maximized (or full screen / minimized) window is only restored first; the next presses cycle the sizes.
    if(isMaximized()||isFullScreen()||isMinimized()){showNormal();return;}
    const QSize sizes[]={QSize(1024,768),QSize(1920,1080),QSize(960,1080)};
    const int index=property("windowSizePreset").toInt()%3;
    setProperty("windowSizePreset",(index+1)%3);
    auto* target=screen();
    resize(sizes[index]);
    if(target) {
        const auto area=target->availableGeometry();
        move(area.x()+std::max(0,(area.width()-width())/2),
             area.y()+std::max(0,(area.height()-height())/2));
    }
}

void MainWindow::stepWindowPlacement(int direction) {
    auto screens=QGuiApplication::screens();
    if(screens.isEmpty())return;
    std::sort(screens.begin(),screens.end(),[](QScreen* a,QScreen* b){
        const auto ga=a->geometry(),gb=b->geometry();
        return ga.x()!=gb.x()?ga.x()<gb.x():ga.y()<gb.y();
    });
    QList<QRect> halves;
    int currentScreen=0;
    for(auto* display:screens) {
        if(display==screen())currentScreen=halves.size()/2;
        const auto area=display->availableGeometry();
        const int leftWidth=area.width()/2;
        halves.append(QRect(area.x(),area.y(),leftWidth,area.height()));
        halves.append(QRect(area.x()+leftWidth,area.y(),area.width()-leftWidth,area.height()));
    }
    int index=(!isMaximized()&&!isFullScreen())?halves.indexOf(geometry()):-1;
    index=index<0?currentScreen*2+(direction>0?1:0):(index+direction+halves.size())%halves.size();
    if(isMaximized()||isFullScreen()||isMinimized())showNormal();
    setGeometry(halves[index]);
}

void MainWindow::toggleFullScreenMode() {
    if (isFullScreen()) {
        if (m_wasMaximizedBeforeFullScreen) {
            showMaximized();
        } else {
            showNormal();
        }
    } else {
        m_wasMaximizedBeforeFullScreen = isMaximized();
        showFullScreen();
    }
}

void MainWindow::setNodeFocusMode(bool on) {
    if (on == m_nodeFocus)
        return;
    m_nodeFocus = on;
    if (on) {
        m_focusWasFullScreen = isFullScreen();
        if (!isFullScreen())
            toggleFullScreenMode();
        if (m_appHeader) {
            m_appHeader->hide();
            emit m_appHeader->cleanViewRequested(); // overlays and toolbars hide (canvas-only view)
        }
        if (auto *restore = m_canvasWidget->findChild<QWidget *>("cleanViewRestoreButton", Qt::FindDirectChildrenOnly))
            restore->hide(); // the node itself leaves the focus
    } else {
        if (auto *restore = qobject_cast<QPushButton *>(m_canvasWidget->findChild<QWidget *>("cleanViewRestoreButton", Qt::FindDirectChildrenOnly)))
            restore->click();
        if (m_appHeader)
            m_appHeader->show();
        if (!m_focusWasFullScreen && isFullScreen())
            toggleFullScreenMode();
    }
    repositionOverlayPanels();
}

void MainWindow::toggleGenerationPanel(bool history) {
    auto *selected = history ? m_historyPanel : m_taskPanel;
    auto *other = history ? m_taskPanel : m_historyPanel;
    if (!selected)
        return;
    if (selected->expanded())
        selected->setExpanded(false);
    else {
        if(!other->detached()&&!selected->detached()&&other->dockedLeft()==selected->dockedLeft())other->setExpanded(false);
        selected->setExpanded(true);
    }
    m_appHeader->setGenerationPanelState(m_historyPanel->expanded(), m_taskPanel->expanded());
    repositionOverlayPanels();
}

void MainWindow::repositionOverlayPanels() {
    PM_CPU_SCOPE("MainWindow::repositionOverlayPanels");
    if (!m_centralContainer || !m_canvasWidget)
        return;
    int winW = m_centralContainer->width();
    int winH = m_centralContainer->height();
    if (winW <= 0 || winH <= 0) {
        winW = width();
        winH = height();
    }

    bool isMax = isMaximized() || isFullScreen();
    // A 4 px band stays owned by the main window: the native canvas child would
    // otherwise take WM_NCHITTEST at the edge and the resize grip disappears.
    // The band has the canvas colour and no inner rounded frame, so DWM's corner
    // rounding leaves no gap.
    int margin = isMax ? 0 : 4;

    // 1. App Header across the top
    int topOffset = 0;
    if (m_appHeader) {
        int hdrH = m_appHeader->sizeHint().height();
        m_appHeader->setGeometry(0, 0, winW - (margin * 2), hdrH);
        if (!property("liveResizeHeaderHidden").toBool() && !property("cleanView").toBool())
            m_appHeader->show();
        m_appHeader->raise();
        topOffset = hdrH;
    }

    // The menu is part of the header layout and shares its glass background.

    // 3. The canvas extends behind the header; controls are overlays on the same native surface.
    int canvasH = qMax(100, winH - margin * 2);
    m_canvasWidget->setGeometry(margin, margin, winW - (margin * 2), canvasH);
    m_canvasWidget->setProperty("dockTopInset", topOffset); // docked nodes start below the header
    m_canvasWidget->lower();
    if (auto *restore = m_canvasWidget->findChild<QWidget *>("cleanViewRestoreButton", Qt::FindDirectChildrenOnly))
        restore->move(m_canvasWidget->width() - restore->width() - 12, 12);
    if (property("liveResize").toBool() || property("cleanView").toBool())
        return; // Overlays are placed once on WM_EXITSIZEMOVE, or stay hidden in the canvas-only view.
    int leftReserve=0;
    for(auto* panel:{m_historyPanel,m_taskPanel})
        if(panel&&panel->expanded()&&!panel->detached()&&panel->dockedLeft())
            leftReserve=std::max(leftReserve,qMin(400,qMax(320,winW-32))+16);

    // Classic floating panels sit almost against the window border; modern ones are flush (or keep 16 px beside the history panel).
    const int edgeGap = UI::ToolbarStyle::modern ? 16 : 4;
    int bottomMargin = edgeGap;

    // 5. View Controls Bar: Vertical on left by default; Horizontal if window width >= 1920px
    int vcY = canvasH - 50;
    if (m_viewControlsBar) {
        Qt::Orientation desiredOrientation = (winW >= 1920) ? Qt::Horizontal : Qt::Vertical;
        if (m_viewControlsBar->orientation() != desiredOrientation) {
            m_viewControlsBar->setOrientation(desiredOrientation);
        }
        // Modern style: docked to the window's left and bottom edges (flush, square corners there).
        const bool modernEdge = UI::ToolbarStyle::modern;
        m_viewControlsBar->applyToolbarStyle(leftReserve == 0, true);
        m_viewControlsBar->adjustSize();
        const int barExtX = m_viewControlsBar->edgeExt(Qt::LeftEdge), barExtY = m_viewControlsBar->edgeExt(Qt::BottomEdge);
        const int barBottom = modernEdge ? 0 : bottomMargin;
        vcY = qMax(16, canvasH - m_viewControlsBar->height() - barBottom + barExtY);
        m_viewControlsBar->placeHome(QPoint(modernEdge && leftReserve == 0 ? -barExtX : edgeGap + leftReserve, vcY));
        m_viewControlsBar->show();
        m_viewControlsBar->raise();
    }

    // 4. Left Tools Panel (Floating Pill inside Canvas with vertical rail dragging)
    if (m_leftToolsPanel) {
        m_leftToolsPanel->applyToolbarStyle(leftReserve == 0);
        m_leftToolsPanel->setTopLimit(topOffset + 16);
        m_leftToolsPanel->clampPosition(canvasH, vcY);
        const int toolsExt = m_leftToolsPanel->edgeExt(Qt::LeftEdge);
        m_leftToolsPanel->placeHome(QPoint(toolsExt ? -toolsExt : edgeGap + leftReserve, m_leftToolsPanel->getCurrentY()));
        m_leftToolsPanel->show();
        m_leftToolsPanel->raise();
    }

    // 6. Bottom Node Dock (Centered Bottom Dock inside Canvas)
    if (m_bottomNodeDock) {
        m_bottomNodeDock->reposition(winW - (margin * 2)-leftReserve, canvasH, bottomMargin);
        for(auto* dock:{m_bottomNodeDock->getMainDockWidget(),m_bottomNodeDock->getTopPillWidget()})
            if(auto* surface=static_cast<UI::ToolPanelSurface*>(dock))surface->place(surface->placedPos()+QPoint(leftReserve,0));
    }

    // 7. Bottom Media Dock (Bottom Right inside Canvas - only if visible)
    if (m_bottomMediaDock && m_bottomMediaDock->isVisible()) {
        m_bottomMediaDock->reposition();
        m_bottomMediaDock->show();
        m_bottomMediaDock->raise();
    }

    for (auto *panel : {m_historyPanel, m_taskPanel})
        if (panel) {
            const int panelWidth = qMin(400, qMax(320, winW - 32));
            panel->setPanelGeometry(QRect(panel->dockedLeft()?8:m_canvasWidget->width() - panelWidth - 8, topOffset + 8, panelWidth,
                               qMax(100, m_canvasWidget->height() - topOffset - 16)));
            if (panel->isVisible())
                panel->raise();
        }
    if (m_notifications) {
        m_notifications->setTopOffset(topOffset + 16);
        int reserved=16;
        for(auto* panel:{m_historyPanel,m_taskPanel})if(panel&&panel->isVisible()&&!panel->detached()&&!panel->dockedLeft())reserved=std::max(reserved,m_canvasWidget->width()-panel->x()+8);
        m_notifications->setRightOffset(reserved);
    }
}

void MainWindow::resizeEvent(QResizeEvent *event) {
    QMainWindow::resizeEvent(event);
    repositionOverlayPanels();
    // Publish one settled layout, rather than a canvas frame with old panel positions.
    if(isVisible()&&!isMinimized()&&m_canvasWidget) {
        // Present the canvas first, then repaint the moved glass panels from that
        // frame's crops in the same event: a deferred panel paint shows the GPU
        // glass at the new position under a panel still holding the old backdrop.
        QMetaObject::invokeMethod(m_canvasWidget,"onRenderTick",Qt::DirectConnection);
        m_canvasWidget->repaintGlassSurfaces();
    }
}

bool MainWindow::isAlwaysOnTop() const { return UI::WindowPin::enabled(this); }
void MainWindow::setAlwaysOnTop(bool pinned) {
    UI::WindowPin::apply(this, pinned);
    m_appHeader->setAlwaysOnTopState(isAlwaysOnTop());
    if (m_trayManager)
        m_trayManager->setAlwaysOnTopState(isAlwaysOnTop());
}

void MainWindow::showEvent(QShowEvent *event) {
    QMainWindow::showEvent(event);
    UI::WindowPin::apply(this, isAlwaysOnTop());
    repositionOverlayPanels();
#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(winId());
    int cornerPreference = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &cornerPreference,
                          sizeof(cornerPreference));
    // The DWM outline follows the theme accent; re-applied on every theme change.
    if (!property("themeBorderObserved").toBool()) {
        setProperty("themeBorderObserved", true);
        new UI::HeaderAppearance::Observer(this, [this] {
            const auto color = UI::Theme::border(QColor("#28374d"));
            const COLORREF border = RGB(color.red(), color.green(), color.blue());
            DwmSetWindowAttribute(reinterpret_cast<HWND>(winId()), 34 /* DWMWA_BORDER_COLOR */, &border, sizeof(border));
        });
    }
#endif
}

void MainWindow::changeEvent(QEvent *event) {
    if (event->type() == QEvent::WindowStateChange) {
        if (isMinimized()) {
            if (m_trayManager) {
                m_trayManager->handleMinimizeEvent();
            }
        }
        if (m_centralContainer) {
            if (isMaximized() || isFullScreen()) {
                m_centralContainer->setStyleSheet(
                    "#centralContainer { background-color: #0b0f17; border: none; border-radius: 0px; }");
            } else {
                m_centralContainer->setStyleSheet("#centralContainer { background-color: #0b0f17; border: none; border-radius: 0px; }");
            }
        }
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if (m_trayManager && m_trayManager->handleCloseEvent()) {
        event->ignore();
        return;
    }
    if (!saveSession()) {
        QMessageBox::warning(this, "Session save failed", m_sessionError);
        event->ignore();
        return;
    }
    event->accept();
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
    if(m_appHeader && m_bottomMediaDock && watched==m_bottomMediaDock &&
       (event->type()==QEvent::Show||event->type()==QEvent::Hide)) {
        if(auto* button=m_appHeader->findChild<QPushButton*>("mediaPanelToggleButton"))
            button->setChecked(!m_bottomMediaDock->isHidden());
    }
    if (m_catalogModal && watched == m_catalogModal && m_bottomNodeDock) {
        if (event->type() == QEvent::Show)
            m_bottomNodeDock->setCatalogVisible(true);
        else if (event->type() == QEvent::Hide || event->type() == QEvent::Close)
            m_bottomNodeDock->setCatalogVisible(false);
    }
    // This filter is installed on QApplication. Resize only this window's
    // widgets; capture overlays and independent dialogs own their mouse input.
    auto *target = qobject_cast<QWidget *>(watched);
    if (!target || target->window() != this)
        return QMainWindow::eventFilter(watched, event);
    if(event->type()==QEvent::ShortcutOverride||event->type()==QEvent::KeyPress){
        auto* key=static_cast<QKeyEvent*>(event);
        const auto virtualKey=key->nativeVirtualKey();
        QKeyEvent normalized(key->type(),virtualKey>=0x41&&virtualKey<=0x5a?int(Qt::Key_A+virtualKey-0x41):key->key(),key->modifiers());
        auto& registry=UI::ShortcutRegistry::instance();
        if(normalized.key()==Qt::Key_S&&(key->modifiers()&~Qt::KeypadModifier)==Qt::ControlModifier) { // quick save
            key->accept();
            if(event->type()==QEvent::KeyPress&&!key->isAutoRepeat())onQuickSave();
            return true;
        }
        if(normalized.key()==Qt::Key_S&&(key->modifiers()&~Qt::KeypadModifier)==(Qt::ControlModifier|Qt::ShiftModifier|Qt::AltModifier)) { // save canvas as
            key->accept();
            if(event->type()==QEvent::KeyPress&&!key->isAutoRepeat())QTimer::singleShot(0,this,&MainWindow::onSaveCanvas);
            return true;
        }
        if(normalized.key()==Qt::Key_O&&(key->modifiers()&~Qt::KeypadModifier)==Qt::ControlModifier) { // open
            key->accept();
            if(event->type()==QEvent::KeyPress&&!key->isAutoRepeat())QTimer::singleShot(0,this,&MainWindow::onOpenProject);
            return true;
        }
        if(normalized.key()==Qt::Key_S&&(key->modifiers()&~Qt::KeypadModifier)==(Qt::ControlModifier|Qt::ShiftModifier)) { // save as
            key->accept();
            if(event->type()==QEvent::KeyPress&&!key->isAutoRepeat())QTimer::singleShot(0,this,&MainWindow::onSaveProject);
            return true;
        }
        if(registry.matches("app.close_tab",key)||registry.matches("app.close_tab",&normalized)){
            key->accept();
            if(event->type()==QEvent::KeyPress&&!key->isAutoRepeat())onTabClosed(m_activeTabId);
            return true;
        }
        auto* focus=QApplication::focusWidget();
        const bool typing=qobject_cast<QLineEdit*>(focus)||qobject_cast<QTextEdit*>(focus)||qobject_cast<QPlainTextEdit*>(focus)||
                          qobject_cast<QAbstractSpinBox*>(focus)||qobject_cast<QComboBox*>(focus)||
                          (focus&&focus->property("shortcutTextEditing").toBool());
        if(m_appHeader&&!typing&&key->modifiers()==Qt::ShiftModifier)
            for(const auto* command:{"app.window.minimize","app.window.maximize","app.window.snapLeft","app.window.snapRight","app.window_size"})
                if(registry.matches(command,key)){
                    key->accept();
                    if(event->type()==QEvent::KeyPress&&!key->isAutoRepeat()){
                        const QByteArray id(command);
                        if(id.endsWith("window_size"))cycleWindowSize(); // also reachable while the canvas has focus
                        else if(id.endsWith("minimize"))emit m_appHeader->minimizeRequested();
                        else if(id.endsWith("maximize")){if(!isMaximized())emit m_appHeader->maximizeRequested();}
                        else emit m_appHeader->windowPlacementRequested(id.endsWith("Left")?-1:1);
                    }
                    return true;
                }
        for(const auto* command:{"app.history_panel","app.task_panel"}){
            if(registry.matches(command,key)||registry.matches(command,&normalized)){
                key->accept();
                if(event->type()==QEvent::KeyPress&&!key->isAutoRepeat())toggleGenerationPanel(qstrcmp(command,"app.history_panel")==0);
                return true;
            }
        }
    }
    const bool header=m_appHeader&&(target==m_appHeader||m_appHeader->isAncestorOf(target));
    if(header&&(event->type()==QEvent::MouseButtonPress||event->type()==QEvent::MouseButtonDblClick||event->type()==QEvent::MouseButtonRelease||event->type()==QEvent::MouseMove)){
        auto* mouse=static_cast<QMouseEvent*>(event);
        bool control=false;
        for(auto* widget=target;widget&&widget!=m_appHeader;widget=widget->parentWidget())
            if(widget->property("headerControl").toBool()||qobject_cast<QAbstractButton*>(widget)||qobject_cast<QLineEdit*>(widget)||qobject_cast<QAbstractSpinBox*>(widget)||qobject_cast<QComboBox*>(widget)){control=true;break;}
        if(auto* menu=qobject_cast<QMenuBar*>(target);menu&&menu->actionAt(mouse->position().toPoint()))control=true;
        if(event->type()==QEvent::MouseMove&&!control)target->setCursor(Qt::SizeAllCursor);
        if(!control){
            if(event->type()==QEvent::MouseButtonDblClick&&mouse->button()==Qt::LeftButton){
                setProperty("headerDragPending",false);
                if(isMaximized()||isFullScreen())showNormal();else showMaximized();
                mouse->accept();return true;
            }
            if(event->type()==QEvent::MouseButtonPress&&mouse->button()==Qt::LeftButton){
                setProperty("headerDragPending",true);setProperty("headerDragStart",mouse->globalPosition().toPoint());
                mouse->accept();return true;
            }
            if(event->type()==QEvent::MouseMove&&property("headerDragPending").toBool()&&(mouse->buttons()&Qt::LeftButton)){
                if((mouse->globalPosition().toPoint()-property("headerDragStart").toPoint()).manhattanLength()>=QApplication::startDragDistance()){
                    setProperty("headerDragPending",false);
                    const auto cursor=mouse->globalPosition().toPoint();
                    const auto press=property("headerDragStart").toPoint();
                    if(isMaximized()||isFullScreen()) {
                        // Restore under the cursor, keeping the grabbed spot's relative x and its depth in
                        // the header. Right after showNormal() Qt still reports the maximized size, so the
                        // restored size comes from normalGeometry(), read before the state change.
                        const QRect maximized=frameGeometry();
                        const double fraction=std::clamp(double(press.x()-maximized.x())/std::max(1,maximized.width()),0.0,1.0);
                        const int titleOffset=std::clamp(press.y()-maximized.y(),0,m_appHeader->height());
                        const QSize normal=normalGeometry().isValid()?normalGeometry().size():QSize(1400,900);
                        showNormal();
                        setGeometry(QRect(QPoint(cursor.x()-qRound(normal.width()*fraction),cursor.y()-titleOffset),normal));
                    } else {
                        // The move loop follows the cursor from here on; catch up the drag threshold first.
                        move(pos()+(cursor-press));
                    }
#ifdef _WIN32
                    // Enter the move loop synchronously: startSystemMove() posts it, so a quick drag
                    // can end before it starts and the first pixels of every drag are lost.
                    ReleaseCapture();
                    SendMessageW(reinterpret_cast<HWND>(winId()),WM_SYSCOMMAND,SC_MOVE|HTCAPTION,0);
#else
                    if(windowHandle())windowHandle()->startSystemMove();
#endif
                }
                mouse->accept();return true;
            }
            if(event->type()==QEvent::MouseButtonRelease&&mouse->button()==Qt::LeftButton){
                setProperty("headerDragPending",false);mouse->accept();return true;
            }
        }
    }
    // A drag in progress (canvas pan, node move) passing the window edge must not switch cursors.
    const bool dragging = (event->type() == QEvent::MouseMove || event->type() == QEvent::HoverMove) &&
                          QApplication::mouseButtons() != Qt::NoButton;
    if (!isMaximized() && !isFullScreen() && !dragging) {
        if (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonPress ||
            event->type() == QEvent::HoverMove) {
            QPoint globalPos = QCursor::pos();
            QPoint localPos = mapFromGlobal(globalPos);

            const int edgeSide = 8;
            const int edgeTop = 4; // Top 4px for resize only, so header/titlebar has standard cursor
            const int edgeBottom = 8;

            int w = width();
            int h = height();

            bool inX = (localPos.x() >= -2 && localPos.x() <= w + 2);
            bool inY = (localPos.y() >= -2 && localPos.y() <= h + 2);

            if (inX && inY) {
                bool left = (localPos.x() <= edgeSide);
                bool right = (localPos.x() >= w - edgeSide);
                bool top = (localPos.y() <= edgeTop);
                bool bottom = (localPos.y() >= h - edgeBottom);

                if (left || right || top || bottom) {
                    updateBorderHover(true);

                    Qt::CursorShape cursorShape = Qt::ArrowCursor;
                    Qt::Edges edges;
                    int scDir = 0;

                    if (top && left) {
                        cursorShape = Qt::SizeFDiagCursor;
                        edges = Qt::TopEdge | Qt::LeftEdge;
                        scDir = 4;
                    } else if (top && right) {
                        cursorShape = Qt::SizeBDiagCursor;
                        edges = Qt::TopEdge | Qt::RightEdge;
                        scDir = 5;
                    } else if (bottom && left) {
                        cursorShape = Qt::SizeBDiagCursor;
                        edges = Qt::BottomEdge | Qt::LeftEdge;
                        scDir = 7;
                    } else if (bottom && right) {
                        cursorShape = Qt::SizeFDiagCursor;
                        edges = Qt::BottomEdge | Qt::RightEdge;
                        scDir = 8;
                    } else if (left) {
                        cursorShape = Qt::SizeHorCursor;
                        edges = Qt::LeftEdge;
                        scDir = 1;
                    } else if (right) {
                        cursorShape = Qt::SizeHorCursor;
                        edges = Qt::RightEdge;
                        scDir = 2;
                    } else if (top) {
                        cursorShape = Qt::SizeVerCursor;
                        edges = Qt::TopEdge;
                        scDir = 3;
                    } else if (bottom) {
                        cursorShape = Qt::SizeVerCursor;
                        edges = Qt::BottomEdge;
                        scDir = 6;
                    }

                    if (event->type() == QEvent::MouseButtonPress) {
                        auto *me = static_cast<QMouseEvent *>(event);
                        if (me->button() == Qt::LeftButton && scDir > 0) {
#ifdef _WIN32
                            ReleaseCapture();
                            SendMessage(reinterpret_cast<HWND>(winId()), WM_SYSCOMMAND, SC_SIZE + scDir, 0);
                            return true;
#else
                            if (windowHandle() && windowHandle()->startSystemResize(edges)) {
                                return true;
                            }
#endif
                        }
                    }

                    // Set resize cursor on hover
                    auto *widget = qobject_cast<QWidget *>(watched);
                    if (widget) {
                        widget->setCursor(cursorShape);
                    }
                    return false;
                } else {
                    if (m_isBorderHovered) {
                        updateBorderHover(false);
                    }
                    // The welcome overlay keeps the resize cursor it was given at the edge until reset.
                    if (auto *overlay = qobject_cast<QWidget *>(watched); overlay && overlay->objectName() == "startupWelcomeScreen")
                        overlay->unsetCursor();
                    // If over header/titlebar area (y > edgeTop and y < 80), ensure arrow or appropriate
                    // child cursor
                    if (localPos.y() > edgeTop && localPos.y() < 80) {
                        auto *widget = qobject_cast<QWidget *>(watched);
                        if (widget && widget->cursor().shape() != Qt::PointingHandCursor &&
                            widget->cursor().shape() != Qt::IBeamCursor) {
                            widget->setCursor(header?Qt::SizeAllCursor:Qt::ArrowCursor);
                        }
                    }
                }
            } else {
                if (m_isBorderHovered) {
                    updateBorderHover(false);
                }
            }
        } else if (event->type() == QEvent::Leave) {
            if (m_isBorderHovered) {
                updateBorderHover(false);
            }
            if (auto *overlay = qobject_cast<QWidget *>(watched); overlay && overlay->objectName() == "startupWelcomeScreen")
                overlay->unsetCursor();
        }
    }

    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::keyPressEvent(QKeyEvent *event) {
    bool blocked = false;
    const auto input = UI::ShortcutRegistry::normalized(event);
    const auto translated =
        UI::ShortcutRegistry::instance().translate({"Холст", "App::MainWindow"}, input, &blocked);
    if (blocked) {
        event->accept();
        return;
    }
    QKeyEvent mapped(event->type(), translated[0].key(), translated[0].keyboardModifiers());
    if (translated != QKeySequence(event->keyCombination()))
        event = &mapped;

    if (event->key() == Qt::Key_F12 ||
        (event->modifiers() & Qt::ControlModifier && event->key() == Qt::Key_QuoteLeft)) {
        if (m_debugConsolePanel) {
            m_debugConsolePanel->toggleVisible();
            repositionOverlayPanels();
        }
        event->accept();
        return;
    }
    if ((event->modifiers() == Qt::ShiftModifier && event->key() == Qt::Key_F) ||
        event->key() == Qt::Key_F11) {
        toggleFullScreenMode();
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

void MainWindow::updateBorderHover(bool hovered) {
    if (m_isBorderHovered == hovered)
        return;
    // Only the state is tracked: the container sheet is identical either way, and re-setting it
    // repolished the whole window each time the cursor crossed the resize edge (visible stall).
    m_isBorderHovered = hovered;
}

bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result) {
#ifdef _WIN32
    if (eventType == "windows_generic_MSG") {
        MSG *msg = static_cast<MSG *>(message);
        // During a system resize drag the canvas swap chain and Qt's backing store
        // reach the compositor separately, so panels moved on every step show up
        // twice. Keep overlays where they are and place them once on release.
        if(msg->message==WM_ENTERSIZEMOVE) {
            setProperty("liveResize",true);setProperty("liveResizeSizing",false);
        }
        // During a resize drag the compositor shows the previous frame before the next
        // one arrives, so Qt overlays echo against the canvas. Hide them, with the
        // header, from the first sizing step until release; the canvas alone stays.
        if(msg->message==WM_SIZING&&m_canvasWidget&&!property("liveResizeHeaderHidden").toBool()) {
            setProperty("liveResizeSizing",true);setProperty("liveResizeHeaderHidden",true);
            for(auto* child:m_canvasWidget->findChildren<QWidget*>(QString(),Qt::FindDirectChildrenOnly))
                if(child->isVisible()){child->setProperty("liveResizeHidden",true);child->hide();}
            QMetaObject::invokeMethod(m_canvasWidget,"onRenderTick",Qt::DirectConnection);
        }
        if(msg->message==WM_EXITSIZEMOVE&&property("liveResize").toBool()) {
            setProperty("liveResize",false);setProperty("liveResizeSizing",false);
            if(property("liveResizeHeaderHidden").toBool()&&m_canvasWidget) {
                setProperty("liveResizeHeaderHidden",false);
                for(auto* child:m_canvasWidget->findChildren<QWidget*>(QString(),Qt::FindDirectChildrenOnly))
                    if(child->property("liveResizeHidden").toBool()){child->setProperty("liveResizeHidden",false);child->show();}
            }
            repositionOverlayPanels();
            if(m_canvasWidget){QMetaObject::invokeMethod(m_canvasWidget,"onRenderTick",Qt::DirectConnection);m_canvasWidget->repaintGlassSurfaces();}
        }
        if(msg->message==WM_WINDOWPOSCHANGING) {
            auto* position=reinterpret_cast<WINDOWPOS*>(msg->lParam);
            if(!(position->flags&SWP_NOSIZE))position->flags|=SWP_NOCOPYBITS;
        }
        if (msg->message == WM_HOTKEY && msg->wParam == ClipboardHotkeyId) {
            QTimer::singleShot(0, this, &MainWindow::showClipboardHub);
            *result = 0;
            return true;
        }
        if (msg->message == WM_HOTKEY && msg->wParam == CaptureHotkeyId) {
            QTimer::singleShot(0, this, &MainWindow::startRegionScreenshot);
            *result = 0;
            return true;
        }
        if (msg->message == WM_GETMINMAXINFO) {
            MINMAXINFO *mmi = reinterpret_cast<MINMAXINFO *>(msg->lParam);
            const qreal scale=devicePixelRatioF();
            mmi->ptMinTrackSize.x = LONG(minimumWidth()*scale);
            mmi->ptMinTrackSize.y = LONG(minimumHeight()*scale);
            *result = 0;
            return true;
        }
        // System title dragging converts the second click into a non-client event.
        if (msg->message == WM_NCLBUTTONDBLCLK && msg->wParam == HTCAPTION) {
            if (isMaximized() || isFullScreen())
                showNormal();
            else
                showMaximized();
            *result = 0;
            return true;
        }
        if (msg->message == WM_NCHITTEST) {
            if (isMaximized() || isFullScreen()) {
                updateBorderHover(false);
                return false;
            }

            int x = GET_X_LPARAM(msg->lParam);
            int y = GET_Y_LPARAM(msg->lParam);

            // lParam is in physical pixels; Qt's mapFromGlobal expects device-independent ones, so the
            // error grows with distance from the origin and broke the right and bottom edges when scaled.
            const qreal pixelRatio = devicePixelRatioF();
            QPoint localPos = mapFromGlobal(QPoint(qRound(x / pixelRatio), qRound(y / pixelRatio)));
            const int edgeSide = 8;
            const int edgeTop = 4;
            const int edgeBottom = 8;

            bool left = (localPos.x() <= edgeSide);
            bool right = (localPos.x() >= width() - edgeSide);
            bool top = (localPos.y() <= edgeTop);
            bool bottom = (localPos.y() >= height() - edgeBottom);

            if (left || right || top || bottom) {
                updateBorderHover(true);
                if (top && left) {
                    *result = HTTOPLEFT;
                    return true;
                }
                if (top && right) {
                    *result = HTTOPRIGHT;
                    return true;
                }
                if (bottom && left) {
                    *result = HTBOTTOMLEFT;
                    return true;
                }
                if (bottom && right) {
                    *result = HTBOTTOMRIGHT;
                    return true;
                }
                if (left) {
                    *result = HTLEFT;
                    return true;
                }
                if (right) {
                    *result = HTRIGHT;
                    return true;
                }
                if (top) {
                    *result = HTTOP;
                    return true;
                }
                if (bottom) {
                    *result = HTBOTTOM;
                    return true;
                }
            } else {
                updateBorderHover(false);
            }
        } else if (msg->message == WM_NCMOUSELEAVE || msg->message == WM_MOUSELEAVE) {
            updateBorderHover(false);
        }
    }
#endif
    return QMainWindow::nativeEvent(eventType, message, result);
}

} // namespace App
