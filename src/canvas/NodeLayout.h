#pragma once

#include <QRectF>
#include <QMarginsF>
#include <QFont>
#include <QColor>
#include <QString>
#include <string>
#include <vector>
#include <optional>
#include "NodeEntity.h"

namespace Canvas {

struct NodeTextFieldSpec {
    std::string fieldKey{"content"}; // "content", "instructions", "prompt", "frame_prompt_N", etc.
    QRectF bounds;                   // In node-local coordinates (relative to node bounds top-left)
    QMarginsF padding{8.0, 6.0, 8.0, 6.0};
    QFont font;
    QColor textColor{248, 250, 252};
    QColor placeholderColor{100, 116, 139};
    QString placeholder;
    bool readOnly{false};
    Qt::Alignment alignment{Qt::AlignLeft}; // horizontal text alignment
    bool multiline{true};
    bool wrap{true};
    QColor backgroundColor{15, 21, 32};
    QColor borderColor{51, 65, 85};
    QColor focusedBorderColor{56, 189, 248};
    float borderRadius{5.0f};

    QRectF innerRect() const {
        return bounds.adjusted(padding.left(), padding.top(), -padding.right(), -padding.bottom());
    }
};

class NodeLayout {
public:
    static std::vector<NodeTextFieldSpec> getTextFields(const NodeEntity& node);
    static std::optional<NodeTextFieldSpec> hitTestTextField(const NodeEntity& node, const QPointF& nodeLocalPos);
    static std::optional<NodeTextFieldSpec> findTextField(const NodeEntity& node, const std::string& fieldKey);
};

} // namespace Canvas
