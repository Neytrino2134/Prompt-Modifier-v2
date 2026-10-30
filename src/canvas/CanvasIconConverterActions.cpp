#include "services/DataReaderPayload.h"
#include "core/icon/IconConverterState.h"
#include "../app/IconConverterModal.h"
#include "CanvasWidgetSupport.h"

namespace UI {
void CanvasWidget::refreshIconConverters() {
    for (const auto &[id, entity] : m_scene.getAllEntities()) {
        const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        if (!node || node->getKind() != Canvas::NodeKind::IconConverter)
            continue;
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
    if (!Core::Icon::IconConverterState::hasAnyImage(*node)) {
        emit statusMessageChanged(tr("Icon Converter: add an image first"));
        openIconConverterModalForNode(node);
        return;
    }
    using State = Core::Icon::IconConverterState;
    QString suggested = State::lastPath(*node);
    if (suggested.isEmpty()) {
        const QString base = QFileInfo(State::sourcePath(*node)).completeBaseName();
        suggested = (base.isEmpty() ? QString("icon") : base) + ".ico";
    }
    const QString path = QFileDialog::getSaveFileName(this, tr("Save .ico"), suggested, "Icon (*.ico)");
    if (path.isEmpty())
        return;
    QString error;
    if (!State::exportIco(*node, path, &error)) {
        emit statusMessageChanged(tr("Icon Converter: ") + error);
        return;
    }
    State::setLastPath(*node, path);
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged(tr("Icon saved: ") + path);
}
}
