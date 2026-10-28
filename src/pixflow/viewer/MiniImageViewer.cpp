#include "app/Localization.h"
#include "app/ShortcutRegistry.h"
#include "MiniImageViewer.h"
#include "../platform/windows/WindowsPlatform.h"
#include "../clipboard/ClipboardManager.h"
#include <QPainter>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QGuiApplication>
#include <cmath>

namespace QuickCanvas {

MiniImageViewer::MiniImageViewer(const QImage& image, const QString& title, QWidget* parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint),
      m_image(image), m_title(title) {
    setAttribute(Qt::WA_DeleteOnClose, false);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);

    if (!m_image.isNull()) {
        resize(std::clamp(m_image.width(), 200, 1200),
               std::clamp(m_image.height(), 150, 900));
        m_panOffset = QPointF((width() - m_image.width()) / 2.0, (height() - m_image.height()) / 2.0);
    } else {
        resize(400, 300);
    }

    WindowsPlatform::applyDarkTitleBar((HWND)winId());
}

void MiniImageViewer::setImage(const QImage& image) {
    m_image = image;
    update();
}

void MiniImageViewer::setAlwaysOnTop(bool enable) {
    if (m_alwaysOnTop != enable) {
        m_alwaysOnTop = enable;
        updateWindowFlags();
    }
}

void MiniImageViewer::setClickThrough(bool enable) {
    m_clickThrough = enable;
    WindowsPlatform::setClickThrough((HWND)winId(), enable);
}

void MiniImageViewer::setViewerOpacity(double opacity) {
    m_opacity = std::clamp(opacity, 0.1, 1.0);
    setWindowOpacity(m_opacity);
}

void MiniImageViewer::updateWindowFlags() {
    Qt::WindowFlags flags = Qt::Window | Qt::FramelessWindowHint;
    if (m_alwaysOnTop) {
        flags |= Qt::WindowStaysOnTopHint;
    }
    setWindowFlags(flags);
    show();
}

void MiniImageViewer::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.fillRect(rect(), QColor(20, 21, 24)); // Dark background

    if (m_image.isNull()) {
        painter.setPen(QColor(120, 120, 120));
        painter.drawText(rect(), Qt::AlignCenter, UI::I18n::text("Нет изображения"));
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setRenderHint(QPainter::Antialiasing, true);

    painter.translate(m_panOffset);
    painter.scale(m_zoom, m_zoom);

    if (m_rotation != 0) {
        painter.translate(m_image.width() / 2.0, m_image.height() / 2.0);
        painter.rotate(m_rotation);
        painter.translate(-m_image.width() / 2.0, -m_image.height() / 2.0);
    }

    if (m_flipH || m_flipV) {
        painter.translate(m_image.width() / 2.0, m_image.height() / 2.0);
        painter.scale(m_flipH ? -1.0 : 1.0, m_flipV ? -1.0 : 1.0);
        painter.translate(-m_image.width() / 2.0, -m_image.height() / 2.0);
    }

    painter.drawImage(0, 0, m_image);
    painter.restore();

    // Subtle window border
    painter.setPen(QPen(QColor(60, 62, 70), 1));
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
}

void MiniImageViewer::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        m_isWindowDragging = true;
        m_dragStartPos = event->globalPosition().toPoint() - frameGeometry().topLeft();
    } else if (event->button() == Qt::RightButton || event->button() == Qt::MiddleButton) {
        m_isPanning = true;
        m_dragStartPos = event->pos();
    }
}

void MiniImageViewer::mouseMoveEvent(QMouseEvent* event) {
    if (m_isWindowDragging) {
        move(event->globalPosition().toPoint() - m_dragStartPos);
    } else if (m_isPanning) {
        QPoint delta = event->pos() - m_dragStartPos;
        m_dragStartPos = event->pos();
        m_panOffset += delta;
        update();
    }
}

void MiniImageViewer::mouseReleaseEvent(QMouseEvent* event) {
    Q_UNUSED(event);
    m_isWindowDragging = false;
    m_isPanning = false;
}

void MiniImageViewer::wheelEvent(QWheelEvent* event) {
    double numDegrees = event->angleDelta().y() / 8.0;
    double numSteps = numDegrees / 15.0;
    double factor = std::pow(1.15, numSteps);

    QPoint mousePos = event->position().toPoint();
    QPointF imgPosBefore = (mousePos - m_panOffset) / m_zoom;

    m_zoom = std::clamp(m_zoom * factor, 0.05, 32.0);
    m_panOffset = mousePos - imgPosBefore * m_zoom;

    update();
    event->accept();
}

void MiniImageViewer::keyPressEvent(QKeyEvent* event) {
    auto& registry=UI::ShortcutRegistry::instance();
    registry.add("QuickCanvas::MiniImageViewer.close","Мини просмотр","Закрыть",{QKeySequence("Esc")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("Esc")[0].key(),QKeySequence("Esc")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("QuickCanvas::MiniImageViewer.through","Мини просмотр","Пропускать клики",{QKeySequence("F8"),QKeySequence("Ctrl+T")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("F8")[0].key(),QKeySequence("F8")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("QuickCanvas::MiniImageViewer.copy","Мини просмотр","Копировать",{QKeySequence("Ctrl+C")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("Ctrl+C")[0].key(),QKeySequence("Ctrl+C")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("QuickCanvas::MiniImageViewer.rotate","Мини просмотр","Поворот",{QKeySequence("R")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("R")[0].key(),QKeySequence("R")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("QuickCanvas::MiniImageViewer.flipH","Мини просмотр","Отразить горизонтально",{QKeySequence("H")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("H")[0].key(),QKeySequence("H")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("QuickCanvas::MiniImageViewer.flipV","Мини просмотр","Отразить вертикально",{QKeySequence("V")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("V")[0].key(),QKeySequence("V")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    bool blocked=false;const auto input=UI::ShortcutRegistry::normalized(event);const auto translated=property("shortcutBypass").toBool()?input:registry.translate({"Мини просмотр"},input,&blocked);if(blocked){event->accept();return;}QKeyEvent mapped(event->type(),translated[0].key(),translated[0].keyboardModifiers());if(translated!=QKeySequence(event->keyCombination()))event=&mapped;

    if (event->key() == Qt::Key_Escape) {
        close();
    } else if (event->key() == Qt::Key_F8 || (event->key() == Qt::Key_T && event->modifiers() & Qt::ControlModifier)) {
        setClickThrough(!m_clickThrough);
    } else if (event->key() == Qt::Key_C && event->modifiers() & Qt::ControlModifier) {
        ClipboardManager::instance().copyImage(m_image);
    } else if (event->key() == Qt::Key_R) {
        m_rotation = (m_rotation + 90) % 360;
        update();
    } else if (event->key() == Qt::Key_H) {
        m_flipH = !m_flipH;
        update();
    } else if (event->key() == Qt::Key_V) {
        m_flipV = !m_flipV;
        update();
    }
    QWidget::keyPressEvent(event);
}

void MiniImageViewer::contextMenuEvent(QContextMenuEvent* event) {
    QMenu menu(this);
    menu.setStyleSheet("background-color: #1e1f24; color: #ffffff; border: 1px solid #33353b;");

    QAction* actEditor = menu.addAction("Открыть в Редакторе");
    QAction* actCopy = menu.addAction("Скопировать изображение (Ctrl+C)");
    menu.addSeparator();

    QAction* actTop = menu.addAction("Поверх всех окон");
    actTop->setCheckable(true);
    actTop->setChecked(m_alwaysOnTop);

    QAction* actClickThrough = menu.addAction("Режим Click-Through (F8)");
    actClickThrough->setCheckable(true);
    actClickThrough->setChecked(m_clickThrough);

    QMenu* opacityMenu = menu.addMenu("Прозрачность");
    int opacities[] = { 100, 90, 75, 50, 25 };
    for (int op : opacities) {
        QAction* opAct = opacityMenu->addAction(QString("%1%").arg(op));
        connect(opAct, &QAction::triggered, this, [this, op]() {
            setViewerOpacity(op / 100.0);
        });
    }

    menu.addSeparator();
    QAction* actRotate = menu.addAction("Повернуть на 90° (R)");
    QAction* actFlipH = menu.addAction("Отразить по горизонтали (H)");
    QAction* actClose = menu.addAction("Закрыть (Esc)");

    connect(actEditor, &QAction::triggered, this, [this]() {
        emit openInEditorRequested(m_image);
    });
    connect(actCopy, &QAction::triggered, this, [this]() {
        ClipboardManager::instance().copyImage(m_image);
    });
    connect(actTop, &QAction::toggled, this, &MiniImageViewer::setAlwaysOnTop);
    connect(actClickThrough, &QAction::toggled, this, &MiniImageViewer::setClickThrough);
    connect(actRotate, &QAction::triggered, this, [this]() {
        m_rotation = (m_rotation + 90) % 360;
        update();
    });
    connect(actFlipH, &QAction::triggered, this, [this]() {
        m_flipH = !m_flipH;
        update();
    });
    connect(actClose, &QAction::triggered, this, &QWidget::close);

    menu.exec(event->globalPos());
}

void MiniImageViewer::closeEvent(QCloseEvent* event) {
    emit closed(this);
    QWidget::closeEvent(event);
}

} // namespace QuickCanvas
