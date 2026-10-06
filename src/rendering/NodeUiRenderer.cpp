#include "NodeUiRenderer.h"
#include "nodes/NodePainters.h"
#include "canvas/CanvasTextController.h"
#include <QPainter>
#include <QPainterPath>

namespace Rendering {

NodeUiRenderer::NodeUiRenderer() = default;

void NodeUiRenderer::invalidateNode(Canvas::EntityId id) {
    m_nodeVersions[id]++;
}

void NodeUiRenderer::clearCache() {
    m_nodeVersions.clear();m_renderHashes.clear();
}

static size_t computeContentHash(const Canvas::NodeEntity& node, const Canvas::CanvasTextController* textController) {
    std::string s = std::to_string(node.getVersion()) + ":" +
                    (node.isCollapsed() ? "C1" : "C0") + ":" +
                    (node.isPinned() ? "P1" : "P0") + ":" +
                    (node.isResizeGripHovered() ? "GH1" : "GH0") + ":" +
                    (node.isTextEditing() ? "E1" : "E0") + ":" +
                    (node.isAutoDownload() ? "AD1" : "AD0") + ":" +
                    (node.isBatchApiMode() ? "BM1" : "BM0") + ":" +
                    (node.isGenerating() ? "G1" : "G0") + ":" +
                    "HB" + std::to_string(node.getHoveredHeaderButton()) + ":" +
                    node.getTitle() + ":" + node.getSubtitle() + ":" + node.getContentText() + ":" +
                    node.getImagePathA() + ":" + node.getImagePathB() + ":" + node.getOutputImagePath() + ":" +
                    node.getAspectRatio() + ":" + node.getResolution() + ":" + node.getModel();
    if (textController && textController->getActiveNodeId() == node.getId()) {
        const auto* session = textController->getSession();
        if (session) {
            s += ":TXT:" + session->fieldKey + ":" +
                 std::to_string(session->cursorPosition) + ":" +
                 std::to_string(session->anchorPosition) + ":" +
                 (session->caretVisible ? "V1" : "V0") + ":" +
                 std::to_string(session->scrollY);
        }
    }
    for (const auto& [k, v] : node.getProperties()) {
        if(k.rfind("react_",0)!=0)s += ";" + k + "=" + v;
    }
    for (const auto& p : node.getInputPorts()) {
        s += ";" + p.id + ":" + p.name + ":" + (p.isConnected ? "1" : "0");
    }
    for (const auto& p : node.getOutputPorts()) {
        s += ";" + p.id + ":" + p.name + ":" + (p.isConnected ? "1" : "0");
    }
    return std::hash<std::string>{}(s);
}

ID3D11ShaderResourceView* NodeUiRenderer::getNodeTexture(
    const std::shared_ptr<Canvas::NodeEntity>& node,
    TextureManager* textureManager,
    bool isSelected,
    bool isHovered,
    const Canvas::CanvasTextController* textController
) {
    if (!node || !textureManager) return nullptr;

    size_t contentHash = computeContentHash(*node, textController);
    int w = static_cast<int>(std::max(32.0f, node->getBounds().width));
    int h = static_cast<int>(std::max(32.0f, node->getBounds().height));

    const std::string texKey="node_tex_"+std::to_string(node->getId());
    contentHash ^= std::hash<std::string>{}(std::to_string(w)+":"+std::to_string(h)+":"+std::to_string(isSelected)+":"+std::to_string(isHovered)+":"+std::to_string(m_nodeVersions[node->getId()]));
    auto* srv=textureManager->getTextureSRV(texKey);
    const auto cached=m_renderHashes.find(node->getId());
    if(srv && cached!=m_renderHashes.end() && cached->second==contentHash)return srv;

    // Render node card to QImage
    QImage img = renderNodeImage(*node, isSelected, isHovered, textController);
    if (img.isNull()) return textureManager->getPlaceholderSRV();

    auto* rendered=textureManager->createTextureRGBA(
        texKey,
        img.constBits(),
        img.width(),
        img.height(),
        false
    );
    if(rendered)m_renderHashes[node->getId()]=contentHash;
    return rendered;
}

QImage NodeUiRenderer::renderNodeImage(
    const Canvas::NodeEntity& node,
    bool isSelected,
    bool isHovered,
    const Canvas::CanvasTextController* textController
) {
    // 4.0x supersampling for high-DPI retina rendering with Direct3D GPU mipmaps - razor sharp at 300% zoom
    const float scale = 4.0f;
    int w = static_cast<int>(std::max(32.0f, node.getBounds().width) * scale);
    int h = static_cast<int>(std::max(32.0f, node.getBounds().height) * scale);

    QImage img(w, h, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.scale(scale, scale);

    float nw = node.getBounds().width;
    float nh = node.getBounds().height;
    float cornerRadius = (node.getKind() == Canvas::NodeKind::RerouteDot) ? 16.0f : 8.0f;

    QRectF nodeRect(2.0, 2.0, nw - 4.0, nh - 4.0);
    QPainterPath bodyPath;
    bodyPath.addRoundedRect(nodeRect, cornerRadius, cornerRadius);

    if (node.getKind() == Canvas::NodeKind::RerouteDot) {
        if (isSelected) {
            p.setPen(QPen(QColor(0, 210, 255, 240), 2.5));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(nodeRect);
        }
        p.setPen(QPen(isSelected ? QColor(0, 210, 255) : (isHovered ? QColor(70, 85, 110) : QColor(43, 53, 72)), 1.5));
        p.setBrush(QColor(21, 28, 40));
        p.drawEllipse(nodeRect);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 210, 255));
        p.drawEllipse(QPointF(nw * 0.5f, nh * 0.5f), 5.5, 5.5);
        return img;
    }

    // Clip all internal contents to bodyPath to guarantee zero corner burrs or pixel offsets
    p.save();
    p.setClipPath(bodyPath);

    // 1. Fill entire body background
    p.fillRect(QRectF(0, 0, nw, nh), QColor(21, 28, 40));

    const Nodes::NodePaintContext context(p, node, textController);
    Nodes::paintHeader(context);

    if (node.isCollapsed()) {
        p.restore();
        // Outer border
        if (isSelected) {
            p.setPen(QPen(QColor(0, 210, 255, 70), 3.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(bodyPath);
            p.setPen(QPen(QColor(0, 210, 255, 255), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPath(bodyPath);
        } else {
            p.setPen(QPen(isHovered ? QColor(70, 85, 110) : QColor(43, 53, 72), 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(bodyPath);
        }
        return img;
    }

    // Family painters inherit the existing painter state and clipping.
    switch (node.getKind()) {
        case Canvas::NodeKind::TextInput: Nodes::paintTextInput(context); break;
        case Canvas::NodeKind::ImageInput: Nodes::paintImageInput(context); break;
        case Canvas::NodeKind::ImageViewer: Nodes::paintImageViewer(context); break;
        case Canvas::NodeKind::ImageEditor: Nodes::paintImageEditor(context); break;
        case Canvas::NodeKind::ImageOutput: Nodes::paintImageOutput(context); break;
        case Canvas::NodeKind::ComfyWorkflow: Nodes::paintComfyWorkflow(context); break;
        case Canvas::NodeKind::GeminiChat: Nodes::paintGeminiChat(context); break;
        case Canvas::NodeKind::Note: Nodes::paintNote(context); break;
        case Canvas::NodeKind::PromptProcessor: Nodes::paintPromptProcessor(context); break;
        case Canvas::NodeKind::Translator: Nodes::paintTranslator(context); break;
        case Canvas::NodeKind::PromptSanitizer: Nodes::paintPromptSanitizer(context); break;
        case Canvas::NodeKind::PromptAnalyzer: Nodes::paintPromptAnalyzer(context); break;
        case Canvas::NodeKind::ImageAnalyzer: Nodes::paintImageAnalyzer(context); break;
        case Canvas::NodeKind::DataReader: Nodes::paintDataReader(context); break;
        case Canvas::NodeKind::RerouteDot: Nodes::paintRerouteDot(context); break;
        case Canvas::NodeKind::PromptSequenceEditor: Nodes::paintPromptSequenceEditor(context); break;
        case Canvas::NodeKind::ImageSequenceGenerator: Nodes::paintImageSequenceGenerator(context); break;
        case Canvas::NodeKind::VideoPromptProcessor: Nodes::paintVideoPromptProcessor(context); break;
        case Canvas::NodeKind::ThreeDGenerator: Nodes::paintThreeDGenerator(context); break;
        case Canvas::NodeKind::ThreeDViewer: Nodes::paintThreeDViewer(context); break;
        case Canvas::NodeKind::BatchPrepare: Nodes::paintBatchPrepare(context); break;
        default: Nodes::paintDefault(context); break;
    }

    // 5. Bottom-Right Resize Grip Indicator (matching React /// grip)
    if (!node.isCollapsed() && node.getKind() != Canvas::NodeKind::RerouteDot) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        bool isGripHovered = node.isResizeGripHovered();
        QColor gripColor = isGripHovered ? QColor(0, 210, 255) : QColor(75, 95, 125);
        p.setPen(QPen(gripColor, isGripHovered ? 2.0 : 1.6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(nw - 5.0f, nh - 13.0f), QPointF(nw - 13.0f, nh - 5.0f));
        p.drawLine(QPointF(nw - 5.0f, nh - 8.0f), QPointF(nw - 8.0f, nh - 5.0f));
        p.restore();
    }

    p.restore(); // Restore clip path

    // 6. Draw pristine outer border and selection glow around bodyPath
    if (isSelected) {
        p.setPen(QPen(QColor(0, 210, 255, 70), 3.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(bodyPath);
        p.setPen(QPen(QColor(0, 210, 255, 255), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(bodyPath);
    } else {
        p.setPen(QPen(isHovered ? QColor(70, 85, 110) : QColor(43, 53, 72), 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(bodyPath);
    }

    return img;
}

} // namespace Rendering
