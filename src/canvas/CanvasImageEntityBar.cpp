#include "CanvasWidgetSupport.h"
#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "canvas/ImageInputSources.h"
#include "rendering/NodeAppearance.h"
#include "rendering/nodes/NodePaintPrimitives.h"
#include "services/StoragePaths.h"
#include <QClipboard>
#include <QFileInfo>
#include <QImageReader>
#include <QPlainTextEdit>
#include <QKeyEvent>
#include <QTextDocument>
#include <QAbstractTextDocumentLayout>
#include <QTextCursor>
#include <QPointer>
#include <QTextOption>
#include "app/ColorPresetMenu.h"
#include "core/text/NoteNodeState.h"

namespace UI {
namespace {
constexpr int kButtons = 6;
constexpr int kEmbedInput = 5;
constexpr float kButton = 26.f, kGap = 2.f, kPad = 3.f;
const char *const kTitles[kButtons] = {"Close Image", "Embed in Image Viewer", "Copy Image", "Download Image",
                                       "Scale 100%", "Embed in Image Input"};

float pillWidth(int count) { return count * kButton + (count - 1) * kGap + 2 * kPad; }
float buttonLeft(int button, int count) {
    constexpr int imageColumns[]{5, 4, 2, 1, 0, 3};
    const int column = count == kButtons ? imageColumns[button] : count - 1 - button;
    return kPad + column * (kButton + kGap);
}

// A text frame has no file: close, embed into a Text node, embed into a Note node and copy.
int buttonCount(const std::shared_ptr<Canvas::ImageEntity> &entity) {
    return entity && entity->isTextFrame() ? 4 : kButtons;
}
// Glyph of a text-frame button: 0 close, 1 embed (Text and Note share it), 2 copy.
constexpr int kTextGlyph[4] = {0, 1, 1, 2};
constexpr int kStyleButtons = 8;
const char *const kStyleTitles[kStyleButtons] = {"Decrease font size", "Increase font size", "Bold", "Italic",
                                                 "Align left", "Align center", "Align right", "Text color"};

void ensureTexture(Rendering::TextureManager *textures, const std::string &key, const std::function<QImage()> &paint) {
    if (textures->getTextureSRV(key))
        return;
    const auto image = paint().convertToFormat(QImage::Format_RGBA8888);
    textures->createTextureRGBA(key, image.constBits(), uint32_t(image.width()), uint32_t(image.height()), false, false);
}
} // namespace

namespace {
// Invisible keyboard/caret engine of an in-place text frame edit: the frame itself draws the text, caret and
// selection (see ImageRendererEntities), this widget only owns focus, input and the text cursor.
// Commits on focus loss or Ctrl+Enter, cancels on Esc. A click inside the frame being edited keeps it open.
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
    void paintEvent(QPaintEvent *) override {}
    void focusOutEvent(QFocusEvent *event) override {
        QPlainTextEdit::focusOutEvent(event);
        const QRect frame = property("frameScreenRect").toRect();
        if (event->reason() == Qt::MouseFocusReason && parentWidget() &&
            frame.adjusted(-10, -10, 10, 10).contains(parentWidget()->mapFromGlobal(QCursor::pos())))
            return; // the canvas moves the caret and gives the focus back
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
    editor->setProperty("frameScreenRect", QRect(QPoint(qRound(topLeft.x), qRound(topLeft.y)),
                                                 QPoint(qRound(bottomRight.x), qRound(bottomRight.y))));
    // The widget stays a 1 px focus holder at the frame's corner (keeps the IME near the text).
    const QRect holder(qRound(topLeft.x), qRound(topLeft.y), 1, 1);
    if (editor->geometry() != holder)
        editor->setGeometry(holder);
}

int CanvasWidget::textFramePosition(const std::shared_ptr<Canvas::ImageEntity> &frame, const Canvas::Point2D &world) const {
    // Same layout as the frame's texture (ImageRendererEntities), in world units.
    const auto b = frame->getBounds();
    const auto &style = frame->textStyle();
    QFont font("Segoe UI");
    font.setPixelSize(std::max(1, style.fontSize));
    font.setBold(style.bold);
    font.setItalic(style.italic);
    QTextDocument doc;
    doc.setDocumentMargin(0);
    doc.setDefaultFont(font);
    QTextOption option;
    option.setAlignment(style.align == 1 ? Qt::AlignHCenter : style.align == 2 ? Qt::AlignRight : Qt::AlignLeft);
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    doc.setDefaultTextOption(option);
    doc.setTextWidth(std::max(1.0, double(b.width) - 24.0));
    doc.setPlainText(QString::fromStdString(frame->getText()));
    const int position = doc.documentLayout()->hitTest(QPointF(world.x - b.x - 12.f, world.y - b.y - 12.f), Qt::FuzzyHit);
    return position < 0 ? int(doc.characterCount()) - 1 : position;
}

bool CanvasWidget::textFrameEditPointer(QMouseEvent *event, int phase) {
    // phase: 0 press, 1 move, 2 release, 3 double click. Mouse editing of a text frame being edited in place.
    auto *editor = static_cast<TextFrameEditor *>(findChild<QPlainTextEdit *>("TextFrameEditor", Qt::FindDirectChildrenOnly));
    if (!editor)
        return false;
    const auto frame = std::dynamic_pointer_cast<Canvas::ImageEntity>(
        m_scene.getEntity(editor->property("frameId").toULongLong()));
    if (!frame)
        return false;
    const auto world = m_camera.screenToWorld(float(event->position().x()), float(event->position().y()),
                                              float(width()), float(height()));
    const auto b = frame->getBounds();
    const bool inside = world.x >= b.x && world.x <= b.right() && world.y >= b.y && world.y <= b.bottom();
    if (phase == 1) {
        if (!property("textFrameSelecting").toBool() || !(event->buttons() & Qt::LeftButton))
            return false;
        auto cursor = editor->textCursor();
        cursor.setPosition(textFramePosition(frame, world), QTextCursor::KeepAnchor);
        editor->setTextCursor(cursor);
        setCursor(Qt::IBeamCursor);
        event->accept();
        return true;
    }
    if (phase == 2) {
        if (!property("textFrameSelecting").toBool())
            return false;
        setProperty("textFrameSelecting", false);
        event->accept();
        return true;
    }
    if (event->button() != Qt::LeftButton)
        return false;
    if (phase == 0) { // the frame's border / corners resize it while the text stays in edit mode
        Canvas::EntityId gripId = 0;
        if (imageResizeHandleAt(world, &gripId) && gripId == frame->getId()) {
            editor->setFocus(Qt::OtherFocusReason);
            return false;
        }
    }
    if (!inside) {
        editor->end(true); // a click elsewhere finishes the edit and does its usual job
        return false;
    }
    auto cursor = editor->textCursor();
    const int position = textFramePosition(frame, world);
    if (phase == 3) {
        cursor.setPosition(position);
        cursor.select(QTextCursor::WordUnderCursor);
    } else {
        cursor.setPosition(position, (event->modifiers() & Qt::ShiftModifier) ? QTextCursor::KeepAnchor
                                                                              : QTextCursor::MoveAnchor);
        setProperty("textFrameSelecting", true);
    }
    editor->setTextCursor(cursor);
    editor->setFocus(Qt::OtherFocusReason);
    setCursor(Qt::IBeamCursor);
    requestFrame();
    event->accept();
    return true;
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
    editor->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    editor->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    const QString original = QString::fromStdString(frame->getText());
    editor->setPlainText(original);
    editor->moveCursor(QTextCursor::End);
    const QPointer<CanvasWidget> self(this);
    const std::weak_ptr<Canvas::ImageEntity> weak = frame;
    // Every keystroke and caret move goes straight into the frame, which redraws itself.
    const auto push = [self, weak, editor] {
        const auto target = weak.lock();
        if (!target || !self)
            return;
        const auto text = editor->toPlainText().toStdString();
        if (text != target->getText())
            target->setText(text);
        const auto cursor = editor->textCursor();
        target->setEditCursor(cursor.position(), cursor.anchor());
        self->requestFrame();
        self->update();
    };
    connect(editor, &QPlainTextEdit::textChanged, this, push);
    connect(editor, &QPlainTextEdit::cursorPositionChanged, this, push);
    connect(editor, &QPlainTextEdit::selectionChanged, this, push);
    editor->finish = [self, weak, original](bool commit) {
        auto *edit = self ? self->findChild<QPlainTextEdit *>("TextFrameEditor", Qt::FindDirectChildrenOnly) : nullptr;
        const auto target = weak.lock();
        if (target) {
            target->setText(commit && edit ? edit->toPlainText().toStdString() : original.toStdString());
            target->setEditCursor(-1, -1);
        }
        if (self) {
            self->setProperty("textFrameSelecting", false);
            // The Text tool swallows the click that closed the editor instead of placing a new frame.
            self->setProperty("textFrameEditEndedMs", QVariant::fromValue(QDateTime::currentMSecsSinceEpoch()));
            self->requestFrame();
            self->update();
        }
    };
    syncTextFrameEditor();
    editor->show();
    editor->setFocus();
    push();
}

std::shared_ptr<Canvas::ImageEntity> CanvasWidget::createTextFrame(const QString &text, const Canvas::Rect &bounds) {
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
    return entity;
}

std::optional<CanvasWidget::TextStyleBar> CanvasWidget::textStyleBar() const {
    const auto entity = hoveredImageEntity();
    if (!entity || !entity->isTextFrame())
        return std::nullopt;
    const auto b = entity->getBounds();
    const float w = float(width()), h = float(height());
    const auto topLeft = m_camera.worldToScreen(b.x, b.y, w, h);
    const auto bottomRight = m_camera.worldToScreen(b.right(), b.bottom(), w, h);
    if (bottomRight.x - topLeft.x < 240.f || bottomRight.y - topLeft.y < 110.f)
        return std::nullopt;
    TextStyleBar bar;
    const float barW = kStyleButtons * kButton + (kStyleButtons - 1) * kGap + kPad * 2.f, barH = kButton + kPad * 2.f;
    const float inset = 6.f * std::clamp(m_camera.getZoom(), 1.f, 5.f); // margin grows as the canvas zooms in
    const float x = std::clamp(bottomRight.x - inset - barW, topLeft.x + inset, std::max(topLeft.x + inset, w - 8.f - barW));
    const float y = std::clamp(bottomRight.y - inset - barH, topLeft.y + inset, std::max(8.f, h - 8.f - barH));
    bar.pill = {x, y, barW, barH};
    for (int i = 0; i < kStyleButtons; ++i)
        bar.buttons[i] = {x + kPad + i * (kButton + kGap), y + kPad, kButton, kButton};
    return bar;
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
    const float fit = std::min(1.f, (bottomRight.x - topLeft.x - 12.f) / pillWidth(count));
    const float barW = pillWidth(count) * fit, barH = (kButton + 2 * kPad) * fit;
    const float inset = std::min(6.f * std::clamp(m_camera.getZoom(), 1.f, 5.f),
                                 (bottomRight.x - topLeft.x - barW) / 2.f);
    const float x = std::clamp(bottomRight.x - inset - barW, topLeft.x + inset, std::max(topLeft.x + inset, w - 8.f - barW));
    const float y = std::clamp(topLeft.y + inset, 8.f, std::max(8.f, bottomRight.y - inset - barH));
    bar.pill = {x, y, barW, barH};
    for (int i = 0; i < count; ++i)
        bar.buttons[i] = {x + buttonLeft(i, count) * fit, y + kPad * fit, kButton * fit, kButton * fit};
    return bar;
}

int CanvasWidget::imageBarHit(QPointF pos) const {
    // Text frames carry a second pill with the font controls: 100 + index, or kButtons on its background.
    if (const auto style = textStyleBar()) {
        for (int i = 0; i < kStyleButtons; ++i)
            if (style->buttons[i].contains(float(pos.x()), float(pos.y())))
                return 100 + i;
        if (style->pill.contains(float(pos.x()), float(pos.y())))
            return kButtons;
    }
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
    const int button = hit >= 0 && hit < kButtons ? hit : hit >= 100 ? hit : -1;
    if (changed || button != m_imageBarButton) {
        StyledTooltip::hideTooltip();
        if (button >= 100) {
            if (const auto style = textStyleBar()) {
                const auto &r = style->buttons[button - 100];
                StyledTooltip::showTooltip(I18n::text(kStyleTitles[button - 100]),
                                           mapToGlobal(QPoint(qRound(r.x + r.width * .5f), qRound(r.y))),
                                           TooltipPlacement::Top);
            }
        } else if (button >= 0) {
            const auto bar = imageEntityBar();
            const auto &r = bar->buttons[button];
            static const char *const kTextTitles[4] = {"Close Text Frame", "Embed in Text node", "Embed in Note", "Copy Text"};
            const auto owner = hoveredImageEntity();
            const auto title = button == kEmbedInput && I18n::Controller::instance().language() == "RU"
                ? QString::fromUtf8("Вложить в ноду Image Input")
                : I18n::text(owner && owner->isTextFrame() ? kTextTitles[button] : kTitles[button]);
            StyledTooltip::showTooltip(title,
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
    if (hit >= kButtons && hit < 100)
        return true; // the bar background swallows the click
    const auto entity = hoveredImageEntity();
    if (!entity)
        return true;
    if (hit >= 100) { // font controls of a text frame
        if (!entity->isTextFrame())
            return true;
        auto style = entity->textStyle();
        switch (hit - 100) {
        case 0: style.fontSize = std::max(8, style.fontSize - 2); break;
        case 1: style.fontSize = std::min(96, style.fontSize + 2); break;
        case 2: style.bold = !style.bold; break;
        case 3: style.italic = !style.italic; break;
        case 4: case 5: case 6: style.align = hit - 104; break;
        case 7: {
            const auto color = pickPresetColor(this, QCursor::pos(), QColor(QString::fromStdString(style.color)));
            if (!color || !color->isValid())
                return true;
            style.color = color->name().toStdString();
            break;
        }
        default: break;
        }
        entity->setTextStyle(style);
        requestFrame();
        update();
        return true;
    }
    const auto path = QString::fromStdString(entity->getFilePath());
    const auto bounds = entity->getBounds();
    if (entity->isTextFrame() && hit > 3)
        return true;
    if (entity->isTextFrame() && hit != 0) {
        const auto text = QString::fromStdString(entity->getText());
        if (hit == 3) {
            QApplication::clipboard()->setText(text);
            emit statusMessageChanged("Text copied to clipboard");
        } else { // embed into a new Text or Note node in place of the frame
            const bool note = hit == 2;
            std::shared_ptr<Canvas::NodeEntity> node;
            if (note) {
                node = Canvas::NodeFactory::createNoteNode(m_scene.generateId(), bounds.x, bounds.y);
                auto state = Core::Text::NoteNodeState::fromNode(*node);
                const auto &style = entity->textStyle();
                state.text = text.toStdString();
                state.style.fontSize = style.fontSize;
                state.style.isBold = style.bold;
                state.style.isItalic = style.italic;
                state.style.textAlign = style.align == 1 ? "center" : style.align == 2 ? "right" : "left";
                state.style.color = style.color;
                state.saveToNode(*node);
            } else {
                node = Canvas::NodeFactory::createTextInputNode(m_scene.generateId(), bounds.x, bounds.y);
                node->setContentText(text.toStdString());
            }
            node->setSelected(true);
            auto batch = std::make_unique<Commands::CompositeCommand>(note ? "Embed text in Note" : "Embed text in Text node");
            batch->add(std::make_unique<Commands::DeleteEntitiesCommand>(
                &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{entity}));
            batch->add(std::make_unique<Commands::AddEntitiesCommand>(
                &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{node}));
            m_imageBarEntity = 0;
            m_imageBarButton = -1;
            m_scene.clearSelection();
            m_commandHistory.executeCommand(std::move(batch));
            emit statusMessageChanged(note ? "Text embedded in a Note node" : "Text embedded in a Text node");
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
    case 1:
    case kEmbedInput: {
        const bool input = hit == kEmbedInput;
        if (input && !QFileInfo(path).isFile()) {
            emit statusMessageChanged("Source image is missing");
            break;
        }
        auto node = input
            ? Canvas::NodeFactory::createImageInputNode(m_scene.generateId(), bounds.x, bounds.y, path.toStdString())
            : Canvas::NodeFactory::createImageViewerNode(m_scene.generateId(), bounds.x, bounds.y, path.toStdString());
        if (input) Canvas::ImageInputSources::setManual(*node, {path.toStdString()});
        node->setSelected(true);
        auto batch = std::make_unique<Commands::CompositeCommand>(
            input ? "Embed image in Image Input" : "Embed image in Image Viewer");
        batch->add(std::make_unique<Commands::DeleteEntitiesCommand>(
            &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{entity}));
        batch->add(std::make_unique<Commands::AddEntitiesCommand>(
            &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{node}));
        m_imageBarEntity = 0;
        m_imageBarButton = -1;
        m_scene.clearSelection();
        m_commandHistory.executeCommand(std::move(batch));
        emit statusMessageChanged(input ? "Image embedded in an Image Input node" : "Image embedded in an Image Viewer node");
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
                     std::to_string(accent.rgba()) + "_" +
                     std::to_string(Rendering::NodeAppearance::filledIcons);
    ensureTexture(textures, key, [&] {
        const QSizeF size(pillWidth(count), kButton + 2 * kPad);
        QImage image((size * dpr).toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::TextAntialiasing);
        p.scale(dpr, dpr);
        p.setPen(QPen(UI::Theme::color(51, 65, 85, 200), 1.0));
        p.setBrush(UI::Theme::color(15, 23, 42, 235));
        p.drawRoundedRect(QRectF(.5, .5, pillWidth(count) - 1, kButton + 2 * kPad - 1), 7, 7);
        for (int i = 0; i < count; ++i) {
            const QRectF box(buttonLeft(i, count), kPad, kButton, kButton);
            const bool active = hover == i;
            const bool textFrame = count == 4;
            const int glyph = textFrame ? kTextGlyph[i] : i;
            if (active) {
                p.setPen(Qt::NoPen);
                p.setBrush(glyph == 0 ? UI::Theme::color(239, 68, 68, 80) : UI::Theme::color(56, 189, 248, 70));
                p.drawRoundedRect(box, 5, 5);
            }
            const QColor ink = active ? (glyph == 0 ? UI::Theme::color(248, 113, 113) : UI::Theme::color(255, 255, 255))
                                      : UI::Theme::color(148, 163, 184);
            p.setPen(QPen(ink, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            const float cx = float(box.center().x()), cy = float(box.center().y());
            if (textFrame && (i == 1 || i == 2)) { // which node the text is embedded into: T (Text) or N (Note)
                QFont tag("Segoe UI");
                tag.setPixelSize(8);
                tag.setBold(true);
                p.setFont(tag);
                p.drawText(QRectF(box.right() - 10, box.bottom() - 11, 9, 10), Qt::AlignCenter, i == 1 ? "T" : "N");
                p.setPen(QPen(ink, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            }
            if (glyph == 0) {
                p.drawLine(QPointF(cx - 3.5, cy - 3.5), QPointF(cx + 3.5, cy + 3.5));
                p.drawLine(QPointF(cx + 3.5, cy - 3.5), QPointF(cx - 3.5, cy + 3.5));
            } else if (glyph == 1) { // embed: the node "detach" glyph with the arrow pointing inward
                p.drawLine(QPointF(cx - 4.0, cy - 1.0), QPointF(cx - 4.0, cy + 4.0));
                p.drawLine(QPointF(cx - 4.0, cy + 4.0), QPointF(cx + 1.0, cy + 4.0));
                p.drawLine(QPointF(cx + 4.0, cy - 4.0), QPointF(cx - 0.5, cy + 0.5));
                p.drawLine(QPointF(cx - 0.5, cy + 0.5), QPointF(cx - 0.5, cy - 3.5));
                p.drawLine(QPointF(cx - 0.5, cy + 0.5), QPointF(cx + 3.5, cy + 0.5));
            } else if (glyph == 2) { // copy
                Rendering::Nodes::drawHeaderIcon(p, cx, cy, Rendering::Nodes::kHeaderCopyIcon, ink);
            } else if (glyph == 3) { // download
                p.drawLine(QPointF(cx, cy - 5.5), QPointF(cx, cy + 2));
                p.drawLine(QPointF(cx - 3.2, cy - 1.2), QPointF(cx, cy + 2));
                p.drawLine(QPointF(cx + 3.2, cy - 1.2), QPointF(cx, cy + 2));
                p.drawLine(QPointF(cx - 5, cy + 3), QPointF(cx - 5, cy + 6));
                p.drawLine(QPointF(cx - 5, cy + 6), QPointF(cx + 5, cy + 6));
                p.drawLine(QPointF(cx + 5, cy + 6), QPointF(cx + 5, cy + 3));
            } else if (glyph == kEmbedInput) {
                Rendering::Nodes::drawEmbedInImageInputIcon(p, box.center());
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

    // Font controls pill of a text frame, bottom right.
    const auto style = textStyleBar();
    const auto owner = hoveredImageEntity();
    if (!style || !owner)
        return;
    const auto &ts = owner->textStyle();
    const auto styleKey = "node_tex_textbar_" + std::to_string(hover) + "_" + std::to_string(dpr) + "_" +
                          std::to_string(accent.rgba()) + "_" + std::to_string(ts.bold) + std::to_string(ts.italic) +
                          std::to_string(ts.align) + "_" + ts.color;
    ensureTexture(textures, styleKey, [&] {
        const auto r = style->pill;
        QImage image((QSizeF(r.width, r.height) * dpr).toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::TextAntialiasing);
        p.scale(dpr, dpr);
        p.setPen(QPen(UI::Theme::color(51, 65, 85, 200), 1.0));
        p.setBrush(UI::Theme::color(15, 23, 42, 235));
        p.drawRoundedRect(QRectF(.5, .5, r.width - 1, r.height - 1), 7, 7);
        for (int i = 0; i < kStyleButtons; ++i) {
            const QRectF box(kPad + i * (kButton + kGap), kPad, kButton, kButton);
            const bool hot = hover == 100 + i;
            const bool on = (i == 2 && ts.bold) || (i == 3 && ts.italic) || (i >= 4 && i <= 6 && ts.align == i - 4);
            if (on || hot) {
                p.setPen(Qt::NoPen);
                p.setBrush(on ? UI::Theme::color(0, 125, 165) : UI::Theme::color(56, 189, 248, 70));
                p.drawRoundedRect(box, 5, 5);
            }
            const QColor ink = on || hot ? UI::Theme::color(255, 255, 255) : UI::Theme::color(148, 163, 184);
            p.setPen(QPen(ink, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            const float cx = float(box.center().x()), cy = float(box.center().y());
            QFont font("Segoe UI");
            font.setPixelSize(11);
            font.setBold(true);
            if (i == 0 || i == 1) { // A- / A+
                p.setFont(font);
                p.drawText(box.adjusted(0, 0, 0, 0), Qt::AlignCenter, i == 0 ? "A-" : "A+");
            } else if (i == 2) {
                p.setFont(font);
                p.drawText(box, Qt::AlignCenter, "B");
            } else if (i == 3) {
                font.setBold(false);
                font.setItalic(true);
                p.setFont(font);
                p.drawText(box, Qt::AlignCenter, "I");
            } else if (i <= 6) { // alignment: four lines hugging the left, centre or right
                const float widths[4] = {10.f, 6.f, 10.f, 6.f};
                for (int line = 0; line < 4; ++line) {
                    const float w = widths[line], y = cy - 4.5f + float(line) * 3.f;
                    const float x = i == 4 ? cx - 5.f : i == 5 ? cx - w / 2 : cx + 5.f - w;
                    p.drawLine(QPointF(x, y), QPointF(x + w, y));
                }
            } else { // colour swatch
                p.setPen(QPen(UI::Theme::color(226, 232, 240), 1.2));
                p.setBrush(QColor(QString::fromStdString(ts.color)));
                p.drawEllipse(QPointF(cx, cy), 5.f, 5.f);
            }
        }
        return image;
    });
    frame.overlays.push_back({style->pill, styleKey, 1.f});
}

} // namespace UI
