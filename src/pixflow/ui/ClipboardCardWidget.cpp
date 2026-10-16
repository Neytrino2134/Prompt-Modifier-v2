#include "app/Localization.h"
#include "ClipboardCardWidget.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QMenu>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QDesktopServices>
#include <QUrl>
#include <QFileInfo>

namespace QuickCanvas {

// ============================================================================
// CardIconButton implementation
// ============================================================================
CardIconButton::CardIconButton(IconType type, QWidget* parent)
    : QPushButton(parent), m_type(type) {
    setFixedSize(24, 24);
    setCursor(Qt::PointingHandCursor);
}

void CardIconButton::setPinned(bool pinned) {
    m_isPinned = pinned;
    update();
}

void CardIconButton::enterEvent(QEnterEvent* event) {
    QPushButton::enterEvent(event);
    m_isHovered = true;
    update();
}

void CardIconButton::leaveEvent(QEvent* event) {
    QPushButton::leaveEvent(event);
    m_isHovered = false;
    update();
}

void CardIconButton::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    QRect r = rect();

    // Background circle
    QColor bg = m_isHovered ? QColor(45, 110, 240, 210) : QColor(15, 20, 30, 180);
    if (m_type == IconType::Pin && m_isPinned) {
        bg = QColor(14, 116, 144, 220); // Cyan glow
    }
    p.setBrush(bg);
    p.setPen(QPen(QColor(255, 255, 255, m_isHovered ? 80 : 35), 1));
    p.drawEllipse(r.adjusted(1, 1, -1, -1));

    // Icon Drawing
    if (m_type == IconType::Pin) {
        p.save();
        p.translate(r.center());
        QColor pinColor = m_isPinned ? QColor(56, 189, 248) : (m_isHovered ? QColor(255, 255, 255) : QColor(148, 163, 184));
        p.setPen(QPen(pinColor, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(m_isPinned ? pinColor : Qt::NoBrush);

        // Pin needle & head
        p.drawLine(0, 2, 0, 6);
        QRect headRect(-3, -5, 6, 6);
        p.drawRoundedRect(headRect, 1.5, 1.5);
        p.drawLine(-4, 1, 4, 1);
        p.restore();
    } else if (m_type == IconType::Menu) {
        QColor dotColor = m_isHovered ? QColor(255, 255, 255) : QColor(203, 213, 225);
        p.setBrush(dotColor);
        p.setPen(Qt::NoPen);

        qreal cy = r.center().y();
        qreal cx = r.center().x();
        p.drawEllipse(QPointF(cx - 5.0, cy), 1.5, 1.5);
        p.drawEllipse(QPointF(cx, cy), 1.5, 1.5);
        p.drawEllipse(QPointF(cx + 5.0, cy), 1.5, 1.5);
    }
}

// ============================================================================
// ClipboardCardWidget implementation
// ============================================================================
ClipboardCardWidget::ClipboardCardWidget(const ClipboardItem& item, QWidget* parent)
    : QWidget(parent), m_item(item) {
    setFixedSize(190, 160);
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);

    setupUI();
}

void ClipboardCardWidget::setupUI() {
    // Pin button (top-left)
    m_pinButton = new CardIconButton(CardIconButton::IconType::Pin, this);
    m_pinButton->move(8, 8);
    m_pinButton->setPinned(m_item.isPinned);
    m_pinButton->setVisible(m_item.isPinned || m_isHovered);

    connect(m_pinButton, &QPushButton::clicked, this, [this]() {
        emit pinToggled(m_item.id);
    });

    // 3-dots Menu button (top-right)
    m_menuButton = new CardIconButton(CardIconButton::IconType::Menu, this);
    m_menuButton->move(width() - 32, 8);
    m_menuButton->setVisible(m_isHovered);

    connect(m_menuButton, &QPushButton::clicked, this, [this]() {
        showContextMenu(mapToGlobal(m_menuButton->geometry().bottomLeft()));
    });
}

void ClipboardCardWidget::updateItem(const ClipboardItem& item) {
    m_item = item;
    m_pinButton->setPinned(m_item.isPinned);
    m_pinButton->setVisible(m_item.isPinned || m_isHovered);
    update();
}

void ClipboardCardWidget::enterEvent(QEnterEvent* event) {
    QWidget::enterEvent(event);
    m_isHovered = true;
    m_pinButton->setVisible(true);
    m_menuButton->setVisible(true);
    update();
}

void ClipboardCardWidget::leaveEvent(QEvent* event) {
    QWidget::leaveEvent(event);
    m_isHovered = false;
    m_pinButton->setVisible(m_item.isPinned);
    m_menuButton->setVisible(false);
    update();
}

void ClipboardCardWidget::mousePressEvent(QMouseEvent* event) {
    QWidget::mousePressEvent(event);
}

void ClipboardCardWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        if (m_item.type == ClipboardItemType::Image || m_item.type == ClipboardItemType::Screenshot) {
            emit openInEditorRequested(m_item);
        } else {
            emit copyRequested(m_item);
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void ClipboardCardWidget::contextMenuEvent(QContextMenuEvent* event) {
    showContextMenu(event->globalPos());
}

void ClipboardCardWidget::showContextMenu(const QPoint& globalPos) {
    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu {"
        "  background-color: #121824;"
        "  border: 1px solid #2A364F;"
        "  border-radius: 8px;"
        "  padding: 4px;"
        "  color: #E2E8F0;"
        "  font-family: 'Segoe UI', sans-serif;"
        "}"
        "QMenu::item {"
        "  padding: 6px 20px 6px 10px;"
        "  border-radius: 4px;"
        "}"
        "QMenu::item:selected {"
        "  background-color: #1E2D4A;"
        "  color: #38BDF8;"
        "}"
        "QMenu::separator {"
        "  height: 1px;"
        "  background: #232E42;"
        "  margin: 4px 6px;"
        "}"
    );

    if (m_item.type == ClipboardItemType::Image || m_item.type == ClipboardItemType::Screenshot) {
        auto editAct = menu.addAction("🎨 Edit in PixFlow Editor");
        connect(editAct, &QAction::triggered, this, [this]() {
            emit openInEditorRequested(m_item);
        });

        auto previewAct = menu.addAction("👁️ Quick Viewer");
        connect(previewAct, &QAction::triggered, this, [this]() {
            emit previewRequested(m_item);
        });
    }

    auto copyAct = menu.addAction("📋 Copy to Clipboard");
    connect(copyAct, &QAction::triggered, this, [this]() {
        emit copyRequested(m_item);
    });

    auto pinAct = menu.addAction(m_item.isPinned ? "📍 Unpin Item" : "📌 Pin Item");
    connect(pinAct, &QAction::triggered, this, [this]() {
        emit pinToggled(m_item.id);
    });

    menu.addSeparator();

    if (m_item.type == ClipboardItemType::Image || m_item.type == ClipboardItemType::Screenshot) {
        auto saveAct = menu.addAction("💾 Save As...");
        connect(saveAct, &QAction::triggered, this, [this]() {
            QImage img = ClipboardHistory::instance().loadFullImage(m_item.id);
            if (!img.isNull()) {
                QString path = QFileDialog::getSaveFileName(this, "Save Image", "screenshot.png", "PNG Image (*.png);;JPEG Image (*.jpg)");
                if (!path.isEmpty()) img.save(path);
            }
        });
    }

    if (m_item.type == ClipboardItemType::File && !m_item.filePath.isEmpty()) {
        auto revealAct = menu.addAction("📂 Reveal in Explorer");
        connect(revealAct, &QAction::triggered, this, [this]() {
            QFileInfo fi(m_item.filePath);
            QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absolutePath()));
        });
    }

    if (m_item.type == ClipboardItemType::Link && !m_item.linkUrl.isEmpty()) {
        auto openLinkAct = menu.addAction("🌐 Open in Browser");
        connect(openLinkAct, &QAction::triggered, this, [this]() {
            QDesktopServices::openUrl(QUrl(m_item.linkUrl));
        });
    }

    menu.addSeparator();
    auto delAct = menu.addAction("🗑️ Delete");
    connect(delAct, &QAction::triggered, this, [this]() {
        emit deleteRequested(m_item.id);
    });

    menu.exec(globalPos);
}

QString ClipboardCardWidget::formatRelativeTime(const QDateTime& dt) const {
    if (!dt.isValid()) return "Recently";
    qint64 secs = dt.secsTo(QDateTime::currentDateTime());
    if (secs < 60) return "Just now";
    if (secs < 3600) return QString("%1 min ago").arg(secs / 60);
    if (secs < 86400) return QString("%1 hour%2 ago").arg(secs / 3600).arg(secs / 3600 > 1 ? "s" : "");
    return QString("%1 day%2 ago").arg(secs / 86400).arg(secs / 86400 > 1 ? "s" : "");
}

QString ClipboardCardWidget::formatFileSize(qint64 bytes) const {
    if (bytes < 1024) return QString("%1 B").arg(bytes);
    if (bytes < 1024 * 1024) return QString("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    if (bytes < 1024 * 1024 * 1024) return QString("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
    return QString("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 1);
}

void ClipboardCardWidget::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    QRect rect = this->rect();
    int radius = 12;

    // Background Card Styling
    QColor bgColor = m_isHovered ? QColor(24, 32, 48) : QColor(16, 22, 34);
    QColor borderColor = m_isHovered ? QColor(56, 140, 253, 180) : QColor(255, 255, 255, 22);

    QPainterPath path;
    path.addRoundedRect(rect.adjusted(1, 1, -1, -1), radius, radius);
    p.fillPath(path, bgColor);
    p.setPen(QPen(borderColor, m_isHovered ? 1.5 : 1.0));
    p.drawPath(path);

    // Render by type
    if (m_item.type == ClipboardItemType::Image || m_item.type == ClipboardItemType::Screenshot) {
        // Thumbnail preview
        QImage thumb = ClipboardHistory::instance().loadThumbnail(m_item.id);
        QRect previewRect(8, 8, width() - 16, 106);

        if (!thumb.isNull()) {
            p.save();
            QPainterPath clipPath;
            clipPath.addRoundedRect(previewRect, 8, 8);
            p.setClipPath(clipPath);

            QImage scaled = thumb.scaled(previewRect.size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            int xOff = (previewRect.width() - scaled.width()) / 2;
            int yOff = (previewRect.height() - scaled.height()) / 2;
            p.drawImage(previewRect.x() + xOff, previewRect.y() + yOff, scaled);
            p.restore();
        } else {
            p.fillRect(previewRect, QColor(25, 32, 46));
            p.setPen(QColor(100, 116, 139));
            p.drawText(previewRect, Qt::AlignCenter, UI::I18n::text("Image"));
        }

        // Footer info (Time ago, dimensions)
        p.setPen(QColor(148, 163, 184));
        QFont font = p.font();
        font.setPointSize(8);
        p.setFont(font);

        QString timeStr = formatRelativeTime(m_item.timestamp);
        p.drawText(10, 130, UI::I18n::text(timeStr));

        QString dimStr = QString("⛶ %1 × %2").arg(m_item.dimensions.width()).arg(m_item.dimensions.height());
        p.drawText(10, 146, UI::I18n::text(dimStr));

        // Vector badge in bottom right (photo or screenshot)
        p.save();
        p.setPen(QPen(QColor(148, 163, 184), 1.2));
        if (m_item.type == ClipboardItemType::Screenshot) {
            // Scissors icon / crop mark
            p.drawRect(width() - 24, 134, 12, 9);
            p.drawLine(width() - 24, 131, width() - 20, 134);
        } else {
            // Picture frame icon
            p.drawRoundedRect(width() - 24, 134, 12, 9, 1, 1);
            p.drawEllipse(width() - 22, 136, 2, 2);
        }
        p.restore();

    } else if (m_item.type == ClipboardItemType::ColorPalette) {
        // Color swatches preview
        QRect previewRect(10, 36, width() - 20, 48);
        if (!m_item.colorSwatches.isEmpty()) {
            int swatchWidth = previewRect.width() / m_item.colorSwatches.size();
            for (int i = 0; i < m_item.colorSwatches.size(); ++i) {
                QRect swatch(previewRect.x() + i * swatchWidth, previewRect.y(), swatchWidth - 2, previewRect.height());
                p.fillRect(swatch, QColor(m_item.colorSwatches[i]));
            }
        } else {
            p.fillRect(previewRect, QColor(m_item.colorHex.isEmpty() ? "#7A5CFF" : m_item.colorHex));
        }

        // Hex badge
        p.setPen(QColor(226, 232, 240));
        QFont font = p.font();
        font.setBold(true);
        font.setPointSize(9);
        p.setFont(font);
        p.drawText(QRect(10, 92, width() - 20, 18), Qt::AlignLeft, "✦ " + m_item.colorHex);

        // Footer
        font.setBold(false);
        font.setPointSize(8);
        p.setFont(font);
        p.setPen(QColor(148, 163, 184));
        p.drawText(10, 130, formatRelativeTime(m_item.timestamp));
        p.drawText(10, 146, QString("⛶ %1 × %2").arg(m_item.dimensions.width()).arg(m_item.dimensions.height()));

    } else if (m_item.type == ClipboardItemType::Text || m_item.type == ClipboardItemType::Link) {
        // Header lines icon
        p.save();
        p.setPen(QPen(QColor(100, 116, 139), 1.5, Qt::SolidLine, Qt::RoundCap));
        if (m_item.type == ClipboardItemType::Link) {
            // Link icon
            p.drawEllipse(36, 18, 6, 6);
            p.drawEllipse(42, 18, 6, 6);
        } else {
            p.drawLine(36, 16, 46, 16);
            p.drawLine(36, 20, 46, 20);
            p.drawLine(36, 24, 43, 24);
        }
        p.restore();

        // Text snippet
        QRect textRect(12, 38, width() - 24, 76);
        p.setPen(QColor(203, 213, 225));
        QFont font = p.font();
        font.setPointSize(8);
        p.setFont(font);
        p.drawText(textRect, Qt::AlignLeft | Qt::TextWordWrap, m_item.textContent);

        // Footer
        p.setPen(QColor(148, 163, 184));
        p.drawText(10, 130, formatRelativeTime(m_item.timestamp));
        p.drawText(10, 146, QString("Text (%1 chars)").arg(m_item.charCount));

    } else if (m_item.type == ClipboardItemType::File) {
        // File document icon
        p.save();
        p.setPen(QPen(QColor(148, 163, 184), 1.5));
        p.setBrush(QColor(30, 40, 60));
        QRect fileDoc(width() / 2 - 12, 36, 24, 30);
        p.drawRoundedRect(fileDoc, 2, 2);
        p.drawLine(fileDoc.x() + 4, fileDoc.y() + 8, fileDoc.right() - 4, fileDoc.y() + 8);
        p.drawLine(fileDoc.x() + 4, fileDoc.y() + 14, fileDoc.right() - 4, fileDoc.y() + 14);
        p.drawLine(fileDoc.x() + 4, fileDoc.y() + 20, fileDoc.right() - 8, fileDoc.y() + 20);
        p.restore();

        // File name
        QRect nameRect(10, 78, width() - 20, 32);
        QFont font = p.font();
        font.setPointSize(8);
        font.setBold(true);
        p.setFont(font);
        p.setPen(QColor(226, 232, 240));
        p.drawText(nameRect, Qt::AlignCenter | Qt::TextWordWrap, m_item.fileName);

        // Footer
        font.setBold(false);
        p.setFont(font);
        p.setPen(QColor(148, 163, 184));
        p.drawText(10, 130, formatRelativeTime(m_item.timestamp));
        p.drawText(10, 146, QString("File • %1").arg(formatFileSize(m_item.fileSizeBytes)));
    }
}

} // namespace QuickCanvas
