#include "CanvasTextController.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include <QApplication>
#include <QClipboard>
#include <QTextBlock>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

namespace Canvas {

const std::string CanvasTextController::s_emptyString = "";

CanvasTextController::CanvasTextController(QObject *parent) : QObject(parent) {
    connect(&m_blinkTimer, &QTimer::timeout, this, &CanvasTextController::onBlinkTimeout);
}

CanvasTextController::~CanvasTextController() {
    m_blinkTimer.stop();
}

QString CanvasTextController::fieldText(const NodeEntity& node, const std::string& fieldKey) {
    if(fieldKey=="viewer_prompt"){
        // Text recognised from the picture replaces the generation metadata prompt.
        const auto recognised=node.getProperty("viewer_ocr_text","");
        if(!recognised.empty())return QString::fromStdString(recognised);
    }
    if(fieldKey=="viewer_prompt")return QJsonDocument::fromJson(QByteArray::fromStdString(node.getProperty("image_generation_metadata","{}"))).object()["prompt"].toString();
    QString initialText;
    if (node.getKind() == NodeKind::PromptProcessor) {
        if (fieldKey == "multiview_prompt")
            return QString::fromStdString(Core::Text::PromptProcessorNodeState::fromNode(node).multiviewPrompt);
        if (fieldKey == "multiview_output")
            return QString::fromStdString(Core::Text::PromptProcessorNodeState::fromNode(node).multiviewOutput);
        // A connected input shows the upstream text, read-only.
        if (fieldKey == "content" && node.getProperty("prompt_processor_text_connected", "0") == "1")
            return QString::fromStdString(node.getProperty("prompt_processor_upstream_text", ""));
    }
    if (node.getKind()==NodeKind::Note && fieldKey.starts_with("note_caption_")) {
        const auto state=Core::Text::NoteNodeState::fromNode(node);
        for(const auto& ref:state.references)if(fieldKey=="note_caption_"+ref.id)return QString::fromStdString(ref.caption);
        return {};
    } else if (fieldKey == "instructions") {
        if (node.getKind() == NodeKind::PromptProcessor) {
            auto state = Core::Text::PromptProcessorNodeState::fromNode(node);
            initialText = QString::fromStdString(state.prompt);
        } else if (node.getKind() == NodeKind::PromptSequenceEditor) {
            auto state = Core::Sequence::PromptSequenceEditorNodeState::fromNode(node);
            initialText = QString::fromStdString(state.instruction);
        } else {
            initialText = QString::fromStdString(node.getProperty("instructions", ""));
        }
    } else if (fieldKey == "chat_input") {
        auto state = Core::Chat::ChatNodeState::fromNode(node);
        initialText = QString::fromStdString(state.currentInput);
    } else if (fieldKey == "translated_text") {
        auto state = Core::Text::TranslatorNodeState::fromNode(node);
        initialText = QString::fromStdString(state.translatedText);
    } else if (fieldKey == "environment") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(node);
        initialText = QString::fromStdString(state.environment);
    } else if (fieldKey == "characters") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(node);
        initialText = QString::fromStdString(state.characters.empty() ? "" : state.characters[0]);
    } else if (fieldKey == "action") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(node);
        initialText = QString::fromStdString(state.action);
    } else if (fieldKey == "emotion") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(node);
        initialText = QString::fromStdString(state.emotion);
    } else if (fieldKey == "style") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(node);
        initialText = QString::fromStdString(state.style);
    } else if (fieldKey == "threed_prompt") {
        initialText=QString::fromStdString(node.getProperty("threed_prompt",node.getContentText()));
    } else if (fieldKey == "asset_name") {
        initialText = QString::fromStdString(node.getAssetName());
    } else if (fieldKey == "icon_name") {
        initialText = QString::fromStdString(node.getProperty("icon_name", ""));
    } else if (fieldKey == "content") {
        if (node.getKind() == NodeKind::PromptProcessor) {
            auto state = Core::Text::PromptProcessorNodeState::fromNode(node);
            initialText = QString::fromStdString(state.inputPrompt);
        } else if (node.getKind() == NodeKind::Translator) {
            auto state = Core::Text::TranslatorNodeState::fromNode(node);
            initialText = QString::fromStdString(state.inputText);
        } else if (node.getKind() == NodeKind::PromptSanitizer) {
            auto state = Core::Text::PromptSanitizerNodeState::fromNode(node);
            initialText = QString::fromStdString(state.sanitizedPrompt);
        } else if (node.getKind() == NodeKind::ImageAnalyzer) {
            auto state = Core::Text::ImageAnalyzerNodeState::fromNode(node);
            initialText = QString::fromStdString(state.description);
        } else if (node.getKind() == NodeKind::DataReader) {
            auto state = Core::Text::DataReaderNodeState::fromNode(node);
            initialText = QString::fromStdString(state.text);
        } else if (node.getKind() == NodeKind::Note) {
            auto state = Core::Text::NoteNodeState::fromNode(node);
            initialText = QString::fromStdString(state.text);
        } else if (node.getKind() == NodeKind::PromptSequenceEditor) {
            auto state = Core::Sequence::PromptSequenceEditorNodeState::fromNode(node);
            int idx = state.selectedFrameIndex;
            if (idx >= 0 && idx < static_cast<int>(state.sourcePrompts.size())) {
                initialText = QString::fromStdString(state.sourcePrompts[idx].prompt);
            }
        } else if (node.getKind() == NodeKind::ImageSequenceGenerator) {
            auto state = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(node);
            int idx = state.selectedFrameIndex;
            if (idx >= 0 && idx < static_cast<int>(state.frames.size())) {
                initialText = QString::fromStdString(state.frames[idx].prompt);
            }
        } else {
            initialText = QString::fromStdString(node.getContentText());
        }
    } else {
        initialText = QString::fromStdString(node.getContentText());
    }

    return initialText;
}

bool CanvasTextController::startEditing(CanvasScene &scene, EntityId nodeId, const std::string &fieldKey,
                                        const QPointF &clickPosInNode) {
    auto entity = scene.getEntity(nodeId);
    auto node = std::dynamic_pointer_cast<NodeEntity>(entity);
    if (!node || node->isCollapsed())
        return false;

    auto fieldOpt = NodeLayout::findTextField(*node, fieldKey);
    if (!fieldOpt)
        return false;

    if (m_session && (m_session->nodeId != nodeId || m_session->fieldKey != fieldKey)) {
        finishEditing(scene);
    }

    ActiveTextSession s;
    s.sceneLifetime = scene.lifetime();
    s.node = node;
    s.nodeId = nodeId;
    s.fieldKey = fieldKey;
    s.spec = *fieldOpt;

    const auto initialText=fieldText(*node,fieldKey);

    s.doc.setup(s.spec, initialText);
    s.scrollX=std::clamp(QString::fromStdString(node->getProperty("text_scroll_x_"+fieldKey,"0")).toFloat(),0.f,std::max(0.f,s.doc.documentWidth()-float(s.spec.innerRect().width())));
    s.scrollY=std::clamp(QString::fromStdString(node->getProperty("text_scroll_y_"+fieldKey,"0")).toFloat(),0.f,std::max(0.f,s.doc.documentHeight()-float(s.spec.innerRect().height())));

    if (clickPosInNode.x() >= 0 && clickPosInNode.y() >= 0) {
        QPointF innerPoint = clickPosInNode - s.spec.innerRect().topLeft() + QPointF(s.scrollX, s.scrollY);
        int pos = s.doc.hitTest(innerPoint);
        s.cursorPosition = pos;
        s.anchorPosition = pos;
        s.isSelecting = true;
    } else {
        int len = s.doc.toPlainText().length();
        s.cursorPosition = len;
        s.anchorPosition = len;
        s.isSelecting = false;
    }

    s.caretVisible = true;
    m_session = std::move(s);
    m_blinkTimer.start(500);

    node->setTextEditing(true);
    node->markDirty();

    emit editingStarted(nodeId, fieldKey);
    emit redrawNeeded();
    return true;
}

void CanvasTextController::finishEditing(CanvasScene &scene) {
    if (!m_session)
        return;

    EntityId nid = m_session->nodeId;
    std::string fkey = m_session->fieldKey;

    const auto editedNode = m_session->node.lock();
    flushToNode(scene);
    if (!m_session)
        return;

    auto entity = scene.getEntity(nid);
    auto node = std::dynamic_pointer_cast<NodeEntity>(entity);
    if (node && node == editedNode) {
        node->setTextEditing(false);
        node->markDirty();
    }

    m_blinkTimer.stop();
    m_session.reset();

    emit editingFinished(nid, fkey);
    emit redrawNeeded();
}

void CanvasTextController::cancelEditing() {
    if (!m_session)
        return;
    EntityId nid = m_session->nodeId;
    std::string fkey = m_session->fieldKey;
    if (auto node = m_session->node.lock())
        node->setTextEditing(false);
    m_blinkTimer.stop();
    m_session.reset();
    emit editingFinished(nid, fkey);
    emit redrawNeeded();
}

} // namespace Canvas
