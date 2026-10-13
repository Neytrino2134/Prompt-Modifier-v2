#include "CanvasWidgetSupport.h"
#include "app/GenerationOptionPanel.h"
#include "app/PromptCatalogMenu.h"
#include "services/ModelCatalog.h"

namespace UI {

void CanvasWidget::showModelSelectionMenu(const std::shared_ptr<Canvas::NodeEntity> &node,
                                          const QPoint &screenPos) {
    if (!node)
        return;
    std::vector<GenerationOption> options;
    for (const auto &model : Services::Models::images())
        options.push_back(
            {model.id, model.label, model.description,
             (model.provider == "gemini" ? "GOOGLE GEMINI  •  " : "OPENAI  •  ") + model.badge});
    GenerationOptionPanel panel("Выбор модели генерации", options,
                                Services::Models::normalize(QString::fromStdString(node->getModel())), false,
                                this);
    applyGlassSurface(&panel, 10);
    panel.place(mapToGlobal(screenPos));
    if (panel.exec() != QDialog::Accepted)
        return;
    node->setModel(panel.selection.toStdString());
    node->setProperty("provider", Services::Models::provider(panel.selection).toStdString());
    if (!Services::Models::resolutions(panel.selection)
             .contains(QString::fromStdString(node->getResolution())))
        node->setResolution("1K");
    if (!Services::Models::ratios(panel.selection).contains(QString::fromStdString(node->getAspectRatio())))
        node->setAspectRatio("1:1");
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged("Selected model: " + Services::Models::label(panel.selection));
}

void CanvasWidget::showAspectRatioMenu(const std::shared_ptr<Canvas::NodeEntity> &node,
                                       const QPoint &screenPos) {
    if (!node)
        return;
    std::vector<GenerationOption> options;
    for (const auto &ratio : Services::Models::ratios(QString::fromStdString(node->getModel()))) {
        const auto dimensions = ratio.split(':');
        QString description = "Автоматический выбор";
        if (dimensions.size() == 2) {
            const int w = dimensions[0].toInt(), h = dimensions[1].toInt();
            description = w == h ? "Квадрат" : w > h ? "Горизонтальный формат" : "Вертикальный формат";
        }
        options.push_back({ratio, ratio, description, {}});
    }
    GenerationOptionPanel panel("Соотношение сторон", options, QString::fromStdString(node->getAspectRatio()),
                                true, this);
    applyGlassSurface(&panel, 10);
    panel.place(mapToGlobal(screenPos));
    if (panel.exec() != QDialog::Accepted)
        return;
    node->setAspectRatio(panel.selection.toStdString());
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
                           resolution == "512px" ? "Быстрый черновик"
                           : resolution == "1K"  ? "Стандартная детализация"
                           : resolution == "2K"  ? "Высокая детализация"
                                                 : "Максимальная детализация",
                           {}});
    GenerationOptionPanel panel("Разрешение изображения", options,
                                QString::fromStdString(node->getResolution()), true, this);
    applyGlassSurface(&panel, 10);
    panel.place(mapToGlobal(screenPos));
    if (panel.exec() != QDialog::Accepted)
        return;
    node->setResolution(panel.selection.toStdString());
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}

void CanvasWidget::showQualityMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &screenPos) {
    if (!node)
        return;
    GlassMenu menu(this);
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

    QStringList qualities = {"Low", "Standard", "High", "Ultra"};
    std::string curQ = node->getQuality();
    if (curQ.empty())
        curQ = "high";

    for (const auto &q : qualities) {
        QAction *act = menu.addAction(q);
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

    menu.addSeparator();
    QMenu *fmtSub = new GlassMenu("Output Format", &menu);
    menu.addMenu(fmtSub);
    fmtSub->setStyleSheet(menu.styleSheet());
    QStringList fmts = {"PNG", "JPEG", "WebP"};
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
