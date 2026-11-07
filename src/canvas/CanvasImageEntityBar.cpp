#include "CanvasWidgetSupport.h"
#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "services/StoragePaths.h"
#include <QClipboard>
#include <QImageReader>
#include <QPlainTextEdit>
#include <QKeyEvent>

namespace UI {
namespace {
// close, embed into an Image Viewer node, copy, download, scale to 100 %
constexpr int kButtons = 5;
constexpr float kButton = 26.f, kGap = 2.f, kPad = 3.f;
const char *const kTitles[kButtons] = {"Close Image", "Embed in Image Viewer", "Copy Image", "Download Image",
                                       "Scale 100%"};

// A text frame has no file: it only needs close, embed into a Text node and copy.
int buttonCount(const std::shared_ptr<Canvas::ImageEntity> &entity) {
    return entity && entity->isTextFrame() ? 3 : kButtons;
}

void ensureTexture(Rendering::TextureManager *textures, const std::string &key, const std::function<QImage()> &paint) {
    if (textures->getTextureSRV(key))
        return;
    const auto image = paint().convertToFormat(QImage::Format_RGBA8888);
    textures->createTextureRGBA(key, image.constBits(), uint32_t(image.width()), uint32_t(image.height()), false, false);
}
} // namespace

namespace {
// Commits on focus loss or Ctrl+Enter, cancels on Esc.
class TextFrameEditor final : public QPlainTextEdit {
public:
    using QPlainTextEdit::QPlainTextEdit;
    std::function<void(bool)> finish;
    void end(bool commit) {
        if (m_done)
            return;
        m_done = true;
        if (finish)
            finish(commit);
        hide();
        deleteLater();
    }
protected:
    void focusOutEvent(QFocusEvent *event) override {
        QPlainTextEdit::focusOutEvent(event);
        end(true);
    }
    void keyPressEvent(QKeyEvent *event) override {
        if (event->key() == Qt::Key_Escape) {
            end(false);
            return;
        }
        if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && (event->modifiers() & Qt::ControlModifier)) {
            end(true);
            return;
        }
        QPlainTextEdit::keyPressEvent(event);
    }
private:
    bool m_done{false};
};
} // namespace

void CanvasWidget::syncTextFrameEditor() {
    auto *editor = static_cast<TextFrameEditor *>(findChild<QPlainTextEdit *>("TextFrameEditor", Qt::FindDirectChildrenOnly));
    if (!editor)
        return;
    const auto frame = std::dynamic_pointer_cast<Canvas::ImageEntity>(
        m_scene.getEntity(editor->property("frameId").toULongLong()));
    if (!frame) {
        editor->end(false);
        return;
    }
    const auto b = frame->getBounds();
    const float w = float(width()), h = float(height());
    const auto topLeft = m_camera.worldToScreen(b.x, b.y, w, h);
    const auto bottomRight = m_camera.worldToScreen(b.right(), b.bottom(), w, h);
    const float zoom = std::max(.05f, m_camera.getZoom());
    const QRect rect(QPoint(qRound(topLeft.x), qRound(topLeft.y)), QPoint(qRound(bottomRight.x), qRound(bottomRight.y)));
    if (editor->geometry() != rect)
        editor->setGeometry(rect);
    const int pixel = std::max(1, qRound(16 * zoom));
    if (editor->property("pixel").toInt() != pixel) {
        editor->setProperty("pixel", pixel);
        editor->setStyleSheet(QString("QPlainTextEdit{background:#0f172a;color:#e2e8f0;border:%1px solid #475569;"
                                      "padding:%2px;font-family:'Segoe UI';font-size:%3px;selection-background-color:#0ea5e9;}")
                                  .arg(std::max(1, qRound(1.5 * zoom))).arg(std::max(2, qRound(10 * zoom))).arg(pixel));
    }
}

void CanvasWidget::editTextFrame(const std::shared_ptr<Canvas::ImageEntity> &frame) {
    if (!frame || !frame->isTextFrame())
        return;
    if (auto *old = static_cast<TextFrameEditor *>(findChild<QPlainTextEdit *>("TextFrameEditor", Qt::FindDirectChildrenOnly)))
        old->end(true);
    auto *editor = new TextFrameEditor(this);
    editor->setObjectName("TextFrameEditor");
    editor->setProperty("frameId", QVariant::fromValue(qulonglong(frame->getId())));
    editor->setFrameShape(QFrame::NoFrame);
    editor->setPlainText(QString::fromStdString(frame->getText()));
    editor->moveCursor(QTextCursor::End);
    const QPointer<CanvasWidget> self(this);
    const std::weak_ptr<Canvas::ImageEntity> weak = frame;
    editor->finish = [self, weak](bool commit) {
        auto *edit = self ? self->findChild<QPlainTextEdit *>("TextFrameEditor", Qt::FindDirectChildrenOnly) : nullptr;
        const auto target = weak.lock();
        if (commit && edit && target)
            target->setText(edit->toPlainText().toStdString());
        if (self) {
            self->requestFrame();
            self->update();
        }
    };
    syncTextFrameEditor();
    editor->show();
    editor->setFocus();
    requestFrame();
}

void CanvasWidget::createTextFrame(const QString &text, const Canvas::Rect &bounds) {
    auto entity = std::make_shared<Canvas::ImageEntity>(m_scene.generateId(), std::string(), bounds, 0, 0);
    entity->setTextFrame(true);
    entity->setText(text.toStdString());
    entity->setTitle("Text frame");
    m_scene.clearSelection();
    entity->setSelected(true);
    m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(
        &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{entity}));
    emit statusMessageChanged("Text placed on the canvas without a node");
    requestFrame();
    update();
}

std::shared_ptr<Canvas::ImageEntity> CanvasWidget::hoveredImageEntity() const {
    return std::dynamic_pointer_cast<Canvas::ImageEntity>(m_scene.getEntity(m_imageBarEntity));
}

std::optional<CanvasWidget::ImageBar> CanvasWidget::imageEntityBar() const {
    const auto entity = hoveredImageEntity();
    if (!entity)
        return std::nullopt;
    const auto b = entity->getBounds();
    const float w = float(width()), h = float(height());
    const auto topLeft = m_camera.worldToScreen(b.x, b.y, w, h);
    const auto bottomRight = m_camera.worldToScreen(b.right(), b.bottom(), w, h);
    if (bottomRight.x - topLeft.x < 150.f || bottomRight.y - topLeft.y < 60.f)
        return std::nullopt;
    ImageBar bar;
    bar.id = entity->getId();
    const int count = buttonCount(entity);
    const float barW = count * kButton + (count - 1) * kGap + kPad * 2.f, barH = kButton + kPad * 2.f;
    const float x = std::clamp(bottomRight.x - 6.f - barW, topLeft.x + 6.f, std::max(topLeft.x + 6.f, w - 8.f - barW));
    const float y = std::clamp(topLeft.y + 6.f, 8.f, std::max(8.f, bottomRight.y - 6.f - barH));
    bar.pill = {x, y, barW, barH};
    for (int i = 0; i < count; ++i)
        bar.buttons[i] = {x + kPad + (count - 1 - i) * (kButton + kGap), y + kPad, kButton, kButton}; // 1:1 on the left, close on the right
    return bar;
}

int CanvasWidget::imageBarHit(QPointF pos) const {
    const auto bar = imageEntityBar();
    if (!bar)
        return -1;
    const int count = buttonCount(hoveredImageEntity());
    for (int i = 0; i < count; ++i)
        if (bar->buttons[i].contains(float(pos.x()), float(pos.y())))
            return i;
    return bar->pill.contains(float(pos.x()), float(pos.y())) ? kButtons : -1;
}

bool CanvasWidget::imageBarPointerHover(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    // The bar belongs to the image under the cursor (or to the one whose bar the cursor is on).
    Canvas::EntityId hovered = 0;
    if (imageBarHit(event->position()) >= 0)
        hovered = m_imageBarEntity;
    else if (const auto hit = m_scene.hitTest(worldPos.x, worldPos.y); hit && hit->getType() == Canvas::EntityType::Image)
        hovered = hit->getId();
    const bool changed = hovered != m_imageBarEntity;
    m_imageBarEntity = hovered;
    const int hit = imageBarHit(event->position());
    const int button = hit >= 0 && hit < kButtons ? hit : -1;
    if (changed || button != m_imageBarButton) {
        StyledTooltip::hideTooltip();
        if (button >= 0) {
            const auto bar = imageEntityBar();
            const auto &r = bar->buttons[button];
            static const char *const kTextTitles[3] = {"Close Text Frame", "Embed in Text node", "Copy Text"};
            const auto owner = hoveredImageEntity();
            StyledTooltip::showTooltip(I18n::text(owner && owner->isTextFrame() ? kTextTitles[button] : kTitles[button]),
                                       mapToGlobal(QPoint(qRound(r.x + r.width * .5f), qRound(r.y))),
                                       TooltipPlacement::Top);
        }
        m_imageBarButton = button;
        requestFrame();
    }
    if (hit >= 0) {
        setCursor(Qt::PointingHandCursor);
        event->accept();
        return true;
    }
    return false;
}

bool CanvasWidget::imageBarPress(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton)
        return false;
    const int hit = imageBarHit(event->position());
    if (hit < 0)
        return false;
    event->accept();
    StyledTooltip::hideTooltip();
    if (hit >= kButtons)
        return true; // the bar background swallows the click
    const auto entity = hoveredImageEntity();
    if (!entity)
        return true;
    const auto path = QString::fromStdString(entity->getFilePath());
    const auto bounds = entity->getBounds();
    if (entity->isTextFrame() && hit > 2)
        return true;
    if (entity->isTextFrame() && hit != 0) {
        const auto text = QString::fromStdString(entity->getText());
        if (hit == 2) {
            QApplication::clipboard()->setText(text);
            emit statusMessageChanged("Text copied to clipboard");
        } else { // embed into a new Text node in place of the frame
            auto node = Canvas::NodeFactory::createTextInputNode(m_scene.generateId(), bounds.x, bounds.y);
            node->setContentText(text.toStdString());
            node->setSelected(true);
            auto batch = std::make_unique<Commands::CompositeCommand>("Embed text in Text node");
            batch->add(std::make_unique<Commands::DeleteEntitiesCommand>(
                &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{entity}));
            batch->add(std::make_unique<Commands::AddEntitiesCommand>(
                &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{node}));
            m_imageBarEntity = 0;
            m_imageBarButton = -1;
            m_scene.clearSelection();
            m_commandHistory.executeCommand(std::move(batch));
            emit statusMessageChanged("Text embedded in a Text node");
        }
        requestFrame();
        update();
        return true;
    }
    switch (hit) {
    case 0: { // close
        m_imageBarEntity = 0;
        m_imageBarButton = -1;
        m_commandHistory.executeCommand(std::make_unique<Commands::DeleteEntitiesCommand>(
            &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{entity}));
        emit statusMessageChanged("Image removed");
        break;
    }
    case 1: { // embed into a new Image Viewer node in place of the image
        auto node = Canvas::NodeFactory::createImageViewerNode(m_scene.generateId(), bounds.x, bounds.y, path.toStdString());
        node->setSelected(true);
        auto batch = std::make_unique<Commands::CompositeCommand>("Embed image in Image Viewer");
        batch->add(std::make_unique<Commands::DeleteEntitiesCommand>(
            &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{entity}));
        batch->add(std::make_unique<Commands::AddEntitiesCommand>(
            &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{node}));
        m_imageBarEntity = 0;
        m_imageBarButton = -1;
        m_scene.clearSelection();
        m_commandHistory.executeCommand(std::move(batch));
        emit statusMessageChanged("Image embedded in an Image Viewer node");
        break;
    }
    case 2: { // copy
        const QImage image(path);
        if (!image.isNull()) {
            QApplication::clipboard()->setImage(image);
            emit statusMessageChanged("Image copied to clipboard");
        }
        break;
    }
    case 3: { // download
        QString error;
        const auto saved = Services::StoragePaths::copyFile(path, Services::StoragePaths::Category::Images, &error, "Image");
        emit statusMessageChanged(saved.isEmpty() ? error : "Saved image to: " + saved);
        break;
    }
    case 4: { // scale to the pixel size of the file, around the current centre
        QSize size(entity->getOriginalWidth(), entity->getOriginalHeight());
        if (size.isEmpty())
            size = QImageReader(path).size();
        if (size.isEmpty())
            break;
        const Canvas::Rect after{bounds.x + (bounds.width - float(size.width())) * .5f,
                                 bounds.y + (bounds.height - float(size.height())) * .5f, float(size.width()),
                                 float(size.height())};
        m_commandHistory.executeCommand(
            std::make_unique<Commands::ResizeEntityCommand>(&m_scene, entity->getId(), bounds, after));
        emit statusMessageChanged("Image scaled to 100%");
        break;
    }
    default:
        break;
    }
    requestFrame();
    update();
    return true;
}

void CanvasWidget::addImageBarVisuals(Rendering::HostedNodeFrame &frame) {
    syncTextFrameEditor(); // keeps an open in-place text editor glued to its frame while the view moves
    const auto bar = imageEntityBar();
    if (!bar)
        return;
    auto *textures = m_textureManager.get();
    const float dpr = float(devicePixelRatioF());
    const auto accent = UI::Theme::primary();
    const int hover = m_imageBarButton;
    const int count = buttonCount(hoveredImageEntity());
    const auto key = "node_tex_imgbar_" + std::to_string(hover) + "_" + std::to_string(count) + "_" + std::to_string(dpr) + "_" +
                     std::to_string(accent.rgba());
    ensureTexture(textures, key, [&] {
        const auto r = bar->pill;
        QImage image((QSizeF(r.width, r.height) * dpr).toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::TextAntialiasing);
        p.scale(dpr, dpr);
        p.setPen(QPen(UI::Theme::color(51, 65, 85, 200), 1.0));
        p.setBrush(UI::Theme::color(15, 23, 42, 235));
        p.drawRoundedRect(QRectF(.5, .5, r.width - 1, r.height - 1), 7, 7);
        for (int i = 0; i < count; ++i) {
            const QRectF box(kPad + (count - 1 - i) * (kButton + kGap), kPad, kButton, kButton);
            const bool active = hover == i;
            if (active) {
                p.setPen(Qt::NoPen);
                p.setBrush(i == 0 ? UI::Theme::color(239, 68, 68, 80) : UI::Theme::color(56, 189, 248, 70));
                p.drawRoundedRect(box, 5, 5);
            }
            const QColor ink = active ? (i == 0 ? UI::Theme::color(248, 113, 113) : UI::Theme::color(255, 255, 255))
                                      : UI::Theme::color(148, 163, 184);
            p.setPen(QPen(ink, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            const float cx = float(box.center().x()), cy = float(box.center().y());
            if (i == 0) {
                p.drawLine(QPointF(cx - 3.5, cy - 3.5), QPointF(cx + 3.5, cy + 3.5));
                p.drawLine(QPointF(cx + 3.5, cy - 3.5), QPointF(cx - 3.5, cy + 3.5));
            } else if (i == 1) { // embed: the node "detach" glyph with the arrow pointing inward
                p.drawLine(QPointF(cx - 4.0, cy - 1.0), QPointF(cx - 4.0, cy + 4.0));
                p.drawLine(QPointF(cx - 4.0, cy + 4.0), QPointF(cx + 1.0, cy + 4.0));
                p.drawLine(QPointF(cx + 4.0, cy - 4.0), QPointF(cx - 0.5, cy + 0.5));
                p.drawLine(QPointF(cx - 0.5, cy + 0.5), QPointF(cx - 0.5, cy - 3.5));
                p.drawLine(QPointF(cx - 0.5, cy + 0.5), QPointF(cx + 3.5, cy + 0.5));
            } else if (i == 2) { // copy
                p.drawRoundedRect(QRectF(cx - 5, cy - 2, 7, 8), 1.4, 1.4);
                p.drawRoundedRect(QRectF(cx - 2, cy - 6, 7, 8), 1.4, 1.4);
            } else if (i == 3) { // download
                p.drawLine(QPointF(cx, cy - 5.5), QPointF(cx, cy + 2));
                p.drawLine(QPointF(cx - 3.2, cy - 1.2), QPointF(cx, cy + 2));
                p.drawLine(QPointF(cx + 3.2, cy - 1.2), QPointF(cx, cy + 2));
                p.drawLine(QPointF(cx - 5, cy + 3), QPointF(cx - 5, cy + 6));
                p.drawLine(QPointF(cx - 5, cy + 6), QPointF(cx + 5, cy + 6));
                p.drawLine(QPointF(cx + 5, cy + 6), QPointF(cx + 5, cy + 3));
            } else { // 1:1
                QFont font("Segoe UI");
                font.setPixelSize(10);
                font.setBold(true);
                p.setFont(font);
                p.drawText(box, Qt::AlignCenter, "1:1");
            }
        }
        return image;
    });
    frame.overlays.push_back({bar->pill, key, 1.f});
}

} // namespace UI
