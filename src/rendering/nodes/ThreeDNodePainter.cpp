#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "services/PreviewImageCache.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "services/GlbModelLoader.h"
#include "services/TripoModels.h"
#include "services/TripoClient.h"
#include "services/ThreeDNodeRequest.h"
#include "app/VectorIcons.h"
#include <QDateTime>
#include "NodeButtonText.h"
#include "canvas/ThreeDGeneratorLayout.h"
#include <QFontMetricsF>
#include <QSvgRenderer>
#include <QPainterPath>
#include <QFile>
#include <QFileInfo>

namespace Rendering::Nodes {

void paintThreeDGenerator(const NodePaintContext &context) {
    using L = Canvas::ThreeDGeneratorLayout;
    using Icon = UI::IconType;
    auto &p = context.painter;
    const auto &node = context.node;
    const auto &tripo = Services::TripoClient::instance();
    auto &provider = Services::ThreeDNode::provider(node);
    const L layout(node, !provider.hasCredentials());
    const bool hy3d = layout.hy3d;
    const QString modelId = Services::ThreeDNode::model(node);
    const auto caps = provider.capabilities(modelId);
    const int hovered = node.getHoveredEditorControl();
    const bool busy = layout.busy;

    const QColor accent = UI::Theme::color(0, 126, 174), proAccent = UI::Theme::secondary().darker(130);
    const QColor ink = UI::Theme::color(222, 238, 255), label = UI::Theme::color(128, 203, 225);
    const QColor dimmed = UI::Theme::color(78, 94, 113), white = UI::Theme::color(255, 255, 255);
    const QColor rest = UI::Theme::color(24, 36, 52), over = UI::Theme::color(29, 77, 101);
    const QColor panelFill = UI::Theme::color(11, 19, 30), well = UI::Theme::color(18, 29, 43);
    const QColor danger = UI::Theme::color(239, 68, 68), warning = UI::Theme::color(245, 158, 11);

    const auto panel = [&](const QRectF &rect, const QColor &fill) {
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawRoundedRect(rect, 8.0, 8.0);
    };
    const auto face = [&](const QRectF &rect, int id, bool checked, bool enabled, const QColor &active) {
        p.setPen(Qt::NoPen);
        p.setBrush(checked ? active : (hovered == id && enabled) ? over : rest);
        p.drawRoundedRect(rect, 6.0, 6.0);
    };
    const auto glyph = [&](const QRectF &rect, Icon type, double size, const QColor &color) {
        auto svg = UI::VectorIcons::getSvgTemplate(type);
        svg.replace("COLOR", color.name());
        QSvgRenderer vector(svg.toUtf8());
        vector.render(&p, QRectF(rect.center() - QPointF(size / 2, size / 2), QSizeF(size, size)));
    };
    const auto textButton = [&](const QRectF &rect, const QString &text, int id, bool checked, bool enabled, const QColor &active) {
        face(rect, id, checked, enabled, active);
        p.setPen(!enabled ? dimmed : checked ? white : ink);
        p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
        drawButtonText(p, rect.adjusted(6, 0, -6, 0), text, hovered == id && enabled);
    };
    const auto iconButton = [&](const QRectF &rect, Icon type, int id, bool enabled = true, const QColor &tint = QColor()) {
        face(rect, id, false, enabled, accent);
        glyph(rect, type, 14, !enabled ? dimmed : tint.isValid() ? tint : UI::Theme::primary());
    };
    const auto panelTitle = [&](const QRectF &rect, const QString &text, double reservedRight) {
        p.setPen(label);
        p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
        p.drawText(QRectF(rect.x() + 10, rect.y(), rect.width() - 10 - reservedRight, L::kPanelHeader), Qt::AlignVCenter | Qt::AlignLeft,
                   QFontMetricsF(p.font()).elidedText(text, Qt::ElideRight, rect.width() - 10 - reservedRight));
    };
    const auto checkbox = [&](int i, const QString &text, bool checked, bool enabled) {
        const auto rect = layout.option(i);
        if (hovered == layout.optionControl(i) && enabled) {
            p.setPen(Qt::NoPen);
            p.setBrush(over);
            p.drawRoundedRect(rect, 6.0, 6.0);
        }
        const QRectF box(rect.left() + 8, rect.center().y() - 7, 14, 14);
        p.setPen(QPen(enabled ? UI::Theme::color(160, 196, 218) : dimmed, 1));
        p.setBrush(checked ? (enabled ? UI::Theme::primary() : dimmed) : UI::Theme::color(15, 23, 37));
        p.drawRoundedRect(box, 3, 3);
        if (checked) {
            p.setPen(QPen(UI::Theme::color(245, 252, 255), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            QPainterPath tick;
            tick.moveTo(box.left() + 3, box.top() + 7);
            tick.lineTo(box.left() + 6, box.top() + 10);
            tick.lineTo(box.right() - 3, box.top() + 4);
            p.drawPath(tick);
        }
        p.setPen(enabled ? ink : dimmed);
        p.setFont(makeNodeFont(8.0f, QFont::Normal));
        p.drawText(rect.adjusted(30, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft,
                   QFontMetricsF(p.font()).elidedText(text, Qt::ElideRight, rect.width() - 36));
    };
    const auto picture = [&](const QRectF &area, const std::string &path) {
        const QImage image = Services::PreviewImageCache::instance().get(QString::fromStdString(path), 512);
        if (image.isNull()) return false;
        panel(area, well);
        const auto size = image.size().scaled(area.adjusted(4, 4, -4, -4).size().toSize(), Qt::KeepAspectRatio);
        p.drawImage(QRectF(area.center() - QPointF(size.width() / 2., size.height() / 2.), QSizeF(size)), image);
        return true;
    };
    const auto emptyWell = [&](const QRectF &area, bool hover, bool strong, const QString &caption) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(hover ? UI::Theme::primary() : strong ? UI::Theme::color(2, 132, 199, 150) : UI::Theme::color(51, 65, 85),
                      hover ? 1.6 : 1.0, Qt::DashLine));
        p.drawRoundedRect(area, 6.0, 6.0);
        const bool small = area.height() < 90;
        glyph(QRectF(area.x(), area.center().y() - (small ? 20 : 26), area.width(), small ? 18 : 26), Icon::Image, small ? 16 : 22,
              UI::Theme::color(120, 146, 169));
        p.setPen(UI::Theme::color(139, 170, 190));
        p.setFont(makeNodeFont(7.5f, QFont::Normal));
        p.drawText(QRectF(area.x() + 8, area.center().y() + 2, area.width() - 16, 34), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, caption);
    };

    // Provider switch
    for (int i = 0; i < 2; ++i) {
        const int id = L::ProviderTripo + i;
        textButton(layout.provider(i), i ? QString("Tencent Hy3D") : QString("Tripo"), id, hy3d == (i == 1), !busy, proAccent);
    }

    // Mode tabs: Tripo has Multiview | Image, Hy3D has Text | Image.
    for (int i = 0; i < 2; ++i) {
        const auto rect = layout.tab(i);
        const int id = L::TabMultiview + i;
        const bool checked = i == 0 ? (layout.multiview || layout.textMode) : !(layout.multiview || layout.textMode);
        face(rect, id, checked, !busy, accent);
        const QColor color = checked ? white : busy ? dimmed : ink;
        glyph(QRectF(rect.left() + 8, rect.top(), 18, rect.height()), i ? Icon::Image : hy3d ? Icon::Cube3D : Icon::Grid2x2, 14, color);
        p.setPen(color);
        p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
        drawButtonText(p, rect.adjusted(30, 0, -8, 0),
                       i ? L::text("Image to 3D", "Изображение в 3D")
                         : hy3d ? L::text("Text to 3D", "Текст в 3D") : L::text("Multiview to 3D", "Мультивью в 3D"),
                       hovered == id && !busy);
    }

    if (layout.keyMissing) {
        const auto rect = layout.banner();
        auto fill = warning;
        fill.setAlpha(hovered == L::KeyBanner ? 60 : 38);
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawRoundedRect(rect, 6.0, 6.0);
        glyph(QRectF(rect.left() + 6, rect.top(), 20, rect.height()), Icon::SettingsGear, 14, warning);
        p.setPen(warning);
        p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
        drawButtonText(p, rect.adjusted(30, 0, -8, 0),
                       hy3d ? L::text("TokenHub API key is missing. Click to open API keys", "Нет ключа TokenHub. Нажмите, чтобы открыть ключи API")
                       : tripo.isEnabled() ? L::text("Tripo API key is missing. Click to open API keys", "Нет ключа Tripo API. Нажмите, чтобы открыть ключи API")
                                           : L::text("Tripo is turned off in Settings", "Tripo отключён в настройках"),
                       hovered == L::KeyBanner);
    }

    // Inputs / rendered preview
    const auto imagePanel = layout.imagePanel();
    panel(imagePanel, panelFill);
    if (node.getProperty("image_drop_hover", "0") == "1") {
        p.setPen(QPen(UI::Theme::primary(), 1.6));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(imagePanel.adjusted(1, 1, -1, -1), 8.0, 8.0);
    }
    textButton(layout.view(0), L::text("Inputs", "Входы"), L::ViewInputs, !layout.render, true, accent);
    textButton(layout.view(1), L::text("Render", "Рендер"), L::ViewRender, layout.render, true, accent);
    if (!layout.render && layout.textMode) {
        emptyWell(layout.imageArea(), false, false,
                  L::text("Text to 3D: describe the object in the prompt below. No image is sent.",
                          "Текст в 3D: опишите объект в промпте ниже. Изображение не отправляется."));
    } else if (!layout.render) {
        const bool any = layout.anyImage();
        iconButton(L::icon(imagePanel, any ? 2 : 1), Icon::Folder, L::Upload, !busy);
        iconButton(L::icon(imagePanel, any ? 1 : 0), Icon::ClipboardPaste, L::Paste, !busy);
        if (any) iconButton(L::icon(imagePanel, 0), Icon::TrashCan, L::ClearAll, !busy);
        static const char *names[4][2] = {{"Front (required)", "Спереди (обязательно)"}, {"Left", "Слева"}, {"Back", "Сзади"}, {"Right", "Справа"}};
        for (int i = 0; i < layout.slotCount(); ++i) {
            const auto rect = layout.slot(i);
            const auto &path = layout.images[size_t(i)];
            const bool hover = hovered == L::Slot0 + i || hovered == L::SlotClear0 + i;
            const QString name = layout.multiview ? L::text(names[i][0], names[i][1]) : L::text("Source image", "Исходное изображение");
            if (!path.empty() && QFile::exists(QString::fromStdString(path)) && picture(rect, path)) {
                const QRectF tag(rect.left() + 4, rect.top() + 4, std::min(rect.width() - 34, 130.0), 18);
                auto fill = panelFill;
                fill.setAlpha(200);
                p.setPen(Qt::NoPen);
                p.setBrush(fill);
                p.drawRoundedRect(tag, 4, 4);
                p.setPen(label);
                p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
                p.drawText(tag.adjusted(6, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, QFontMetricsF(p.font()).elidedText(name, Qt::ElideRight, tag.width() - 10));
                if (hover && !busy) iconButton(layout.slotClear(i), Icon::WinClose, L::SlotClear0 + i);
            } else {
                emptyWell(rect, hover && !busy, i == 0,
                          name + "\n" + L::text("Click, drop or paste an image", "Клик, перетаскивание или вставка"));
            }
        }
    } else {
        const auto area = layout.imageArea();
        const auto rendered = node.getOutputImagePath();
        if (rendered.empty() || !QFile::exists(QString::fromStdString(rendered)) || !picture(area, rendered))
            emptyWell(area, false, false, L::text("The turntable render appears here after generation", "Здесь появится рендер модели после генерации"));
    }

    // Asset description (used to name the saved files)
    const auto promptPanel = layout.promptPanel();
    panel(promptPanel, panelFill);
    panelTitle(promptPanel, layout.textMode ? L::text("Prompt for Hy3D (up to 1024 characters)", "Промпт для Hy3D (до 1024 символов)")
                                            : L::text("Asset name / description", "Название / описание ассета"), 10);
    renderNodeTextField(p, node, "threed_prompt", context.textController);

    // Settings
    const auto settings = layout.settingsPanel();
    panel(settings, panelFill);
    panelTitle(settings, hy3d ? L::text("Hy3D generation (TokenHub)", "Генерация Hy3D (TokenHub)") : L::text("Tripo generation", "Генерация Tripo"),
               hy3d ? 10 : 104);
    if (!hy3d) {
        const QString balance = QString::fromStdString(node.getProperty("threed_balance", ""));
        face(layout.balance(), L::Balance, false, true, accent);
        glyph(QRectF(layout.balance().left() + 4, layout.balance().top(), 18, layout.balance().height()), Icon::GenerationBolt, 12, warning);
        p.setPen(ink);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        drawButtonText(p, layout.balance().adjusted(22, 0, -4, 0), balance.isEmpty() ? L::text("Credits", "Кредиты") : balance + " cr",
                       hovered == L::Balance);
    }
    const auto models = provider.models();
    int modelIndex = 0;
    while (modelIndex < int(models.size()) && models[size_t(modelIndex)].id != modelId) ++modelIndex;
    const bool known = modelIndex < int(models.size());
    const bool first = !known || modelIndex == 0, last = !known || modelIndex == int(models.size()) - 1;
    iconButton(layout.modelPrev(), Icon::ChevronLeft, L::ModelPrev, !busy && !first, ink);
    face(layout.modelName(), L::ModelName, false, !busy, accent);
    glyph(QRectF(layout.modelName().left() + 6, layout.modelName().top(), 18, 30), Icon::Cube3D, 14, busy ? dimmed : UI::Theme::primary());
    p.setPen(busy ? dimmed : ink);
    p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
    {
        const QString text = known ? QString("%1  ·  %2").arg(models[size_t(modelIndex)].label, models[size_t(modelIndex)].badge) : modelId;
        drawButtonText(p, layout.modelName().adjusted(28, 0, -6, 0), text, hovered == L::ModelName && !busy);
    }
    iconButton(layout.modelNext(), Icon::ChevronRight, L::ModelNext, !busy && !last, ink);
    {
        const int faces = std::atoi(node.getProperty(hy3d ? "threed_hy_faces" : "threed_face_limit", "0").c_str());
        QString value = faces <= 0 ? L::text("Auto", "Авто")
                        : faces >= 1000000 ? QString::number(faces / 1000000.0, 'g', 2) + "M"
                                           : QString::number(faces / 1000) + "K";
        if (hy3d && faces > 0 && node.getProperty("threed_hy_face_strict", "false") == "true") value += L::text(" exact", " точно");
        textButton(layout.faceLimit(), L::text("Faces: ", "Полигоны: ") + value + "  ▾", L::FaceLimit, false, !busy, accent);
    }
    if (hy3d) {
        const bool texture = node.getProperty("threed_hy_texture", "true") == "true";
        const std::string resolution = node.getProperty("threed_hy_tex_res", Services::TokenHub3D::kDefaultTextureResolution);
        for (int i = 0; i < 3; ++i) {
            const char *res = Services::TokenHub3D::kTextureResolutions[i];
            textButton(layout.quality(i), L::text("Texture ", "Текстура ") + QString::fromLatin1(res).toUpper(), L::Quality0 + i,
                       resolution == res, texture && !busy, accent);
        }
        checkbox(0, L::text("Textures (off: white model)", "Текстуры (выкл.: белая модель)"), texture, !busy);
        checkbox(1, L::text("PBR materials", "PBR-материалы"), texture && node.getProperty("threed_hy_pbr", "false") == "true", texture && !busy);
        checkbox(2, L::text("Seamless texture", "Текстура без швов"), texture && node.getProperty("threed_hy_seamless", "false") == "true", texture && !busy);
        // TokenHub does not say how long result links live, so the GLB is always saved.
        checkbox(3, L::text("Save .GLB (always for Hy3D)", "Сохранять .GLB (всегда для Hy3D)"), true, false);
        checkbox(4, L::text("Bake lighting", "Запечь освещение"), texture && node.getProperty("threed_hy_bake", "false") == "true", texture && !busy);
        {
            const QString style = QString::fromStdString(node.getProperty("threed_hy_style", ""));
            QString name = L::text("None", "Нет");
            for (const auto &option : Services::TokenHub3D::styles())
                if (!style.isEmpty() && style == QLatin1String(option.id)) name = QString::fromLatin1(option.label);
            const bool enabled = layout.textMode && !busy;
            textButton(layout.option(5), (layout.textMode ? L::text("Style: ", "Стиль: ") + name : L::text("Style: text input only", "Стиль: только для текста")) + "  ▾",
                       L::OptStyle, false, enabled, accent);
        }
    } else {
        const bool texture = node.getProperty("threed_texture", "true") == "true";
        const std::string quality = node.getProperty("threed_texture_quality", "standard");
        static const char *qualities[3][3] = {{"standard", "Standard", "Стандарт"}, {"detailed", "Detailed", "Детально"}, {"extreme", "Extreme 8K", "Экстрим 8K"}};
        for (int i = 0; i < 3; ++i)
            textButton(layout.quality(i), L::text(qualities[i][1], qualities[i][2]), L::Quality0 + i, quality == qualities[i][0], texture && !busy, accent);
        const bool quadSupported = caps.quad;
        checkbox(0, L::text("Textures", "Текстуры"), texture, !busy);
        checkbox(1, L::text("PBR materials", "PBR-материалы"), texture && node.getProperty("threed_pbr", "true") == "true", texture && !busy);
        checkbox(2, quadSupported ? L::text("Quad mesh (FBX)", "Квады (FBX)") : L::text("Quad mesh: not on this model", "Квады: нет у модели"),
                 quadSupported && node.getProperty("threed_quad_mesh", "false") == "true", quadSupported && !busy);
        checkbox(3, L::text("Auto-save .GLB", "Автосохранение .GLB"), node.getProperty("threed_auto_save", "true") == "true", true);
    }

    // Status: progress, error, task id
    {
        const auto rect = layout.status();
        const std::string status = node.getProperty("threed_status", "idle");
        const int progress = std::clamp(std::atoi(node.getProperty("threed_progress", "0").c_str()), 0, 100);
        const QString error = QString::fromStdString(node.getProperty("threed_error", ""));
        const QString task = QString::fromStdString(node.getProperty("threed_task_id", ""));
        panel(rect, panelFill);
        if (busy) {
            auto fill = UI::Theme::primary();
            fill.setAlpha(70);
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawRoundedRect(QRectF(rect.left(), rect.top(), rect.width() * std::max(progress, 3) / 100.0, rect.height()), 8.0, 8.0);
        }
        int icons = 0;
        if (layout.hasError && !busy) iconButton(layout.statusIcon(icons++), Icon::WinClose, L::DismissError, true, ink);
        if (layout.hasTask) iconButton(layout.statusIcon(icons++), Icon::Copy, L::CopyTask);
        if (!busy) iconButton(layout.statusIcon(icons++), Icon::ReloadArrow, L::LoadTask);
        QString text;
        QColor color = ink;
        if (busy && hy3d) {
            // TokenHub reports no percentage: show the state and the time since the task started.
            const qint64 started = QString::fromStdString(node.getProperty("threed_started_at", "0")).toLongLong();
            const qint64 seconds = started > 0 ? std::max<qint64>(0, (QDateTime::currentMSecsSinceEpoch() - started) / 1000) : 0;
            text = "Hy3D: " + QString::fromStdString(status) + QString(" · %1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QChar('0'));
        }
        else if (busy) text = L::text("Tripo: ", "Tripo: ") + QString::fromStdString(status) + QString(" · %1%").arg(progress);
        else if (layout.hasError) { text = error; color = danger; }
        else if (status == "success") { text = L::text("3D model ready", "3D-модель готова"); color = UI::Theme::emerald(); }
        else if ((status == "cancelled" || status == "interrupted") && hy3d)
            text = L::text("Stopped watching. Hy3D keeps running and bills the task", "Отслеживание остановлено. Hy3D продолжит задачу и спишет кредиты");
        else if (status == "cancelled" || status == "interrupted") text = L::text("Stopped. The task may still finish on Tripo", "Остановлено. Задача на Tripo может завершиться");
        else text = L::text("Ready", "Готово к генерации");
        if (!task.isEmpty() && !layout.hasError) text += "  ·  " + task.left(14) + (task.size() > 14 ? "…" : "");
        p.setPen(color);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        const QRectF textRect = rect.adjusted(10, 0, -(icons * 28 + 6), 0);
        p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, QFontMetricsF(p.font()).elidedText(text, Qt::ElideRight, textRect.width()));
    }

    // Action bar
    {
        const bool hasInput = layout.textMode ? !QString::fromStdString(node.getProperty("threed_prompt", "")).trimmed().isEmpty()
                                              : !layout.images[0].empty();
        const bool canRun = !layout.keyMissing && (busy || hasInput);
        const QString price = busy ? QString() : Services::ThreeDNode::priceEstimate(node);
        const auto rect = layout.generate();
        p.setPen(Qt::NoPen);
        p.setBrush(!canRun ? rest : busy ? (hovered == L::Generate ? danger : danger.darker(130)) : hovered == L::Generate ? accent.lighter(125) : accent);
        p.drawRoundedRect(rect, 6.0, 6.0);
        const QColor color = canRun ? white : dimmed;
        glyph(QRectF(rect.left() + 10, rect.top(), 20, rect.height()), busy ? Icon::MediaStop : Icon::Cube3D, 15, color);
        p.setPen(color);
        p.setFont(makeNodeFont(8.5f, QFont::DemiBold));
        double priceWidth = 0;
        if (!price.isEmpty()) {
            p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
            priceWidth = QFontMetricsF(p.font()).horizontalAdvance(price) + 12;
            p.setPen(canRun ? white : dimmed);
            p.drawText(QRectF(rect.right() - priceWidth - 4, rect.top(), priceWidth, rect.height()), Qt::AlignVCenter | Qt::AlignRight, price);
            p.setPen(color);
        }
        p.setFont(makeNodeFont(8.5f, QFont::DemiBold));
        drawButtonText(p, rect.adjusted(34, 0, -8 - priceWidth, 0),
                       busy ? L::text("Stop monitoring", "Остановить") : L::text("Generate 3D model", "Сгенерировать 3D-модель"),
                       hovered == L::Generate && canRun);
        iconButton(layout.saveGlb(), Icon::Save, L::SaveGlb, layout.hasModel);
        iconButton(layout.openViewer(), Icon::Eye, L::OpenViewer, layout.hasModel);
    }
}

} // namespace Rendering::Nodes
