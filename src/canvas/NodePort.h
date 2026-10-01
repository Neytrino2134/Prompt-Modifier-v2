#pragma once

#include <string>
#include <DirectXMath.h>

namespace Canvas {

enum class PortDataType {
    Text,       // Cyan
    Image,      // Purple/Pink
    Prompt,     // Amber/Gold
    Modifier,   // Emerald/Green
    Control,    // Orange
    Flow,       // White/Blue
    Any         // Adaptive
};

enum class PortDirection {
    Input,
    Output
};

struct NodePort {
    std::string id;
    std::string name;
    PortDataType dataType{PortDataType::Text};
    PortDirection direction{PortDirection::Input};
    DirectX::XMFLOAT2 localPos{0.0f, 0.0f}; // relative to node top-left
    float radius{7.0f};
    bool isConnected{false};

    static DirectX::XMFLOAT4 getPortColor(PortDataType type) {
        switch (type) {
            case PortDataType::Text:     return {0.0f, 0.82f, 1.0f, 1.0f};  // Bright Cyan
            case PortDataType::Image:    return {0.85f, 0.35f, 1.0f, 1.0f}; // Violet Pink
            case PortDataType::Prompt:   return {1.0f, 0.72f, 0.0f, 1.0f};  // Golden Amber
            case PortDataType::Modifier: return {0.0f, 0.95f, 0.65f, 1.0f}; // Emerald Teal
            case PortDataType::Control:  return {1.0f, 0.45f, 0.1f, 1.0f};  // Warm Orange
            case PortDataType::Flow:     return {0.4f, 0.8f, 1.0f, 1.0f};   // Sky Blue
            case PortDataType::Any:      return {0.9f, 0.9f, 0.95f, 1.0f};  // Neutral Light
            default:                     return {0.7f, 0.7f, 0.8f, 1.0f};
        }
    }

    DirectX::XMFLOAT4 getColor() const {
        return getPortColor(dataType);
    }
};

} // namespace Canvas
