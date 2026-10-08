#pragma once

#include <QObject>
#include <map>
#include <memory>
#include <QColor>
#include <QFont>
#include "ITool.h"

namespace QuickCanvas {

class ToolManager : public QObject {
    Q_OBJECT

public:
    explicit ToolManager(QObject* parent = nullptr);
    ~ToolManager() override = default;

    void registerTool(std::unique_ptr<ITool> tool);
    ITool* getTool(ToolType type) const;
    ITool* getActiveTool() const { return m_activeTool; }
    void setActiveTool(ToolType type, Document* doc = nullptr);

    // Global Tool Colors & Options
    QColor getForegroundColor() const { return m_foregroundColor; }
    void setForegroundColor(const QColor& color);

    QColor getBackgroundColor() const { return m_backgroundColor; }
    void setBackgroundColor(const QColor& color);

    void swapColors();
    void resetColors();

    // Brush / Drawing Options
    int getBrushSize() const { return m_brushSize; }
    void setBrushSize(int size);

    double getBrushOpacity() const { return m_brushOpacity; }
    void setBrushOpacity(double opacity);

    double getBrushHardness() const { return m_brushHardness; }
    void setBrushHardness(double hardness);

    // Selection Options
    int getTolerance() const { return m_tolerance; }
    void setTolerance(int tol);

    bool isContiguous() const { return m_contiguous; }
    void setContiguous(bool contiguous);

    bool isAntialiasing() const { return m_antialiasing; }
    void setAntialiasing(bool aa);

    int getFeatherRadius() const { return m_featherRadius; }
    void setFeatherRadius(int radius);

    // Shape Options
    double getStrokeWidth() const { return m_strokeWidth; }
    void setStrokeWidth(double width);

    double getCornerRadius() const { return m_cornerRadius; }
    void setCornerRadius(double radius);

    // Text Options
    QFont getFont() const { return m_font; }
    void setFont(const QFont& font);

signals:
    void activeToolChanged(ITool* tool);
    void foregroundColorChanged(const QColor& color);
    void backgroundColorChanged(const QColor& color);
    void toolParametersChanged();

private:
    void initTools();

    std::map<ToolType, std::unique_ptr<ITool>> m_tools;
    ITool* m_activeTool{nullptr};

    QColor m_foregroundColor{QColor(0, 120, 215)};   // Win11 Accent Blue
    QColor m_backgroundColor{Qt::white};

    int m_brushSize{12};
    double m_brushOpacity{1.0};
    double m_brushHardness{0.9};

    int m_tolerance{32};
    bool m_contiguous{true};
    bool m_antialiasing{true};
    int m_featherRadius{0};

    double m_strokeWidth{3.0};
    double m_cornerRadius{8.0};

    QFont m_font{"Segoe UI", 24, QFont::Bold};
};

} // namespace QuickCanvas
