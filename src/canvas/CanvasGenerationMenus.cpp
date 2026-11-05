#include "CanvasWidgetSupport.h"
#include "app/GenerationOptionPanel.h"
#include "app/PromptCatalogMenu.h"
#include "services/ModelCatalog.h"
#include "ImageEditorLayout.h"
#include <QInputDialog>

namespace UI {

void CanvasWidget::showModelSelectionMenu(const std::shared_ptr<Canvas::NodeEntity> &node,
                                          const QPoint &screenPos) {
    if (!node)
        return;
    std::vector<GenerationOption> options;
    for (const auto &model : Services::Models::images())
        options.push_back(
            {model.id, model.label, model.description,
             (model.provider == "gemini" ? "GOOGLE GEMINI  вЂў  " : "OPENAI  вЂў  ") + model.badge});
    GenerationOptionPanel panel("Р’С‹Р±РѕСЂ РјРѕРґРµР»Рё РіРµРЅРµСЂР°С†РёРё", options,
                                Services::Models::normalize(QString::fromStdString(node->getModel())), false,
                                this,
                                QString::fromStdString(Canvas::ImageEditorLayout::favoriteModel(*node, false)),
                                QString::fromStdString(Canvas::ImageEditorLayout::favoriteModel(*node, true)));
    applyGlassSurface(&panel, 10);
    panel.placeBelow(mapToGlobal(screenPos));
    const bool accepted = panel.exec() == QDialog::Accepted;
    // Stars are saved even when the menu is dismissed without choosing a model.
    node->setProperty("fav_gemini", panel.favoriteGemini.toStdString());
    node->setProperty("fav_openai", panel.favoriteOpenai.toStdString());
    if (!accepted) {
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }
    applyEditorModel(node, panel.selection);
}

void CanvasWidget::applyEditorModel(const std::shared_ptr<Canvas::NodeEntity> &node, const QString &modelId) {
    if (!node)
        return;
    node->setModel(modelId.toStdString());
    if(!Services::Models::qualities(modelId).contains(QString::fromStdString(node->getQuality())))node->setQuality("high");
    node->setProperty("provider", Services::Models::provider(modelId).toStdString());
    if(Services::Models::provider(modelId)=="gemini")node->setOutputFormat("png");
    if(node->getOutputFormat()=="svg" && !modelId.startsWith("gpt-image-2.6"))node->setOutputFormat("png");
    if (!Services::Models::resolutions(modelId)
             .contains(QString::fromStdString(node->getResolution())))
        node->setResolution("1K");
    if (!Services::Models::ratios(modelId).contains(QString::fromStdString(node->getAspectRatio())))
        node->setAspectRatio("1:1");
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged("Selected model: " + Services::Models::label(modelId));
}

void CanvasWidget::showAspectRatioMenu(const std::shared_ptr<Canvas::NodeEntity> &node,
                                       const QPoint &screenPos) {
    if (!node)
        return;
    std::vector<GenerationOption> options;
    const auto ratios=Services::Models::ratios(QString::fromStdString(node->getModel()));
    for(int group=0;group<3;++group)for(const auto& ratio:ratios) {
        const auto dimensions=ratio.split(':');
        const int w=dimensions.value(0).toInt(),h=dimensions.value(1).toInt();
        const int category=w==h?0:w>h?1:2;
        if(category!=group)continue;
        const QString heading=group==0?"РљРІР°РґСЂР°С‚РЅР°СЏ":group==1?"РџРѕ РіРѕСЂРёР·РѕРЅС‚Р°Р»Рё":"РџРѕ РІРµСЂС‚РёРєР°Р»Рё";
        options.push_back({ratio,ratio,ratio=="Auto"?"РђРІС‚РѕРјР°С‚РёС‡РµСЃРєРёР№ РІС‹Р±РѕСЂ":heading,{},heading});
    }
    GenerationOptionPanel panel("РЎРѕРѕС‚РЅРѕС€РµРЅРёРµ СЃС‚РѕСЂРѕРЅ", options, QString::fromStdString(node->getAspectRatio()),
                                true, this);
    applyGlassSurface(&panel, 10);
    panel.placeBelow(mapToGlobal(screenPos));
    if (panel.exec() != QDialog::Accepted)
        return;
    node->setAspectRatio(panel.selection.toStdString());
    if(Services::Models::provider(QString::fromStdString(node->getModel()))=="openai") {
        if(panel.selection=="Auto")node->setResolution("Auto");
        else if(node->getResolution()=="Auto")node->setResolution("1K");
    }
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}

void CanvasWidget::showResolutionMenu(const std::shared_ptr<Canvas::NodeEntity> &node,
                                      const QPoint &screenPos) {
    if (!node)
        return;
    std::vector<GenerationOption> options;
    for (const auto &resolution : Services::Models::resolutions(QString::fromStdString(node->getModel())))
        options.push_back({resolution,
                           resolution,
                           Services::Models::provider(QString::fromStdString(node->getModel()))=="openai" ? Services::Models::outputSize(QString::fromStdString(node->getAspectRatio())=="Auto"?"1:1":QString::fromStdString(node->getAspectRatio()),resolution)
                           : resolution == "512px" ? "Р‘С‹СЃС‚СЂС‹Р№ С‡РµСЂРЅРѕРІРёРє"
                           : resolution == "1K"  ? "РЎС‚Р°РЅРґР°СЂС‚РЅР°СЏ РґРµС‚Р°Р»РёР·Р°С†РёСЏ"
                           : resolution == "2K"  ? "Р’С‹СЃРѕРєР°СЏ РґРµС‚Р°Р»РёР·Р°С†РёСЏ"
                                                 : "РњР°РєСЃРёРјР°Р»СЊРЅР°СЏ РґРµС‚Р°Р»РёР·Р°С†РёСЏ",
                           {}});
    GenerationOptionPanel panel("Р Р°Р·СЂРµС€РµРЅРёРµ РёР·РѕР±СЂР°Р¶РµРЅРёСЏ", options,
                                QString::fromStdString(node->getResolution()), true, this);
    applyGlassSurface(&panel, 10);
    panel.placeBelow(mapToGlobal(screenPos));
    if (panel.exec() != QDialog::Accepted)
        return;
    node->setResolution(panel.selection.toStdString());
    if(Services::Models::provider(QString::fromStdString(node->getModel()))=="openai" && panel.selection!="Auto" && node->getAspectRatio()=="Auto")node->setAspectRatio("1:1");
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}

void CanvasWidget::showQualityMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &screenPos) {
    if (!node)
        return;
    GlassMenu menu(this);
    menu.setTitle("Quality");
    menu.setStyleSheet("QMenu {"
                       "  background-color: #0f172a;"
                       "  color: #f8fafc;"
                       "  border: 1px solid #334155;"
                       "  border-radius: 6px;"
                       "  padding: 4px;"
                       "  font-size: 13px;"
                       "}"
                       "QMenu::item {"
                       "  padding: 6px 20px 6px 12px;"
                       "  border-radius: 4px;"
                       "  margin: 1px 2px;"
                       "}"
                       "QMenu::item:selected {"
                       "  background-color: #0284c7;"
                       "  color: #ffffff;"
                       "}");

    QStringList qualities = Services::Models::qualities(QString::fromStdString(node->getModel()));
    std::string curQ = node->getQuality();
    if (curQ.empty())
        curQ = "high";

    for (const auto &q : qualities) {
        QAction *act = menu.addAction(q.toUpper());
        act->setCheckable(true);
        if (q.toLower().toStdString() == curQ) {
            act->setChecked(true);
        }
        connect(act, &QAction::triggered, this, [this, node, q]() {
            node->setQuality(q.toLower().toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Selected Quality: " + q);
        });
    }

    if (QString::fromStdString(node->getModel()).startsWith("gpt-image-2.6")) {
        auto *complexity = new GlassMenu("Complexity", &menu);
        menu.addMenu(complexity);
        complexity->setStyleSheet(menu.styleSheet());
        auto* author=menu.addAction("SVG model: " + QString::fromStdString(node->getProperty("openai_svg_model","gpt-6.1-sol")) + "  вЂє");
        connect(author,&QAction::triggered,this,[this,node] {
            bool accepted=false;
            const auto model=QInputDialog::getText(this,"SVG model","OpenAI model used to author SVG:",QLineEdit::Normal,
                QString::fromStdString(node->getProperty("openai_svg_model","gpt-6.1-sol")),&accepted).trimmed();
            if(accepted && !model.isEmpty()) {
                node->setProperty("openai_svg_model",model.toStdString());node->markDirty();update();
            }
        });
        for (const auto &value : QStringList{"low", "medium", "high"}) {
            auto *action = complexity->addAction(value.toUpper());
            action->setCheckable(true);
            action->setChecked(node->getProperty("openai_complexity", "high") == value.toStdString());
            connect(action, &QAction::triggered, this, [this, node, value] {
                node->setProperty("openai_complexity", value.toStdString());
                node->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
            });
        }
    }
    menu.addSeparator();
    QMenu *fmtSub = new GlassMenu("Output Format", &menu);
    menu.addMenu(fmtSub);
    fmtSub->setStyleSheet(menu.styleSheet());
    QStringList fmts = {"PNG", "JPEG", "WebP"};
    if(QString::fromStdString(node->getModel()).startsWith("gpt-image-2.6"))fmts << "SVG";
    std::string curF = node->getOutputFormat();
    if (curF.empty())
        curF = "png";
    for (const auto &f : fmts) {
        QAction *fact = fmtSub->addAction(f);
        fact->setCheckable(true);
        if (f.toLower().toStdString() == curF)
            fact->setChecked(true);
        connect(fact, &QAction::triggered, this, [this, node, f]() {
            node->setOutputFormat(f.toLower().toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Selected Output Format: " + f);
        });
    }

    const auto glassMenu = [this](QMenu *surface) {
        surface->setAttribute(Qt::WA_TranslucentBackground);
        surface->setStyleSheet(surface->styleSheet() + " QMenu { background: transparent; }");
        applyGlassSurface(surface, 6.0f);
    };
    glassMenu(&menu);
    for (auto *child : menu.findChildren<QMenu *>())
        glassMenu(child);
    menu.exec(mapToGlobal(screenPos));
}

void CanvasWidget::showFormatMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &screenPos) {
    if (!node)
        return;
    GlassMenu menu(this);
    menu.setTitle("Output Format");
    menu.setStyleSheet("QMenu { background-color: #0f172a; color: #f8fafc; border: 1px solid #334155; "
                       "border-radius: 6px; padding: 4px; font-size: 13px; }"
                       "QMenu::item { padding: 6px 20px 6px 12px; border-radius: 4px; margin: 1px 2px; }"
                       "QMenu::item:selected { background-color: #0284c7; color: #ffffff; }");
    QStringList fmts = {"PNG", "JPEG", "WebP"};
    std::string curF = node->getOutputFormat();
    if (curF.empty())
        curF = "png";
    for (const auto &f : fmts) {
        QAction *fact = menu.addAction(f);
        fact->setCheckable(true);
        if (f.toLower().toStdString() == curF)
            fact->setChecked(true);
        connect(fact, &QAction::triggered, this, [this, node, f]() {
            node->setOutputFormat(f.toLower().toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Selected Output Format: " + f);
        });
    }
    const auto glassMenu = [this](QMenu *surface) {
        surface->setAttribute(Qt::WA_TranslucentBackground);
        surface->setStyleSheet(surface->styleSheet() + " QMenu { background: transparent; }");
        applyGlassSurface(surface, 6.0f);
    };
    glassMenu(&menu);
    for (auto *child : menu.findChildren<QMenu *>())
        glassMenu(child);
    menu.exec(mapToGlobal(screenPos));
}

} // namespace UI
