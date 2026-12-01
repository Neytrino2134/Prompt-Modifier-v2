#include "app/ThemePalette.h"
#include "app/Localization.h"
#include "debug/IdleCpuProfiler.h"
#include "services/MediaPlayback.h"
#include "NodeUiRenderer.h"
#include "NodeAppearance.h"
#include "NodeRenderFingerprint.h"
#include "nodes/NodePainters.h"
#include "nodes/NodePaintPrimitives.h"
#include "canvas/NodeLayout.h"
#include "services/PreviewImageCache.h"
#include "canvas/CanvasTextController.h"
#include <QPainter>
#include <QGuiApplication>
#include <QPainterPath>
#include <QFileInfo>
#include <QDateTime>
#include <QCryptographicHash>
#include <QImageReader>
#include "ToggleAnimationManager.h"
#include "services/PreviewImageCache.h"
#include "nodes/NodeButtonText.h"
#include <QScopeGuard>

namespace Rendering {

NodeUiRenderer::NodeUiRenderer() = default;

void NodeUiRenderer::setInteractiveResize(Canvas::EntityId id, float screenScale) {
    m_resizingNodeId = id;
    m_resizeScale = std::clamp(std::ceil(screenScale * 4.0f) / 4.0f, 0.75f, 2.0f);
}

float NodeUiRenderer::rasterScale(Canvas::EntityId id) const {
    if(id!=0&&id==m_resizingNodeId)return m_resizeScale;
    const auto found=m_viewerRasterScales.find(id);
    return found==m_viewerRasterScales.end()?4.f:found->second;
}

void NodeUiRenderer::refreshPreview(OriginalImageLayer& layer,TextureManager* textures) {
    if(layer.sourceKey.empty()||!m_requestPreview)return;
    const float pixels=std::max(float(layer.rect.width()),float(layer.rect.height()))*m_viewScale;
    int lod=128;while(lod<std::min(2048.f,pixels))lod*=2;
    const auto wanted=layer.sourceKey+"_lod_"+std::to_string(lod);
    if(textures->getTextureSRV(wanted))layer.textureKey=wanted;
    else {
        m_requestPreview(layer.sourcePath,wanted,lod,false);
        // Retain an already resident lower/higher LOD until the requested one arrives.
        if(layer.textureKey.empty()||!textures->getTextureSRV(layer.textureKey))layer.textureKey=wanted;
    }
}

const std::vector<OriginalImageLayer> &NodeUiRenderer::originalImageLayers(Canvas::EntityId id) const {
    static const std::vector<OriginalImageLayer> empty;
    const auto found = m_originalLayers.find(id);
    return found == m_originalLayers.end() ? empty : found->second;
}

void NodeUiRenderer::invalidateNode(Canvas::EntityId id) { m_nodeVersions[id]++; }

void NodeUiRenderer::markScrollRegionsDirty() {
    // A node whose previous request was never consumed is off-screen; stop animating it.
    for (auto it = m_scrollRects.begin(); it != m_scrollRects.end();) {
        if (m_scrollDirty.erase(it->first)) it = m_scrollRects.erase(it);
        else { m_scrollDirty.insert(it->first); ++it; }
    }
}

void NodeUiRenderer::clearCache() {
    m_nodeVersions.clear();
    m_renderHashes.clear();
    m_originalLayers.clear();
    m_originalStamps.clear();
    m_resizingNodeId = 0;
    m_viewerRasterScales.clear();
}

ID3D11ShaderResourceView *NodeUiRenderer::getNodeTexture(const std::shared_ptr<Canvas::NodeEntity> &node,
                                                         TextureManager *textureManager, bool isSelected,
                                                         bool isHovered,
                                                         const Canvas::CanvasTextController *textController) {
    PM_CPU_SCOPE("NodeUiRenderer::getNodeTexture");
    if (!node || !textureManager)
        return nullptr;

    // Selection and entity hover are GPU overlays; keep the expensive card immutable.
    (void)isSelected;
    (void)isHovered;
    const bool simple=Canvas::NodePresentation::simple();
    const bool asyncViewer=bool(m_requestPreview)&&(simple||node->getKind()==Canvas::NodeKind::ImageViewer||node->getKind()==Canvas::NodeKind::DataReader);
    const bool projectedCard=bool(m_requestPreview)&&(asyncViewer||node->getKind()==Canvas::NodeKind::ImageInput);
    if(simple) {
        // At <66% a 1x card already exceeds its displayed pixel size.
        m_viewerRasterScales[node->getId()]=1.f;
    } else if(node->getKind()==Canvas::NodeKind::ImageEditor&&ToggleAnimationManager::instance().isAnimating(node->getId())) {
        m_viewerRasterScales[node->getId()]=std::clamp(std::ceil(m_viewScale),1.f,4.f);
    } else if(node->getKind()==Canvas::NodeKind::ImageEditor||node->getKind()==Canvas::NodeKind::ImageOutput) {
        // Large control-heavy cards re-raster on every hover change; a fixed 4x raster made each
        // button highlight cost up to 16x the pixels needed. Match the on-screen scale instead.
        float scale=1.f;while(scale<std::min(4.f,m_viewScale))scale*=2;
        m_viewerRasterScales[node->getId()]=scale;
    } else if(node->getKind()==Canvas::NodeKind::MediaViewer||(node->getKind()==Canvas::NodeKind::DataReader&&node->getProperty("media_active","0")=="1")){m_viewerRasterScales[node->getId()]=std::clamp(std::ceil(m_viewScale),1.f,2.f);} else if(projectedCard) {
        float scale=.5f;while(scale<std::min(4.f,m_viewScale))scale*=2;
        m_viewerRasterScales[node->getId()]=scale;
    } else m_viewerRasterScales.erase(node->getId());
    size_t contentHash = computeContentHash(*node, textController);
    int w = static_cast<int>(std::max(32.0f, node->getBounds().width));
    int h = static_cast<int>(std::max(32.0f, node->getBounds().height));

    const std::string texKey = "node_tex_" + std::to_string(node->getId());
    const auto mix = [&](size_t value) {
        contentHash ^= value + size_t(0x9e3779b97f4a7c15ULL) + (contentHash << 6) + (contentHash >> 2);
    };
    mix(size_t(UI::Theme::revision));
    mix(size_t(UI::I18n::Controller::instance().revision()));
    mix(size_t(Canvas::NodePresentation::revision));
    if(node->getKind()==Canvas::NodeKind::Note||node->getKind()==Canvas::NodeKind::ImageEditor)mix(Services::PreviewImageCache::instance().asyncRevision(node->getId()));
    mix(size_t(qHash(QGuiApplication::font().key())));
    mix(Canvas::NodePresentation::simple());
    if(Canvas::NodePresentation::adaptiveFields)mix(std::hash<float>{}(Canvas::NodePresentation::fieldScale()));
    if(Canvas::NodePresentation::adaptiveTitles)mix(std::hash<float>{}(Canvas::NodePresentation::titleScale()));
    mix(std::hash<int>{}(w));
    mix(std::hash<int>{}(h));
    const auto version = m_nodeVersions.find(node->getId());
    mix(version == m_nodeVersions.end() ? 0 : version->second);
    mix(std::hash<float>{}(rasterScale(node->getId())));
    auto *srv = textureManager->getTextureSRV(texKey);
    const auto cached = m_renderHashes.find(node->getId());
    if (srv && cached != m_renderHashes.end() && cached->second == contentHash) {
        if (m_scrollDirty.erase(node->getId())) {
            if (const auto scroll = m_scrollRects.find(node->getId()); scroll != m_scrollRects.end()) {
                const float scale = node->getId() == m_resizingNodeId ? m_resizeScale : rasterScale(node->getId());
                const QRectF area = scroll->second;
                QRect region = QRectF(area.x() * scale, area.y() * scale, area.width() * scale, area.height() * scale)
                                   .toAlignedRect();
                // Image layers are separate GPU textures; the card keeps their area transparent.
                const Nodes::ImagePreviewSink keepLayers = [](const QImage &, const QString &, const QRectF &,
                                                              const QColor &) { return true; };
                const QImage part = renderNodeImage(*node, false, false, textController, &keepLayers, &region);
                if (!part.isNull())
                    textureManager->updateTextureRegion(texKey, uint32_t(region.x()), uint32_t(region.y()),
                                                        uint32_t(part.width()), uint32_t(part.height()),
                                                        part.constBits(), uint32_t(part.bytesPerLine()));
            }
        }
        if(asyncViewer) {
            for(auto& layer:m_originalLayers[node->getId()])refreshPreview(layer,textureManager);
            return srv;
        }
        const auto &images = originalImageLayers(node->getId());
        const bool resident = std::all_of(images.begin(), images.end(), [&](const auto &image) {
            return textureManager->getTextureSRV(image.textureKey) != nullptr;
        });
        if (resident)
            return srv;
    }
    // First paint/LOD chrome updates are spread across event-driven frames.
    // A missing photo texture does not invalidate or re-rasterize its cached card.
    const bool budgeted=asyncViewer || Canvas::NodePresentation::adaptiveFields || Canvas::NodePresentation::adaptiveTitles;
    if(budgeted&&m_rastersThisFrame>0&&m_rasterBudget.isValid()&&m_rasterBudget.elapsed()>=4) {
        m_deferred=true;return srv?srv:textureManager->getPlaceholderSRV();
    }

    auto &layers = m_originalLayers[node->getId()];
    layers.clear();
    Nodes::ImagePreviewSink sink = [&](const QImage &original, const QString &path, const QRectF &rect,
                                       const QColor &background) {
        const QFileInfo file(path);
        const bool oriented = node->getKind() == Canvas::NodeKind::ImageEditor;
        const auto canonical = file.canonicalFilePath();
        const auto identity = (canonical.isEmpty() ? file.absoluteFilePath() : canonical).toCaseFolded() +
                              (oriented ? "|oriented" : "|raw");
        // GPU textures belong to a file/orientation, never to an individual node/slot.
        // Keep a stable key so replacing the source replaces one texture, not a growing
        // sequence of file-version textures. The stamp detects changes on repaint.
        const std::string key = "asset_original_" +
            QCryptographicHash::hash(identity.toUtf8(), QCryptographicHash::Sha256).toHex().toStdString();
        const QString stamp = QString::number(file.size()) + ":" +
                              QString::number(file.lastModified().toMSecsSinceEpoch());
        if(asyncViewer) {
            OriginalImageLayer layer{key,rect,background,path.toStdString(),key+"_"+stamp.toStdString()};
            refreshPreview(layer,textureManager);layers.push_back(std::move(layer));return true;
        }
        auto *imageSrv = textureManager->getTextureSRV(key);
        if (!imageSrv || m_originalStamps[key] != stamp) {
            const QImage source = Services::PreviewImageCache::instance().getOriginal(
                path, oriented);
            const QImage rgba =
                (source.isNull() ? original : source).convertToFormat(QImage::Format_RGBA8888);
            imageSrv =
                textureManager->createTextureRGBA(key, rgba.constBits(), rgba.width(), rgba.height(), false);
            if (!imageSrv)
                return false;
            m_originalStamps[key] = stamp;
        }
        layers.push_back({key, rect, background});
        return true;
    };
    // Card and original photo are independent textures; zoom never re-decodes the file.
    ++m_rastersThisFrame;
    QImage img = renderNodeImage(*node, false, false, textController, &sink);
    if (img.isNull())
        return textureManager->getPlaceholderSRV();

    auto *rendered = textureManager->createTextureRGBA(texKey, img.constBits(), img.width(), img.height(),
                                                       false, node->getId() != m_resizingNodeId);
    if (rendered)
        m_renderHashes[node->getId()] = contentHash;
    return rendered;
}

QImage NodeUiRenderer::renderNodeImage(const Canvas::NodeEntity &node, bool isSelected, bool isHovered,
                                       const Canvas::CanvasTextController *textController,
                                       const Nodes::ImagePreviewSink *imagePreviewSink, QRect *pixelRegion) {
    PM_CPU_SCOPE("NodeUiRenderer::renderNodeImage");
    Debug::IdleCpu::count(pixelRegion ? "card_region_rasterizations" : "card_rasterizations");
    // 4.0x supersampling for high-DPI retina rendering with Direct3D GPU mipmaps - razor sharp at 300% zoom
    const float scale = node.getId()==m_resizingNodeId?m_resizeScale:(imagePreviewSink?rasterScale(node.getId()):4.f);
    int w = static_cast<int>(std::max(32.0f, node.getBounds().width) * scale);
    int h = static_cast<int>(std::max(32.0f, node.getBounds().height) * scale);
    const QRect target = pixelRegion ? pixelRegion->intersected(QRect(0, 0, w, h)) : QRect(0, 0, w, h);
    if (pixelRegion) *pixelRegion = target;
    if (target.isEmpty()) return {};

    QImage img(target.size(), QImage::Format_RGBA8888);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.translate(-target.topLeft());
    p.scale(scale, scale);
    // Record which hovered button text is scrolling, in node-local units, once painting ends.
    const QTransform toNode = p.transform().inverted();
    Nodes::buttonTextScrolling = false;
    Nodes::buttonTextScrollRect = QRectF();
    const auto scrollCapture = qScopeGuard([&] {
        if (Nodes::buttonTextScrolling)
            m_scrollRects[node.getId()] = toNode.mapRect(Nodes::buttonTextScrollRect).adjusted(-1, -1, 1, 1);
        else
            m_scrollRects.erase(node.getId());
        Nodes::buttonTextScrolling = false;
    });

    float nw = node.getBounds().width;
    float nh = node.getBounds().height;
    float cornerRadius =
        (node.getKind() == Canvas::NodeKind::RerouteDot) ? 16.0f : Canvas::NodeVisualGeometry::frameRadius;

    const auto inset = Canvas::NodeVisualGeometry::frameInset;
    QRectF nodeRect(inset, inset, nw - 2 * inset, nh - 2 * inset);
    QPainterPath bodyPath;
    bodyPath.addRoundedRect(nodeRect, cornerRadius, cornerRadius);

    if (node.getKind() == Canvas::NodeKind::RerouteDot) {
        if (isSelected) {
            p.setPen(QPen(UI::Theme::color(0, 210, 255, 240), 2.5));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(nodeRect, cornerRadius, cornerRadius);
        }
        p.setPen(QPen(
            isSelected ? UI::Theme::color(0, 210, 255) : (isHovered ? UI::Theme::color(70, 85, 110) : UI::Theme::color(43, 53, 72)), 1.5));
        p.setBrush(UI::Theme::color(21, 28, 40));
        p.drawRoundedRect(nodeRect, cornerRadius, cornerRadius);
        p.setPen(Qt::NoPen);
        p.setBrush(UI::Theme::color(0, 210, 255));
        p.drawRoundedRect(QRectF(nw * 0.5f - 18.0f, nh * 0.5f - 3.0f, 36.0f, 6.0f), 3.0f, 3.0f);
        return img;
    }

    // Clip all internal contents to bodyPath to guarantee zero corner burrs or pixel offsets
    p.save();
    p.setClipPath(bodyPath);

    // 1. Fill entire body background
    p.fillRect(QRectF(0, 0, nw, nh), UI::Theme::color(21, 28, 40));

    const Nodes::NodePaintContext context(p, node, textController, imagePreviewSink);
    Nodes::paintHeader(context);

    if (node.isCollapsed()) {
        Nodes::paintHiddenHeaderControl(context);
        p.restore();
        // Outer border
        if (isSelected) {
            p.setPen(QPen(UI::Theme::color(0, 210, 255, 70), 3.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            if (NodeAppearance::glowEnabled)
                p.drawPath(bodyPath);
            p.setPen(QPen(UI::Theme::color(0, 210, 255, 255), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPath(bodyPath);
        } else {
            p.setPen(QPen(isHovered ? UI::Theme::color(70, 85, 110) : UI::Theme::color(43, 53, 72), 1.3, Qt::SolidLine,
                          Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(bodyPath);
        }
        return img;
    }

    // Family painters inherit the existing painter state and clipping.
    if(Canvas::NodePresentation::simple()) {
        const auto fields=Canvas::NodeLayout::getTextFields(node);
        const auto path=QString::fromStdString(node.getOutputImagePath().empty()?node.getImagePathA():node.getOutputImagePath());
        const bool hasImage=!path.isEmpty() || node.getKind()==Canvas::NodeKind::ImageInput ||
            node.getKind()==Canvas::NodeKind::ImageOutput || node.getKind()==Canvas::NodeKind::ImageEditor ||
            node.getKind()==Canvas::NodeKind::ImageViewer;
        if(hasImage) {
            const qreal top=node.getHeaderHeight()+8;
            const qreal bottom=fields.empty()?nh-12:fields.front().bounds.top()-6;
            const QRectF area(10,top,nw-20,std::max(1.,bottom-top));
            p.fillRect(area,UI::Theme::color(15,21,32));
            if(imagePreviewSink && m_requestPreview && !path.isEmpty()) {
                // Read dimensions only. Pixels are decoded by the existing async LOD loader.
                const auto size=QImageReader(path).size();
                if(size.isValid()) {
                    const QSizeF fitted=QSizeF(size).scaled(area.size(),Qt::KeepAspectRatio);
                    const QRectF target(area.center()-QPointF(fitted.width()/2,fitted.height()/2),fitted);
                    if((*imagePreviewSink)(QImage(),path,target,UI::Theme::color(15,21,32))) {
                        p.save();p.setCompositionMode(QPainter::CompositionMode_Clear);p.fillRect(target,Qt::transparent);p.restore();
                    }
                }
            } else {
                const auto preview=Services::PreviewImageCache::instance().get(path,512);
                if(!preview.isNull())Nodes::drawOriginalImagePreview(context,preview,path,area);
            }
        }
        for(const auto& field:fields)Nodes::renderNodeTextField(p,node,field.fieldKey,textController);
    } else switch (node.getKind()) {
    case Canvas::NodeKind::TextInput:
        Nodes::paintTextInput(context);
        break;
    case Canvas::NodeKind::ImageInput:
        Nodes::paintImageInput(context);
        break;
    case Canvas::NodeKind::ImageViewer:
        Nodes::paintImageViewer(context);
        break;
    case Canvas::NodeKind::MediaViewer:
        Nodes::paintMediaViewer(context);
        break;
    case Canvas::NodeKind::ImageEditor:
        Nodes::paintImageEditor(context);
        break;
    case Canvas::NodeKind::ImageOutput:
        Nodes::paintImageOutput(context);
        break;
    case Canvas::NodeKind::ComfyWorkflow:
        Nodes::paintComfyWorkflow(context);
        break;
    case Canvas::NodeKind::GeminiChat:
        Nodes::paintGeminiChat(context);
        break;
    case Canvas::NodeKind::Note:
        Nodes::paintNote(context);
        break;
    case Canvas::NodeKind::PromptProcessor:
        Nodes::paintPromptProcessor(context);
        break;
    case Canvas::NodeKind::Translator:
        Nodes::paintTranslator(context);
        break;
    case Canvas::NodeKind::PromptSanitizer:
        Nodes::paintPromptSanitizer(context);
        break;
    case Canvas::NodeKind::PromptAnalyzer:
        Nodes::paintPromptAnalyzer(context);
        break;
    case Canvas::NodeKind::ImageAnalyzer:
        Nodes::paintImageAnalyzer(context);
        break;
    case Canvas::NodeKind::DataReader:
        Nodes::paintDataReader(context);
        break;
    case Canvas::NodeKind::RerouteDot:
        Nodes::paintRerouteDot(context);
        break;
    case Canvas::NodeKind::PromptSequenceEditor:
        Nodes::paintPromptSequenceEditor(context);
        break;
    case Canvas::NodeKind::ImageSequenceGenerator:
        Nodes::paintImageSequenceGenerator(context);
        break;
    case Canvas::NodeKind::VideoPromptProcessor:
        Nodes::paintVideoPromptProcessor(context);
        break;
    case Canvas::NodeKind::ThreeDGenerator:
        Nodes::paintThreeDGenerator(context);
        break;
    case Canvas::NodeKind::ThreeDViewer:
        Nodes::paintThreeDViewer(context);
        break;
    case Canvas::NodeKind::BatchPrepare:
        Nodes::paintBatchPrepare(context);
        break;
    case Canvas::NodeKind::IconConverter:
        Nodes::paintIconConverter(context);
        break;
    default:
        Nodes::paintDefault(context);
        break;
    }

    // 5. Bottom-Right Resize Grip Indicator (matching React /// grip)
    if (!node.isCollapsed() && node.getKind() != Canvas::NodeKind::RerouteDot) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        bool isGripHovered = node.isResizeGripHovered();
        QColor gripColor = isGripHovered ? UI::Theme::color(0, 210, 255) : UI::Theme::color(75, 95, 125);
        p.setPen(QPen(gripColor, isGripHovered ? 2.0 : 1.6, Qt::SolidLine, Qt::RoundCap));
        // Parallel corner arcs share the frame's centre. At zero radius the
        // cubic controls are collinear, preserving the straight diagonal grip.
        const float radius =
            std::clamp(cornerRadius, 0.0f, float(std::min(nodeRect.width(), nodeRect.height()) * .5));
        const float rounding = std::min(radius / 8.0f, 1.0f);
        const float curve = 1.0f / 3.0f + (0.55228475f - 1.0f / 3.0f) * rounding;
        auto stroke = [&](float padding, float length) {
            if (radius > 8) {
                const qreal arcRadius = radius - (padding - inset);
                const qreal halfAngle =
                    std::min<qreal>(45, length / (2 * arcRadius) * 180 / 3.141592653589793);
                const QPointF centre(nw - radius - inset, nh - radius - inset);
                const QRectF arc(centre.x() - arcRadius, centre.y() - arcRadius, 2 * arcRadius,
                                 2 * arcRadius);
                QPainterPath grip;
                grip.arcMoveTo(arc, -45 + halfAngle);
                grip.arcTo(arc, -45 + halfAngle, -2 * halfAngle);
                p.drawPath(grip);
                return;
            }
            const QPointF a(nw - padding, nh - padding - length);
            const QPointF b(nw - padding - length, nh - padding);
            QPainterPath grip(a);
            grip.cubicTo(a + QPointF(-length * (1.0f - rounding) / 3.0f, length * curve),
                         b + QPointF(length * curve, -length * (1.0f - rounding) / 3.0f), b);
            p.drawPath(grip);
        };
        stroke(5.0f, 8.0f);
        stroke(5.0f + 4.0f * rounding, 3.0f);
        p.restore();
    }

    Nodes::paintHiddenHeaderControl(context);
    p.restore(); // Restore clip path

    // 6. Draw pristine outer border and selection glow around bodyPath
    if (isSelected) {
        p.setPen(QPen(UI::Theme::color(0, 210, 255, 70), 3.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        if (NodeAppearance::glowEnabled)
            p.drawPath(bodyPath);
        p.setPen(QPen(UI::Theme::color(0, 210, 255, 255), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(bodyPath);
    } else {
        p.setPen(QPen(isHovered ? UI::Theme::color(70, 85, 110) : UI::Theme::color(43, 53, 72), 1.3, Qt::SolidLine, Qt::RoundCap,
                      Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(bodyPath);
    }

    return img;
}

} // namespace Rendering
