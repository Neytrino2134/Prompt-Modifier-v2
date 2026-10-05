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
    Any,        // Adaptive
    Model3D     // Amber/Gold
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
            case PortDataType::Text:     return {0.0f, 0.82f, 1.0f, 1.0f};  // Bright Cyan (#00d2ff)
            case PortDataType::Image:    return {0.06f, 0.76f, 0.52f, 1.0f}; // Emerald Green (#10b981 / #34d399)
            case PortDataType::Prompt:   return {0.0f, 0.82f, 1.0f, 1.0f};  // Bright Cyan (#00d2ff)
            case PortDataType::Modifier: return {0.0f, 0.82f, 1.0f, 1.0f};  // Bright Cyan (#00d2ff)
            case PortDataType::Control:  return {0.06f, 0.76f, 0.52f, 1.0f}; // Emerald
            case PortDataType::Flow:     return {0.0f, 0.82f, 1.0f, 1.0f};   // Bright Cyan
            case PortDataType::Any:      return {0.75f, 0.85f, 0.95f, 1.0f}; // Adaptive Neutral Cyan
            case PortDataType::Model3D:  return {0.95f, 0.65f, 0.15f, 1.0f}; // Amber / Gold for 3D Mesh
            default:                     return {0.0f, 0.82f, 1.0f, 1.0f};
        }
    }

    static bool areDataTypesCompatible(PortDataType a, PortDataType b) {
        if (a == PortDataType::Any || b == PortDataType::Any) return true;

        bool isTextA = (a == PortDataType::Text || a == PortDataType::Prompt || a == PortDataType::Modifier || a == PortDataType::Flow);
        bool isTextB = (b == PortDataType::Text || b == PortDataType::Prompt || b == PortDataType::Modifier || b == PortDataType::Flow);
        if (isTextA && isTextB) return true;

        bool isImageA = (a == PortDataType::Image || a == PortDataType::Control);
        bool isImageB = (b == PortDataType::Image || b == PortDataType::Control);
        if (isImageA && isImageB) return true;

        if (a == PortDataType::Model3D && b == PortDataType::Model3D) return true;

        return a == b;
    }

    DirectX::XMFLOAT4 getColor() const {
        return getPortColor(dataType);
    }
};

} // namespace Canvas
