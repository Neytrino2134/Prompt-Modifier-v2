#include "ComfyWorkflowModalSupport.h"

namespace UI {

ComfyWorkflowModal::ComfyWorkflowModal(std::shared_ptr<Canvas::NodeEntity> node, QWidget *parent,
                                       const QString &owner)
    : QDialog(parent), m_node(std::move(node)) {
    setWindowTitle("ComfyUI Workflow Inspector & Runner");
    resize(1000, 720);
    setMinimumSize(780, 560);
    setStyleSheet(
        "QDialog, QWidget { background-color: #0f172a; color: #e2e8f0; font-family: 'Segoe UI', sans-serif; }"
        "QLineEdit, QPlainTextEdit { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; "
        "border-radius: 4px; padding: 6px; font-size: 12px; }"
        "QLineEdit:focus, QPlainTextEdit:focus { border: 1px solid #38bdf8; }"
        "QGroupBox { font-weight: bold; border: 1px solid #334155; border-radius: 6px; margin-top: 12px; "
        "padding-top: 14px; font-size: 12px; color: #38bdf8; }"
        "QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 10px; padding: 0 "
        "4px; }"
        "QPushButton { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: "
        "6px; padding: 6px 14px; font-weight: 600; font-size: 12px; }"
        "QPushButton:hover { background-color: #0284c7; border-color: #38bdf8; color: #ffffff; }"
        "QPushButton:pressed { background-color: #0369a1; }"
        "QPushButton#runBtn { background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #059669, "
        "stop:1 #10b981); color: #ffffff; border: none; font-weight: bold; font-size: 13px; padding: 8px "
        "18px; }"
        "QPushButton#runBtn:hover { background-color: #10b981; }"
        "QPushButton#runBtn:disabled { background-color: #334155; color: #64748b; }"
        "QPushButton#stopBtn { background-color: #dc2626; color: #ffffff; border: none; font-weight: bold; "
        "font-size: 13px; padding: 8px 18px; }"
        "QPushButton#stopBtn:hover { background-color: #ef4444; }"
        "QPushButton#stopBtn:disabled { background-color: #334155; color: #64748b; }"
        "QCheckBox { color: #cbd5e1; font-size: 12px; spacing: 8px; }"
        "QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid #475569; border-radius: 3px; "
        "background-color: #1e293b; }"
        "QCheckBox::indicator:checked { background-color: #0284c7; border-color: #38bdf8; }"
        "QLabel { color: #94a3b8; font-size: 12px; }"
        "QTabWidget::pane { border: 1px solid #334155; background-color: #1e293b; border-radius: 4px; }"
        "QTabBar::tab { background-color: #0f172a; color: #94a3b8; padding: 8px 16px; "
        "border-top-left-radius: 4px; border-top-right-radius: 4px; font-weight: 600; }"
        "QTabBar::tab:selected { background-color: #1e293b; color: #38bdf8; border-bottom: 2px solid "
        "#38bdf8; }");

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
