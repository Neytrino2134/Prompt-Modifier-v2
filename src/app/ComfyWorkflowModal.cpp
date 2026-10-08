#include "DialogChrome.h"
#include "ComfyWorkflowModalSupport.h"

namespace UI {

ComfyWorkflowModal::ComfyWorkflowModal(std::shared_ptr<Canvas::NodeEntity> node, QWidget *parent,
                                       const QString &owner)
    : QDialog(parent), m_node(std::move(node)) {
    setWindowTitle("ComfyUI Workflow Inspector & Runner");
    resize(1000, 720);
    setMinimumSize(780, 560);
    m_owner = owner;
    if (m_owner.isEmpty() && m_node) {
        auto identity = m_node->getProperty("comfy_origin_id", "");
        if (identity.empty()) {
            identity = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
            m_node->setProperty("comfy_origin_id", identity);
        }
        m_owner = "node:" + QString::fromStdString(identity);
    }
    setupUi();
    installDialogChrome(this,static_cast<QVBoxLayout*>(layout()));
    Design::applyDialog(this);
    if (m_node && m_node->getKind() != Canvas::NodeKind::ComfyWorkflow) {
        setWindowTitle("ComfyUI Provider Settings");
        m_runBtn->hide();
        m_stopBtn->hide();
        m_customPromptEdit->setReadOnly(true);
        m_customPromptEdit->setToolTip(
            "Edit the prompt in the node. Run generation from the node after applying settings.");
        for (auto *field : m_imagePaths) {
            field->setReadOnly(true);
            field->setToolTip("Inputs are owned by the node and its connected ports.");
        }
    }
    loadFromNode();
    connect(&Services::GenerationQueue::instance(), &Services::GenerationQueue::changed, this,
            &ComfyWorkflowModal::syncTaskState);
    syncTaskState();
}

} // namespace UI
