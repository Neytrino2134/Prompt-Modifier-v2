#include "ToolManager.h"
#include "MoveTool.h"
#include "SelectionTools.h"
#include "MagicWandTool.h"
#include "BrushTool.h"
#include "EraserTool.h"
#include "FillBucketTool.h"
#include "TextTool.h"
#include "ShapeTool.h"
#include "CropTool.h"
#include "BlurPixelateTool.h"
#include "ColorPickerTool.h"
#include "NavigationTools.h"
#include "../document/Document.h"

namespace QuickCanvas {

ToolManager::ToolManager(QObject* parent) : QObject(parent) {
    initTools();
}

void ToolManager::initTools() {
    registerTool(std::make_unique<MoveTool>());
    registerTool(std::make_unique<RectangularSelectTool>());
    registerTool(std::make_unique<EllipticalSelectTool>());
    registerTool(std::make_unique<LassoTool>());
    registerTool(std::make_unique<PolygonalLassoTool>());
    registerTool(std::make_unique<MagicWandTool>(this));
    registerTool(std::make_unique<BrushTool>(this));
    registerTool(std::make_unique<EraserTool>(this));
    registerTool(std::make_unique<FillBucketTool>(this));
    registerTool(std::make_unique<TextTool>(this));
    registerTool(std::make_unique<ShapeTool>(this, ShapeType::Rectangle));
    registerTool(std::make_unique<ShapeTool>(this, ShapeType::Ellipse));
    registerTool(std::make_unique<ShapeTool>(this, ShapeType::Line));
    registerTool(std::make_unique<ShapeTool>(this, ShapeType::Arrow));
    registerTool(std::make_unique<CropTool>());
    registerTool(std::make_unique<BlurPixelateTool>(CensorMode::Blur));
    registerTool(std::make_unique<BlurPixelateTool>(CensorMode::Pixelate));
    registerTool(std::make_unique<ColorPickerTool>(this));
    registerTool(std::make_unique<HandTool>());
    registerTool(std::make_unique<ZoomTool>());

    // Default active tool is Rectangular Selection
    m_activeTool = getTool(ToolType::SelectRect);
}

void ToolManager::registerTool(std::unique_ptr<ITool> tool) {
    if (tool) {
        m_tools[tool->getType()] = std::move(tool);
    }
}

ITool* ToolManager::getTool(ToolType type) const {
    auto it = m_tools.find(type);
    if (it != m_tools.end()) {
        return it->second.get();
    }
    return nullptr;
}

void ToolManager::setActiveTool(ToolType type, Document* doc) {
    ITool* newTool = getTool(type);
    if (newTool && newTool != m_activeTool) {
        if (m_activeTool) {
            m_activeTool->onDeactivate(doc);
        }
        m_activeTool = newTool;
        m_activeTool->onActivate(doc);
        emit activeToolChanged(m_activeTool);
    }
}

void ToolManager::setForegroundColor(const QColor& color) {
    if (m_foregroundColor != color) {
        m_foregroundColor = color;
        emit foregroundColorChanged(m_foregroundColor);
        emit toolParametersChanged();
    }
}

void ToolManager::setBackgroundColor(const QColor& color) {
    if (m_backgroundColor != color) {
        m_backgroundColor = color;
        emit backgroundColorChanged(m_backgroundColor);
        emit toolParametersChanged();
    }
}

void ToolManager::swapColors() {
    std::swap(m_foregroundColor, m_backgroundColor);
    emit foregroundColorChanged(m_foregroundColor);
    emit backgroundColorChanged(m_backgroundColor);
    emit toolParametersChanged();
}

void ToolManager::resetColors() {
    m_foregroundColor = QColor(0, 120, 215);
    m_backgroundColor = Qt::white;
    emit foregroundColorChanged(m_foregroundColor);
    emit backgroundColorChanged(m_backgroundColor);
    emit toolParametersChanged();
}

void ToolManager::setBrushSize(int size) {
    m_brushSize = std::clamp(size, 1, 500);
    emit toolParametersChanged();
}

void ToolManager::setBrushOpacity(double opacity) {
    m_brushOpacity = std::clamp(opacity, 0.0, 1.0);
    emit toolParametersChanged();
}

void ToolManager::setBrushHardness(double hardness) {
    m_brushHardness = std::clamp(hardness, 0.0, 1.0);
    emit toolParametersChanged();
}

void ToolManager::setTolerance(int tol) {
    m_tolerance = std::clamp(tol, 0, 255);
    emit toolParametersChanged();
}

void ToolManager::setContiguous(bool contiguous) {
    m_contiguous = contiguous;
    emit toolParametersChanged();
}

void ToolManager::setAntialiasing(bool aa) {
    m_antialiasing = aa;
    emit toolParametersChanged();
}

void ToolManager::setFeatherRadius(int radius) {
    m_featherRadius = std::max(0, radius);
    emit toolParametersChanged();
}

void ToolManager::setStrokeWidth(double width) {
    m_strokeWidth = std::clamp(width, 0.5, 100.0);
    emit toolParametersChanged();
}

void ToolManager::setCornerRadius(double radius) {
    m_cornerRadius = std::max(0.0, radius);
    emit toolParametersChanged();
}

void ToolManager::setFont(const QFont& font) {
    m_font = font;
    emit toolParametersChanged();
}

} // namespace QuickCanvas
