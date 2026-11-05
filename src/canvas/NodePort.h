#pragma once

#include <string>
#include <DirectXMath.h>
#include "app/ThemePalette.h"

namespace Canvas {

enum class PortDataType {
    Text,       // Cyan
    Image,      // Purple/Pink
    Prompt,     // Amber/Gold
    Modifier,   // Emerald/Green
    Control,    // Orange
    Flow,       // White/Blue
    Any,        // Adaptive
    Model3D,    // Amber/Gold
    Video,
    Audio,
    Svg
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
        if(type==PortDataType::Video)return {.73f,.30f,.95f,1.f};
        if(type==PortDataType::Audio)return {.20f,.48f,1.f,1.f};
        if(type==PortDataType::Svg)return {.25f,.85f,.55f,1.f};
        const auto color=(type==PortDataType::Image || type==PortDataType::Control)?UI::Theme::secondary():UI::Theme::primary();
        if(type==PortDataType::Model3D)return {1.f,.75f,.15f,1.f};
        return {float(color.redF()),float(color.greenF()),float(color.blueF()),1.f};
    }

    static bool areDataTypesCompatible(PortDataType a, PortDataType b) {
        if (a == PortDataType::Any || b == PortDataType::Any) return true;

        bool isTextA = (a == PortDataType::Text || a == PortDataType::Prompt || a == PortDataType::Modifier || a == PortDataType::Flow);
        bool isTextB = (b == PortDataType::Text || b == PortDataType::Prompt || b == PortDataType::Modifier || b == PortDataType::Flow);
        if (isTextA && isTextB) return true;

        bool isImageA = (a == PortDataType::Image || a == PortDataType::Control || a == PortDataType::Svg);
        bool isImageB = (b == PortDataType::Image || b == PortDataType::Control || b == PortDataType::Svg);
        if (isImageA && isImageB) return true;

        if (a == PortDataType::Model3D && b == PortDataType::Model3D) return true;

        return a == b;
    }

    DirectX::XMFLOAT4 getColor() const {
        return getPortColor(dataType);
    }
};

} // namespace Canvas
