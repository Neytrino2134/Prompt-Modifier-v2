#include "NodeUiRenderer.h"
#include <QPainter>
#include <QPainterPath>
#include <QFont>
#include <QColor>
#include <QFile>
#include <sstream>

namespace Rendering {

NodeUiRenderer::NodeUiRenderer() = default;

void NodeUiRenderer::invalidateNode(Canvas::EntityId id) {
    m_nodeVersions[id]++;
}

void NodeUiRenderer::clearCache() {
    m_nodeVersions.clear();
}

static size_t computeContentHash(const Canvas::NodeEntity& node) {
    std::string s = std::to_string(node.getVersion()) + ":" +
                    node.getTitle() + ":" + node.getSubtitle() + ":" + node.getContentText() + ":" +
                    node.getImagePathA() + ":" + node.getImagePathB() + ":" +
                    node.getAspectRatio() + ":" + node.getResolution() + ":" + node.getModel();
    for (const auto& [k, v] : node.getProperties()) {
        s += ";" + k + "=" + v;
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
    bool isHovered
) {
    if (!node || !textureManager) return nullptr;

    size_t contentHash = computeContentHash(*node);
    int w = static_cast<int>(std::max(32.0f, node->getBounds().width));
    int h = static_cast<int>(std::max(32.0f, node->getBounds().height));

    std::string texKey = "node_tex_" + std::to_string(node->getId()) + "_" +
                         std::to_string(w) + "x" + std::to_string(h) + "_" +
                         (isSelected ? "1" : "0") + "_" + (isHovered ? "1" : "0") + "_" +
                         std::to_string(contentHash);

    ID3D11ShaderResourceView* srv = textureManager->getTextureSRV(texKey);
    if (srv) {
        return srv;
    }

    // Render node card to QImage
    QImage img = renderNodeImage(*node, isSelected, isHovered);
    if (img.isNull()) return textureManager->getPlaceholderSRV();

    return textureManager->createTextureRGBA(
        texKey,
        img.constBits(),
        img.width(),
        img.height(),
        false
    );
}

QImage NodeUiRenderer::renderNodeImage(const Canvas::NodeEntity& node, bool isSelected, bool isHovered) {
    // 2x supersampling for ultra-crisp text and retina rendering
    const float scale = 2.0f;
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

    // 1. Draw outer glowing outline if selected
    if (isSelected) {
        QPainterPath selPath;
        selPath.addRoundedRect(QRectF(1, 1, nw - 2, nh - 2), cornerRadius, cornerRadius);
        p.setPen(QPen(QColor(0, 180, 255, 230), 2.5));
        p.setBrush(Qt::NoBrush);
        p.drawPath(selPath);
    }

    // 2. Node Body Background
    QPainterPath bodyPath;
    bodyPath.addRoundedRect(QRectF(2, 2, nw - 4, nh - 4), cornerRadius, cornerRadius);
    p.setPen(QPen(isSelected ? QColor(0, 150, 255, 200) : (isHovered ? QColor(70, 80, 100) : QColor(45, 52, 65)), 1.5));
    p.setBrush(QColor(22, 25, 32, 245));
    p.drawPath(bodyPath);

    if (node.getKind() == Canvas::NodeKind::RerouteDot) {
        // Simple circular reroute pin
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(80, 180, 255));
        p.drawEllipse(QPointF(nw * 0.5f, nh * 0.5f), 5.0, 5.0);
        return img;
    }

    // 3. Header Banner
    float hdrH = node.getHeaderHeight();
    QPainterPath hdrPath;
    hdrPath.moveTo(2, 2 + cornerRadius);
    hdrPath.arcTo(QRectF(2, 2, cornerRadius * 2, cornerRadius * 2), 180, -90);
    hdrPath.lineTo(nw - 2 - cornerRadius, 2);
    hdrPath.arcTo(QRectF(nw - 2 - cornerRadius * 2, 2, cornerRadius * 2, cornerRadius * 2), 90, -90);
    hdrPath.lineTo(nw - 2, 2 + hdrH);
    hdrPath.lineTo(2, 2 + hdrH);
    hdrPath.closeSubpath();

    DirectX::XMFLOAT4 hc = node.getHeaderColor();
    QColor headerBg = QColor::fromRgbF(hc.x, hc.y, hc.z, hc.w);
    p.setPen(Qt::NoPen);
    p.setBrush(headerBg);
    p.drawPath(hdrPath);

    // Subtle bottom border on header
    p.setPen(QPen(QColor(0, 0, 0, 80), 1.0));
    p.drawLine(QPointF(2, 2 + hdrH), QPointF(nw - 2, 2 + hdrH));

    // Header Title Icon & Text
    QFont titleFont("Segoe UI", 9, QFont::Bold);
    p.setFont(titleFont);
    p.setPen(QColor(255, 255, 255));
    p.drawText(QRectF(12, 2, nw - 24, hdrH), Qt::AlignVCenter | Qt::AlignLeft, QString::fromStdString(node.getTitle()));

    // Kind Badge in Header
    QString kindBadge = QString::fromStdString(node.getSubtitle());
    QFont badgeFont("Segoe UI", 7, QFont::DemiBold);
    p.setFont(badgeFont);
    QFontMetrics fm(badgeFont);
    int badgeW = fm.horizontalAdvance(kindBadge) + 12;
    int badgeH = 16;
    QRectF badgeRect(nw - 10 - badgeW, 2 + (hdrH - badgeH) * 0.5f, badgeW, badgeH);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 100));
    p.drawRoundedRect(badgeRect, 8.0, 8.0);
    p.setPen(QColor(220, 230, 245));
    p.drawText(badgeRect, Qt::AlignCenter, kindBadge);

    // 4. Content Area Layout
    float contentY = 2 + hdrH + 10.0f;
    float contentW = nw - 24.0f;
    float contentH = nh - hdrH - 24.0f;

    switch (node.getKind()) {
        case Canvas::NodeKind::TextInput: {
            // Text Area Container
            QRectF textContainer(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(36, 42, 54), 1.0));
            p.setBrush(QColor(14, 16, 22));
            p.drawRoundedRect(textContainer, 5.0, 5.0);

            // Text Content
            QFont textFont("Segoe UI", 8);
            p.setFont(textFont);
            p.setPen(QColor(185, 195, 210));
            QString txt = QString::fromStdString(node.getContentText());
            if (txt.isEmpty()) txt = "Enter prompt text here...";
            p.drawText(textContainer.adjusted(8, 6, -8, -6), Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, txt);
            break;
        }

        case Canvas::NodeKind::ImageInput: {
            // Drop Zone Area
            QRectF dropZone(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(50, 58, 75), 1.0, Qt::DashLine));
            p.setBrush(QColor(16, 18, 24));
            p.drawRoundedRect(dropZone, 5.0, 5.0);

            if (!node.getImagePathA().empty() && QFile::exists(QString::fromStdString(node.getImagePathA()))) {
                QImage imgFile(QString::fromStdString(node.getImagePathA()));
                if (!imgFile.isNull()) {
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(dropZone.adjusted(2, 2, -2, -2), 4.0, 4.0);
                    p.setClipPath(clip);
                    QImage scaled = imgFile.scaled(dropZone.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF tr(
                        dropZone.x() + (dropZone.width() - scaled.width()) * 0.5f,
                        dropZone.y() + (dropZone.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(tr, scaled);
                    p.restore();
                }
            } else {
                QFont tipFont("Segoe UI", 8);
                p.setFont(tipFont);
                p.setPen(QColor(130, 140, 160));
                p.drawText(dropZone, Qt::AlignCenter, "🖼️ Drop image or click to browse");
            }
            break;
        }

        case Canvas::NodeKind::PromptProcessor: {
            // Modifier / Processor Blocks
            QRectF blockRect(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(36, 42, 54), 1.0));
            p.setBrush(QColor(14, 16, 22));
            p.drawRoundedRect(blockRect, 5.0, 5.0);

            QFont pFont("Segoe UI", 8);
            p.setFont(pFont);
            p.setPen(QColor(230, 180, 60));
            p.drawText(QRectF(20, contentY + 10, contentW - 16, 20), "⚡ Combines Base + Modifiers");

            p.setPen(QColor(140, 150, 170));
            p.drawText(QRectF(20, contentY + 34, contentW - 16, contentH - 44), Qt::TextWordWrap, "Outputs structured prompt for Image Output generator.");
            break;
        }

        case Canvas::NodeKind::ImageOutput: {
            // Generation Output Area
            QRectF outRect(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(36, 42, 54), 1.0));
            p.setBrush(QColor(12, 14, 18));
            p.drawRoundedRect(outRect, 5.0, 5.0);

            std::string dispImg = !node.getOutputImagePath().empty() ? node.getOutputImagePath() : node.getImagePathA();
            if (!dispImg.empty() && QFile::exists(QString::fromStdString(dispImg))) {
                QImage preview(QString::fromStdString(dispImg));
                if (!preview.isNull()) {
                    QRectF imgBox(20, contentY + 10, contentW - 16, contentH - 52);
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(imgBox, 4.0, 4.0);
                    p.setClipPath(clip);
                    QImage scaled = preview.scaled(imgBox.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF tr(
                        imgBox.x() + (imgBox.width() - scaled.width()) * 0.5f,
                        imgBox.y() + (imgBox.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(tr, scaled);
                    p.restore();

                    QRectF btnRect(20, contentY + contentH - 36, contentW - 16, 28);
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(24, 140, 75));
                    p.drawRoundedRect(btnRect, 4.0, 4.0);
                    QFont btnFont("Segoe UI", 8, QFont::Bold);
                    p.setFont(btnFont);
                    p.setPen(Qt::white);
                    p.drawText(btnRect, Qt::AlignCenter, "✨ REGENERATE IMAGE");
                    break;
                }
            }

            // Big Generate Button Area
            QRectF btnRect(24, contentY + 20, contentW - 24, 38);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(24, 140, 75));
            p.drawRoundedRect(btnRect, 6.0, 6.0);

            QFont btnFont("Segoe UI", 9, QFont::Bold);
            p.setFont(btnFont);
            p.setPen(Qt::white);
            p.drawText(btnRect, Qt::AlignCenter, "✨ GENERATE IMAGE");

            QFont resFont("Segoe UI", 7);
            p.setFont(resFont);
            p.setPen(QColor(130, 145, 165));
            p.drawText(QRectF(24, contentY + 70, contentW - 24, 20), Qt::AlignCenter, "Resolution: 1024x1024 | Imagen 3");
            break;
        }

        case Canvas::NodeKind::ImageEditor: {
            // AI Image Editor Dual-Slot & Pipeline Container
            QRectF mainContainer(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(42, 48, 62), 1.0));
            p.setBrush(QColor(14, 16, 22));
            p.drawRoundedRect(mainContainer, 6.0, 6.0);

            // Dual Slots Header (Slot A & Slot B)
            float slotW = (contentW - 32.0f) * 0.5f;
            float slotH = 90.0f;
            QRectF slotARect(20, contentY + 12, slotW, slotH);
            QRectF slotBRect(20 + slotW + 12, contentY + 12, slotW, slotH);

            // Slot A: Source Image
            p.setPen(QPen(QColor(60, 70, 90), 1.0, Qt::DashLine));
            p.setBrush(QColor(18, 22, 30));
            p.drawRoundedRect(slotARect, 4.0, 4.0);

            if (!node.getImagePathA().empty() && QFile::exists(QString::fromStdString(node.getImagePathA()))) {
                QImage imgA(QString::fromStdString(node.getImagePathA()));
                if (!imgA.isNull()) {
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(slotARect.adjusted(2, 2, -2, -2), 3.0, 3.0);
                    p.setClipPath(clip);
                    QImage scaled = imgA.scaled(slotARect.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF tr(
                        slotARect.x() + (slotARect.width() - scaled.width()) * 0.5f,
                        slotARect.y() + (slotARect.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(tr, scaled);
                    p.restore();
                }
            } else {
                QFont slotFont("Segoe UI", 7, QFont::DemiBold);
                p.setFont(slotFont);
                p.setPen(QColor(140, 180, 230));
                p.drawText(slotARect, Qt::AlignCenter, "🖼️ Slot A (Source)\nDrop or Click");
            }

            // Slot B: Blend / Style Image
            p.setPen(QPen(QColor(60, 70, 90), 1.0, Qt::DashLine));
            p.setBrush(QColor(18, 22, 30));
            p.drawRoundedRect(slotBRect, 4.0, 4.0);

            if (!node.getImagePathB().empty() && QFile::exists(QString::fromStdString(node.getImagePathB()))) {
                QImage imgB(QString::fromStdString(node.getImagePathB()));
                if (!imgB.isNull()) {
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(slotBRect.adjusted(2, 2, -2, -2), 3.0, 3.0);
                    p.setClipPath(clip);
                    QImage scaled = imgB.scaled(slotBRect.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF tr(
                        slotBRect.x() + (slotBRect.width() - scaled.width()) * 0.5f,
                        slotBRect.y() + (slotBRect.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(tr, scaled);
                    p.restore();
                }
            } else {
                QFont slotFont("Segoe UI", 7, QFont::DemiBold);
                p.setFont(slotFont);
                p.setPen(QColor(220, 140, 230));
                p.drawText(slotBRect, Qt::AlignCenter, "🎭 Slot B (Blend/Style)\nDrop or Click");
            }

            // Edit Prompt Box
            float promptY = contentY + slotH + 20.0f;
            float promptBoxW = contentW - 16.0f;
            QRectF promptRect(20, promptY, promptBoxW, 44);
            p.setPen(QPen(QColor(45, 52, 68), 1.0));
            p.setBrush(QColor(10, 12, 16));
            p.drawRoundedRect(promptRect, 4.0, 4.0);

            QFont pTitleFont("Segoe UI", 7, QFont::Bold);
            p.setFont(pTitleFont);
            p.setPen(QColor(255, 160, 60));
            p.drawText(QRectF(26, promptY + 4, promptBoxW - 12, 14), "Edit Instructions / Inpainting Prompt:");

            QFont pBodyFont("Segoe UI", 7);
            p.setFont(pBodyFont);
            p.setPen(QColor(180, 190, 205));
            QString pTxt = QString::fromStdString(node.getContentText());
            if (pTxt.isEmpty()) pTxt = "e.g. Change hair color, add cinematic neon lighting...";
            p.drawText(QRectF(26, promptY + 20, promptBoxW - 12, 20), Qt::TextSingleLine, pTxt);

            // Badges Bar: Aspect Ratio, Resolution, Outpainting
            float badgeY = promptY + 52.0f;
            auto drawPill = [&](float x, float w_pill, const QString& label, const QColor& bg, const QColor& fg) {
                QRectF pill(x, badgeY, w_pill, 18);
                p.setPen(Qt::NoPen);
                p.setBrush(bg);
                p.drawRoundedRect(pill, 4.0, 4.0);
                QFont pillFont("Segoe UI", 7, QFont::DemiBold);
                p.setFont(pillFont);
                p.setPen(fg);
                p.drawText(pill, Qt::AlignCenter, label);
            };

            drawPill(20, 48, "16:9", QColor(40, 50, 70), QColor(140, 200, 255));
            drawPill(74, 76, "1024x1024", QColor(50, 40, 70), QColor(220, 160, 255));
            drawPill(156, 88, "📐 Outpaint ON", QColor(30, 60, 45), QColor(100, 230, 150));

            // AI Action Button
            float btnY = badgeY + 26.0f;
            QRectF editBtn(20, btnY, contentW - 16, 36);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(210, 80, 40)); // Vibrant Coral Action Button
            p.drawRoundedRect(editBtn, 6.0, 6.0);

            QFont editBtnFont("Segoe UI", 9, QFont::Bold);
            p.setFont(editBtnFont);
            p.setPen(Qt::white);
            p.drawText(editBtn, Qt::AlignCenter, "⚡ AI EDIT / INPAINT IMAGE");
            break;
        }

        case Canvas::NodeKind::CharacterCard: {
            QRectF cardRect(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(40, 50, 70), 1.0));
            p.setBrush(QColor(16, 20, 28));
            p.drawRoundedRect(cardRect, 5.0, 5.0);

            // Avatar circle placeholder
            QRectF avatarRect(20, contentY + 10, 48, 48);
            p.setPen(QPen(QColor(56, 189, 248), 1.5));
            p.setBrush(QColor(12, 16, 24));
            p.drawEllipse(avatarRect);
            QFont avFont("Segoe UI", 16);
            p.setFont(avFont);
            p.setPen(Qt::white);
            p.drawText(avatarRect, Qt::AlignCenter, "👤");

            // Character Info
            QFont nameFont("Segoe UI", 9, QFont::Bold);
            p.setFont(nameFont);
            p.setPen(QColor(240, 245, 255));
            p.drawText(QRectF(78, contentY + 12, contentW - 74, 18), QString::fromStdString(node.getProperty("name", "Character")));

            QFont descFont("Segoe UI", 7);
            p.setFont(descFont);
            p.setPen(QColor(160, 175, 195));
            p.drawText(QRectF(78, contentY + 32, contentW - 74, 30), Qt::TextWordWrap, QString::fromStdString(node.getContentText()));

            // Trait Tags
            float tagY = contentY + 68.0f;
            auto drawTrait = [&](float x, const QString& label) {
                QFont tf("Segoe UI", 7);
                p.setFont(tf);
                QFontMetrics tfm(tf);
                int tw = tfm.horizontalAdvance(label) + 12;
                QRectF tr(x, tagY, tw, 18);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(30, 41, 59));
                p.drawRoundedRect(tr, 4.0, 4.0);
                p.setPen(QColor(56, 189, 248));
                p.drawText(tr, Qt::AlignCenter, label);
                return x + tw + 6;
            };
            float curX = 20.0f;
            curX = drawTrait(curX, "Hero");
            curX = drawTrait(curX, "Cyberpunk");
            curX = drawTrait(curX, "Neon Eyes");
            break;
        }

        case Canvas::NodeKind::ImageAnalyzer: {
            QRectF aRect(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(50, 40, 70), 1.0));
            p.setBrush(QColor(18, 14, 26));
            p.drawRoundedRect(aRect, 5.0, 5.0);

            QFont tf("Segoe UI", 8, QFont::Bold);
            p.setFont(tf);
            p.setPen(QColor(192, 132, 252));
            p.drawText(QRectF(20, contentY + 8, contentW - 16, 18), "🔍 Multimodal Vision Analyzer");

            QFont bf("Segoe UI", 7);
            p.setFont(bf);
            p.setPen(QColor(170, 160, 190));
            p.drawText(QRectF(20, contentY + 30, contentW - 16, contentH - 40), Qt::TextWordWrap, QString::fromStdString(node.getContentText()));
            break;
        }

        case Canvas::NodeKind::Translator: {
            QRectF tRect(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(30, 60, 50), 1.0));
            p.setBrush(QColor(12, 22, 18));
            p.drawRoundedRect(tRect, 5.0, 5.0);

            QFont tf("Segoe UI", 7, QFont::Bold);
            p.setFont(tf);
            p.setPen(QColor(52, 211, 153));
            p.drawText(QRectF(20, contentY + 8, contentW - 16, 16), "🌐 Auto Translation -> English Prompt");

            QFont bf("Segoe UI", 7);
            p.setFont(bf);
            p.setPen(QColor(150, 190, 170));
            p.drawText(QRectF(20, contentY + 28, contentW - 16, contentH - 36), Qt::TextWordWrap, QString::fromStdString(node.getContentText()));
            break;
        }

        case Canvas::NodeKind::GeminiChat: {
            QRectF cRect(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(40, 50, 80), 1.0));
            p.setBrush(QColor(14, 18, 28));
            p.drawRoundedRect(cRect, 5.0, 5.0);

            QFont tf("Segoe UI", 8, QFont::Bold);
            p.setFont(tf);
            p.setPen(QColor(96, 165, 250));
            p.drawText(QRectF(20, contentY + 8, contentW - 16, 18), "💬 Gemini 2.0 Assistant");

            QFont bf("Segoe UI", 7);
            p.setFont(bf);
            p.setPen(QColor(160, 180, 210));
            p.drawText(QRectF(20, contentY + 30, contentW - 16, contentH - 40), Qt::TextWordWrap, QString::fromStdString(node.getContentText()));
            break;
        }

        case Canvas::NodeKind::Note: {
            // Note Paper Area
            QRectF noteRect(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(80, 75, 40), 1.0));
            p.setBrush(QColor(35, 33, 20));
            p.drawRoundedRect(noteRect, 5.0, 5.0);

            QFont noteFont("Segoe UI", 8);
            p.setFont(noteFont);
            p.setPen(QColor(230, 220, 160));
            p.drawText(noteRect.adjusted(8, 6, -8, -6), Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, QString::fromStdString(node.getContentText()));
            break;
        }

        default: {
            QRectF defRect(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(36, 42, 54), 1.0));
            p.setBrush(QColor(14, 16, 22));
            p.drawRoundedRect(defRect, 5.0, 5.0);
            break;
        }
    }

    // 5. Port Sockets & Port Labels
    QFont portFont("Segoe UI", 7, QFont::DemiBold);
    p.setFont(portFont);

    // Input Ports
    for (const auto& port : node.getInputPorts()) {
        float px = port.localPos.x;
        float py = port.localPos.y;
        float r = port.radius;

        DirectX::XMFLOAT4 pc = port.getColor();
        QColor portColor = QColor::fromRgbF(pc.x, pc.y, pc.z, pc.w);

        // Socket circle pin
        p.setPen(QPen(port.isConnected ? Qt::white : QColor(25, 28, 36), 1.5));
        p.setBrush(portColor);
        p.drawEllipse(QPointF(px, py), r, r);

        // Inner glowing core
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(px, py), r * 0.4f, r * 0.4f);

        // Socket Label Text
        p.setPen(QColor(200, 210, 225));
        p.drawText(QPointF(px + r + 6.0f, py + 3.5f), QString::fromStdString(port.name));
    }

    // Output Ports
    for (const auto& port : node.getOutputPorts()) {
        float px = port.localPos.x;
        float py = port.localPos.y;
        float r = port.radius;

        DirectX::XMFLOAT4 pc = port.getColor();
        QColor portColor = QColor::fromRgbF(pc.x, pc.y, pc.z, pc.w);

        // Socket circle pin
        p.setPen(QPen(port.isConnected ? Qt::white : QColor(25, 28, 36), 1.5));
        p.setBrush(portColor);
        p.drawEllipse(QPointF(px, py), r, r);

        // Inner core
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(px, py), r * 0.4f, r * 0.4f);

        // Socket Label Text (right-aligned before socket)
        QString pName = QString::fromStdString(port.name);
        QFontMetrics pfm(portFont);
        int tw = pfm.horizontalAdvance(pName);
        p.setPen(QColor(200, 210, 225));
        p.drawText(QPointF(px - r - 6.0f - tw, py + 3.5f), pName);
    }

    return img;
}

} // namespace Rendering
