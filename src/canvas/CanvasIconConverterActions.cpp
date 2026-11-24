#include "services/DataReaderPayload.h"
#include "core/icon/IconConverterState.h"
#include "IconConverterLayout.h"
#include "../app/IconConverterModal.h"
#include "../app/IconPixelEditor.h"
#include "services/StoragePaths.h"
#include <QDateTime>
#include "CanvasWidgetSupport.h"
#include <QImageReader>

namespace UI {
namespace {
using State = Core::Icon::IconConverterState;
const QString ImageFilter = "Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tif *.tiff *.ico);;All files (*.*)";
}

void CanvasWidget::refreshIconConverters() {
    for (const auto &[id, entity] : m_scene.getAllEntities()) {
        const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        if (!node || node->getKind() != Canvas::NodeKind::IconConverter)
            continue;
        // Nodes created by earlier builds were smaller than the two-panel layout needs.
        const auto bounds = node->getBounds();
        if (bounds.width < Canvas::IconConverterLayout::MinWidth || bounds.height < Canvas::IconConverterLayout::MinHeight)
            m_scene.updateEntityBounds(id, Canvas::Rect{bounds.x, bounds.y,
                                                        std::max(bounds.width, Canvas::IconConverterLayout::MinWidth),
                                                        std::max(bounds.height, Canvas::IconConverterLayout::MinHeight)});
        QJsonArray paths;
        for (const auto &path : Services::DataReaderPayload::connected(m_scene, id).images)
            paths.append(QString::fromStdString(path));
        const std::string value = QJsonDocument(paths).toJson(QJsonDocument::Compact).toStdString();
        if (node->getProperty("icon_connected", "[]") == value)
            continue;
        node->setProperty("icon_connected", value);
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(id);
    }
}

void CanvasWidget::openIconConverterModalForNode(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node)
        return;
    refreshIconConverters();
    auto *dlg = new UI::IconConverterModal(node, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    connect(dlg, &QDialog::finished, this, [this, node]() {
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
    });
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void CanvasWidget::saveIconForNode(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;
    refreshIconConverters();
    if (!State::hasAnyImage(*node)) {
        emit statusMessageChanged(tr("Icon Converter: add an image first"));
        return;
    }
    // Saves straight into <storage folder>/Icons. The node reuses its own previous file;
    // other names get a numeric suffix instead of replacing an unrelated icon.
    using Storage = Services::StoragePaths::Category;
    const QString iconsDirectory = Services::StoragePaths::directory(Storage::Icons);
    QString path = State::lastPath(*node);
    // The file is named after the Name field (empty: the master or connected image).
    QString base = State::fileSafeName(State::name(*node));
    if (base.isEmpty())
        base = QFileInfo(State::sourcePath(*node)).completeBaseName();
    if (base.isEmpty() && !State::connected(*node).isEmpty())
        base = QFileInfo(State::connected(*node).first()).completeBaseName();
    if (base.isEmpty())
        base = "icon";
    // The node reuses its own previous file only while the name is unchanged; a new name makes a new file.
    const bool ownFile = !path.isEmpty() && !iconsDirectory.isEmpty() &&
                         QDir::cleanPath(QFileInfo(path).absolutePath()) == QDir::cleanPath(iconsDirectory) &&
                         QFileInfo(path).completeBaseName() == base;
    if (!ownFile)
        path = Services::StoragePaths::uniquePath(Storage::Icons, base + ".ico");
    QString error;
    if (path.isEmpty()) {
        emit statusMessageChanged(tr("Icon Converter: storage folder is not available"));
        return;
    }
    if (!State::exportIco(*node, path, &error)) {
        emit statusMessageChanged(tr("Icon Converter: ") + error);
        return;
    }
    State::setLastPath(*node, path);
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    Services::Notifications::fileSaved(path, "Иконка сохранена");
    emit statusMessageChanged(tr("Icon saved: ") + path);
}

void CanvasWidget::setIconSmoothStrengthFromX(const std::shared_ptr<Canvas::NodeEntity> &node, float localX) {
    const Canvas::IconConverterLayout layout(*node);
    const QRectF track(layout.smoothSlider.left() + 6, 0, layout.smoothSlider.width() - 12, 0);
    const double fraction = std::clamp((localX - track.left()) / track.width(), 0.0, 1.0);
    const int strength = 1 + int(std::lround(fraction * 99.0));
    if (strength == State::smoothingStrength(*node))
        return;
    State::setSmoothingStrength(*node, strength);
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}

// Checkable list of icon sizes; the menu stays open while sizes are toggled so several can be picked at once.
void CanvasWidget::showIconSmoothMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const Canvas::IconConverterLayout &layout) {
    const auto sizes = Canvas::IconConverterLayout::displaySizes();
    const QPointF anchorLocal(layout.smoothMenu.left(), layout.smoothMenu.top());
    const auto screen = m_camera.worldToScreen(node->getBounds().x + float(anchorLocal.x()), node->getBounds().y + float(anchorLocal.y()),
                                               float(width()), float(height()));
    const QPoint anchor = mapToGlobal(QPoint(qRound(screen.x), qRound(screen.y)));
    const auto document = m_documentId;
    for (;;) {
        QList<int> selected = State::smoothSizes(*node);
        GlassMenu menu(this);
        menu.setTitle(tr("Smooth sizes"));
        for (int size : sizes) {
            auto *action = menu.addAction(QString("%1 px").arg(size));
            action->setCheckable(true);
            action->setChecked(selected.contains(size));
            action->setData(size);
        }
        menu.addSeparator();
        auto *all = menu.addAction(tr("All sizes"));
        all->setData(-1);
        auto *none = menu.addAction(tr("None"));
        none->setData(-2);
        applyGlassSurface(&menu, 10);
        const QSize hint = menu.sizeHint();
        auto *chosen = menu.exec(anchor - QPoint(0, hint.height() + 4));
        if (!chosen || document != m_documentId || m_scene.getEntity(node->getId()) != node)
            return;
        const int value = chosen->data().toInt();
        if (value == -1) selected = QList<int>(Core::Icon::Sizes.begin(), Core::Icon::Sizes.end());
        else if (value == -2) selected.clear();
        else if (selected.contains(value)) selected.removeAll(value);
        else selected << value;
        State::setSmoothSizes(*node, selected);
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
    }
}

bool CanvasWidget::handleIconConverterMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX, float localY, QMouseEvent *event) {
    refreshIconConverters();
    const Canvas::IconConverterLayout layout(*node);
    const auto sizes = Canvas::IconConverterLayout::displaySizes();
    bool changed = true;
    if (layout.plusButton.contains(localX, localY) || layout.minusButton.contains(localX, localY)) {
        const int direction = layout.plusButton.contains(localX, localY) ? 1 : -1;
        node->setProperty("icon_thumb", std::to_string(Canvas::IconConverterLayout::steppedThumb(
                                            int(layout.cellSize), direction)));
    } else if (layout.convertButton.contains(localX, localY)) {
        QString error;
        if (!State::convertFrom256(*node, &error)) {
            emit statusMessageChanged(tr("Icon Converter: ") + error);
            return true;
        }
        emit statusMessageChanged(tr("All smaller sizes are now generated from the 256 px image"));
    } else if (layout.loadIco.contains(localX, localY)) {
        const QString file = QFileDialog::getOpenFileName(this, tr("Load ICO"), {}, "Icon (*.ico)");
        if (!file.isEmpty())
            loadIcoIntoNode(node, file);
        return true;
    } else if (layout.reset.contains(localX, localY)) {
        State::clearAll(*node);
        State::setLastPath(*node, {});
    } else if (layout.saveIco.contains(localX, localY)) {
        saveIconForNode(node);
        return true;
    } else if (layout.savePng.contains(localX, localY)) {
        if (!State::hasAnyImage(*node)) {
            emit statusMessageChanged(tr("Icon Converter: add an image first"));
            return true;
        }
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Export PNGs"));
        if (dir.isEmpty())
            return true;
        QString error;
        emit statusMessageChanged(State::exportPngs(*node, dir, &error) ? tr("PNG set saved: ") + dir
                                                                         : tr("Icon Converter: ") + error);
        return true;
    } else if (layout.smoothSlider.contains(localX, localY)) {
        finishInNodeTextEdit();
        setProperty("iconSmoothDragNode", QVariant::fromValue(qulonglong(node->getId())));
        setIconSmoothStrengthFromX(node, localX);
        return true;
    } else if (layout.smoothMenu.contains(localX, localY)) {
        finishInNodeTextEdit();
        showIconSmoothMenu(node, layout);
        return true;
    } else if (layout.nameField.contains(localX, localY)) {
        startInNodeTextEdit(node, "icon_name", QPointF(localX, localY));
        return true;
    } else if (const int cell = layout.cellAt(localX, localY); cell >= 0) {
        const int size = sizes[cell];
        const auto resolvedImage = State::resolveCached(*node).value(size).image;
        if (!resolvedImage.isNull() && layout.copyRect(cell).contains(localX, localY)) {
            QApplication::clipboard()->setImage(resolvedImage);
            emit statusMessageChanged(tr("Icon Converter: %1 px image copied to clipboard").arg(size));
            return true;
        }
        if (!State::slotPath(*node, size).isEmpty() && layout.closeRect(cell).contains(localX, localY)) {
            State::setSlotPath(*node, size, {});
        } else {
            // The editor opens when the button is released (see mouseReleaseEvent); moving the mouse before that
            // drags the picture out of the frame as a PNG instead.
            finishInNodeTextEdit();
            setProperty("iconPressNode", QVariant::fromValue(qulonglong(node->getId())));
            setProperty("iconPressCell", cell);
            if (event && !resolvedImage.isNull()) {
                m_dragImageStartPos = event->pos();
                m_dragImageCandidateNodeId = node->getId();
            }
            return true;
        }
    } else
        changed = false;
    if (changed) {
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
    }
    return true;
}

bool CanvasWidget::loadIcoIntoNode(const std::shared_ptr<Canvas::NodeEntity> &node, const QString &path) {
    QString error;
    const QString directory = QDir(Services::StoragePaths::directory(Services::StoragePaths::Category::Images)).filePath("IconConverter");
    const int frames = State::loadIco(*node, path, directory, &error);
    if (frames <= 0) {
        emit statusMessageChanged(tr("Icon Converter: ") + error);
        return false;
    }
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    State::setName(*node, QFileInfo(path).completeBaseName());
    emit statusMessageChanged(tr("Icon loaded: ") + QFileInfo(path).fileName());
    return true;
}

void CanvasWidget::openIconPixelEditor(const std::shared_ptr<Canvas::NodeEntity> &node, int size) {
    // Modeless: the canvas and the main window stay usable while the editor is open.
    const QString name = QString("iconPixelEditor_%1_%2").arg(node->getId()).arg(size);
    if (auto *open = findChild<QDialog *>(name)) {
        open->show();
        open->raise();
        open->activateWindow();
        return;
    }
    auto *editor = new IconPixelEditor(size, State::resolveCached(*node).value(size).image, this);
    editor->setConversion(State::conversionSource(*node, size), State::reduceOptions(*node, size));
    editor->setObjectName(name);
    editor->setAttribute(Qt::WA_DeleteOnClose);
    editor->setWindowModality(Qt::NonModal);
    connect(editor, &QDialog::accepted, this, [this, node, size, editor]() {
        const QString directory = QDir(Services::StoragePaths::directory(Services::StoragePaths::Category::Images)).filePath("IconConverter");
        QDir().mkpath(directory);
        const QString file = QDir(directory).filePath(QString("icon_%1_%2.png").arg(size).arg(QDateTime::currentMSecsSinceEpoch()));
        if (!editor->result().save(file, "PNG")) {
            emit statusMessageChanged(tr("Icon Converter: cannot save to ") + directory);
            return;
        }
        State::setSlotPath(*node, size, file);
        if (editor->hasConversion()) State::setReduceOptions(*node, size, editor->options());
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
    });
    editor->show();
    editor->raise();
    editor->activateWindow();
}

void CanvasWidget::dropIconConverterFiles(const std::shared_ptr<Canvas::NodeEntity> &node, const QStringList &files, QPointF local, bool nameFromFile) {
    const Canvas::IconConverterLayout layout(*node);
    const auto sizes = Canvas::IconConverterLayout::displaySizes();
    const int cell = layout.cellAt(float(local.x()), float(local.y()));
    QStringList images = files;
    for (const QString &file : files)
        if (file.endsWith(".ico", Qt::CaseInsensitive) && loadIcoIntoNode(node, file)) {
            images.removeAll(file);  // an .ico fills every frame by itself
            break;
        }
    // A dropped picture names the icon after its file (the Name field can be edited afterwards).
    if (nameFromFile && !images.isEmpty() && !QFileInfo(images.first()).completeBaseName().isEmpty())
        State::setName(*node, QFileInfo(images.first()).completeBaseName());
    QString master;
    for (int i = 0; i < images.size(); ++i) {
        if (i == 0 && cell >= 0) {
            State::setSlotPath(*node, sizes[cell], images[i]);  // dropped on a size: that size gets the picture
            continue;
        }
        const QSize size = QImageReader(images[i]).size();
        if (size.width() == size.height() && Core::Icon::Sizes.contains(size.width()))
            State::setSlotPath(*node, size.width(), images[i]);  // exact-size file goes to its own size
        else if (master.isEmpty())
            master = images[i];
    }
    if (!master.isEmpty())
        State::setSourcePath(*node, master);
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}
}
