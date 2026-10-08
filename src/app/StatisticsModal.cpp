#include "DialogChrome.h"
#include "StatisticsModal.h"
#include <QScrollArea>

namespace UI {

StatisticsModal::StatisticsModal(const Canvas::CanvasScene& scene, const Canvas::CanvasCamera& camera, float fps, float frameTimeMs, QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("Graph Telemetry & Canvas Statistics");
    setMinimumSize(680, 480);
    resize(740, 520);
    setModal(true);

    setupUi(scene, camera, fps, frameTimeMs);
    installDialogChrome(this,static_cast<QVBoxLayout*>(layout()));
    Design::applyDialog(this);
}

void StatisticsModal::setupUi(const Canvas::CanvasScene& scene, const Canvas::CanvasCamera& camera, float fps, float frameTimeMs) {
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(20, 20, 20, 20);
    rootLayout->setSpacing(16);

    // Header Title
    auto* titleLbl = new QLabel("⚡ Live GPU & Graph Telemetry", this);
    titleLbl->setStyleSheet("font-size: 18px; font-weight: bold; color: #38bdf8;");
    rootLayout->addWidget(titleLbl);

    // Compute Graph metrics
    size_t totalEntities = scene.getTotalEntityCount();
    size_t selectedCount = scene.getSelectedCount();
    size_t connectionCount = scene.getAllConnections().size();

    size_t nodeCount = 0;
    size_t imageCount = 0;
    size_t totalPromptLength = 0;

    for (const auto& [id, ent] : scene.getAllEntities()) {
        if (ent->getType() == Canvas::EntityType::Node) {
            nodeCount++;
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (n) totalPromptLength += n->getContentText().length();
        } else if (ent->getType() == Canvas::EntityType::Image) {
            imageCount++;
        }
    }

    size_t estimatedTokens = totalPromptLength / 4;

    auto* gridLayout = new QGridLayout();
    gridLayout->setSpacing(12);

    // 1. Graph Statistics
    gridLayout->addWidget(createMetricBox("📊 Graph Topology", {
        {"Total Entities", QString::number(totalEntities)},
        {"Active Nodes", QString::number(nodeCount)},
        {"Image Cards", QString::number(imageCount)},
        {"Wire Connections", QString::number(connectionCount)},
        {"Selected Entities", QString::number(selectedCount)}
    }), 0, 0);

    // 2. Performance & Hardware
    gridLayout->addWidget(createMetricBox("🚀 GPU Engine (Direct3D 11)", {
        {"Render Framerate", QString("%1 FPS").arg(QString::number(fps, 'f', 1))},
        {"Frame Time", QString("%1 ms").arg(QString::number(frameTimeMs, 'f', 2))},
        {"Render API", "Direct3D 11 FL 11.1 (Hardware Flip)"},
        {"Supersampling", "2.0x Retina (RGBA8888)"},
        {"VRAM Status", "Textures Active & Cached"}
    }), 0, 1);

    // 3. AI & Token Metrics
    gridLayout->addWidget(createMetricBox("🤖 AI & Prompt Statistics", {
        {"Total Prompt Characters", QString::number(totalPromptLength)},
        {"Estimated LLM Tokens", QString("~%1 tokens").arg(estimatedTokens)},
        {"Active AI Engine", "Google Gemini 2.0 Flash & Imagen 3"},
        {"API Execution Mode", "Realtime Direct REST Engine"}
    }), 1, 0);

    // 4. Viewport & Canvas
    Canvas::Rect bounds = scene.computeTotalBounds();
    gridLayout->addWidget(createMetricBox("🗺️ Canvas Viewport", {
        {"Camera Center", QString("(%1, %2)").arg(static_cast<int>(camera.getPosition().x)).arg(static_cast<int>(camera.getPosition().y))},
        {"Zoom Factor", QString("%1%").arg(static_cast<int>(camera.getZoom() * 100.0f))},
        {"Scene Extents", QString("%1 x %2 px").arg(static_cast<int>(bounds.width)).arg(static_cast<int>(bounds.height))},
        {"Spatial Index", "Dynamic Dynamic Quadtree"}
    }), 1, 1);

    rootLayout->addLayout(gridLayout, 1);

    // Bottom Close Button
    auto* bottomRow = new QHBoxLayout();
    bottomRow->addStretch();
    auto* closeBtn = new QPushButton("Close", this);
    closeBtn->setObjectName("closeBtn");
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    bottomRow->addWidget(closeBtn);

    rootLayout->addLayout(bottomRow);
}

QGroupBox* StatisticsModal::createMetricBox(const QString& title, const QList<QPair<QString, QString>>& metrics) {
    auto* box = new QGroupBox(title, this);
    auto* layout = new QVBoxLayout(box);
    layout->setContentsMargins(12, 16, 12, 12);
    layout->setSpacing(8);

    for (const auto& [label, value] : metrics) {
        auto* row = new QHBoxLayout();
        auto* lLbl = new QLabel(label, box);
        auto* vLbl = new QLabel(value, box);
        vLbl->setObjectName("valLabel");
        vLbl->setAlignment(Qt::AlignRight);

        row->addWidget(lLbl);
        row->addWidget(vLbl);
        layout->addLayout(row);
    }

    return box;
}

} // namespace UI
