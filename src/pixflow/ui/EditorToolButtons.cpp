#include "app/Localization.h"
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

namespace {

// ============================================================================
// SettingsIconBtn (Crisp Vector Gear)
// ============================================================================
class SettingsIconBtn : public QPushButton {
  public:
    SettingsIconBtn(QWidget *parent = nullptr) : QPushButton(parent) {
        setFixedSize(28, 28);
        setCursor(Qt::PointingHandCursor);
        setToolTip("Настройки редактора");
        setFocusPolicy(Qt::NoFocus);
    }

  protected:
    void paintEvent(QPaintEvent *) override {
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
    EditorToolButton(ToolType type, const QString &tooltip, QWidget *parent = nullptr)
        : QToolButton(parent), m_type(type) {
        setToolTip(tooltip);
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFixedSize(36, 32);
    }

    ToolType getToolType() const { return m_type; }

  protected:
    void paintEvent(QPaintEvent * /*event*/) override {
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

        QColor iconColor =
            checked ? QColor(255, 255, 255) : (hovered ? QColor(241, 245, 249) : QColor(148, 163, 184));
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
            p.drawText(r, Qt::AlignCenter, UI::I18n::text("T"));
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
            p.drawLine(cx - 4, cy - 1, cx - 4, cy - 6);     // index
            p.drawLine(cx - 1, cy - 1, cx - 1, cy - 7);     // middle
            p.drawLine(cx + 2, cy - 1, cx + 2, cy - 6);     // ring
            p.drawLine(cx + 5, cy - 1, cx + 5, cy - 4);     // pinky
            p.drawLine(cx - 5, cy + 3, cx - 7, cy + 1);     // thumb
            break;
        }
        case ToolType::Zoom: {
            // Magnifying glass with + in center
            p.drawEllipse(cx - 6, cy - 6, 9, 9);
            p.drawLine(cx + 1, cy + 1, cx + 6, cy + 6);     // handle
            p.drawLine(cx - 3, cy - 1.5, cx + 0, cy - 1.5); // + horizontal
            p.drawLine(cx - 1.5, cy - 3, cx - 1.5, cy + 0); // + vertical
            break;
        }
        }
    }

  private:
    ToolType m_type;
};

QPushButton *makeSettingsIconButton(QWidget *parent) { return new SettingsIconBtn(parent); }
QToolButton *makeEditorToolButton(ToolType type, const QString &tooltip, QWidget *parent) {
    return new EditorToolButton(type, tooltip, parent);
}
} // namespace QuickCanvas
