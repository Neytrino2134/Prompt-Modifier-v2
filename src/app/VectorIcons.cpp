#include "VectorIcons.h"
#include <QSvgRenderer>
#include <QPainter>

namespace UI {

QString VectorIcons::getSvgTemplate(IconType type) {
    switch (type) {
    case IconType::EditPointer:
        // Triangle arrow cursor with central seam line (matching reference screenshot)
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M12 2.5 L20.5 20.5 L12 16.5 L3.5 20.5 Z" stroke="COLOR" stroke-width="2" stroke-linejoin="round"/>
            <line x1="12" y1="2.5" x2="12" y2="16.5" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
        </svg>)";

    case IconType::CutCircle:
        // Circle with X inside
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <circle cx="12" cy="12" r="9" stroke="COLOR" stroke-width="1.8"/>
            <path d="M9 9 L15 15 M15 9 L9 15" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
        </svg>)";

    case IconType::SelectMarquee:
        // Dashed rounded rect
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <rect x="4" y="4" width="16" height="16" rx="3" stroke="COLOR" stroke-width="1.8" stroke-dasharray="3,2.5"/>
        </svg>)";

    case IconType::RerouteFast:
        // Double chevron right
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M6 5 L13 12 L6 19 M12 5 L19 12 L12 19" stroke="COLOR" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/>
        </svg>)";

    case IconType::Search:
        // Magnifying glass
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <circle cx="10.5" cy="10.5" r="6.5" stroke="COLOR" stroke-width="1.8"/>
            <line x1="15.5" y1="15.5" x2="20.5" y2="20.5" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
        </svg>)";

    case IconType::Lines:
        // 4 Horizontal lines
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <line x1="4" y1="6" x2="20" y2="6" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
            <line x1="4" y1="10" x2="20" y2="10" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
            <line x1="4" y1="14" x2="20" y2="14" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
            <line x1="4" y1="18" x2="20" y2="18" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
        </svg>)";

    case IconType::Clock:
        // Clock
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <circle cx="12" cy="12" r="8.5" stroke="COLOR" stroke-width="1.8"/>
            <polyline points="12,7.5 12,12 15.5,14" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>
        </svg>)";

    case IconType::Document:
        // Document outline
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M6 3.5 H14.5 L19 8 V20.5 H6 Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
            <polyline points="14,3.5 14,8.5 19,8.5" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
        </svg>)";

    case IconType::PromptDoc:
        // Document with text lines
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M6 3.5 H14.5 L19 8 V20.5 H6 Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
            <polyline points="14,3.5 14,8.5 19,8.5" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
            <line x1="9" y1="13" x2="16" y2="13" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
            <line x1="9" y1="16.5" x2="14" y2="16.5" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
        </svg>)";

    case IconType::Eye:
        // Eye
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M2.5 12 C5.5 6 18.5 6 21.5 12 C18.5 18 5.5 18 2.5 12 Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
            <circle cx="12" cy="12" r="3.2" stroke="COLOR" stroke-width="1.8"/>
        </svg>)";

    case IconType::EyeOff:
        // Eye with slash
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M2.5 12 C5.5 6 18.5 6 21.5 12 C18.5 18 5.5 18 2.5 12 Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
            <circle cx="12" cy="12" r="3.2" stroke="COLOR" stroke-width="1.8"/>
            <line x1="3.5" y1="3.5" x2="20.5" y2="20.5" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
        </svg>)";

    case IconType::LetterT:
        // Typography T
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M5 6.5 H19 M12 6.5 V19.5" stroke="COLOR" stroke-width="2.2" stroke-linecap="round"/>
        </svg>)";

    case IconType::Image:
        // Picture frame
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <rect x="3.5" y="4" width="17" height="16" rx="2.5" stroke="COLOR" stroke-width="1.8"/>
            <circle cx="8" cy="8.5" r="1.5" fill="COLOR"/>
            <polyline points="19.5,15.5 14.5,10.5 5,18.5" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>
        </svg>)";

    case IconType::VideoPlay:
        // Video play in circle
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <circle cx="12" cy="12" r="8.5" stroke="COLOR" stroke-width="1.8"/>
            <polygon points="10,8.5 16,12 10,15.5" fill="COLOR"/>
        </svg>)";

    case IconType::Stack:
        // 4 stacked pill layers
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <line x1="4" y1="6" x2="20" y2="6" stroke="COLOR" stroke-width="2.2" stroke-linecap="round"/>
            <line x1="4" y1="10" x2="20" y2="10" stroke="COLOR" stroke-width="2.2" stroke-linecap="round"/>
            <line x1="4" y1="14" x2="20" y2="14" stroke="COLOR" stroke-width="2.2" stroke-linecap="round"/>
            <line x1="4" y1="18" x2="20" y2="18" stroke="COLOR" stroke-width="2.2" stroke-linecap="round"/>
        </svg>)";

    case IconType::Camera:
        // Photo camera
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M4 8 H7 L8.5 5.5 H15.5 L17 8 H20 V19 H4 Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
            <circle cx="12" cy="13.5" r="3.3" stroke="COLOR" stroke-width="1.8"/>
        </svg>)";

    case IconType::CropPen:
        // Inpainting/Editor brush rectangle
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <rect x="3.5" y="3.5" width="17" height="17" rx="2.5" stroke="COLOR" stroke-width="1.8"/>
            <line x1="4" y1="20" x2="20" y2="4" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
            <line x1="14" y1="17.5" x2="17.5" y2="14" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
        </svg>)";

    case IconType::FilmReel:
        // Film strip ladder
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <rect x="5.5" y="3.5" width="13" height="17" rx="2" stroke="COLOR" stroke-width="1.8"/>
            <line x1="5.5" y1="8" x2="18.5" y2="8" stroke="COLOR" stroke-width="1.8"/>
            <line x1="5.5" y1="12.5" x2="18.5" y2="12.5" stroke="COLOR" stroke-width="1.8"/>
            <line x1="5.5" y1="17" x2="18.5" y2="17" stroke="COLOR" stroke-width="1.8"/>
        </svg>)";

    case IconType::LetterA:
        // Analyzer Letter A
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M5.5 19.5 L12 4.5 L18.5 19.5" stroke="COLOR" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/>
            <line x1="7.8" y1="14.5" x2="16.2" y2="14.5" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
        </svg>)";

    case IconType::MoreDots:
        // Three dots inside circle
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <circle cx="12" cy="12" r="8.5" stroke="COLOR" stroke-width="1.8"/>
            <circle cx="8" cy="12" r="1" fill="COLOR"/>
            <circle cx="12" cy="12" r="1" fill="COLOR"/>
            <circle cx="16" cy="12" r="1" fill="COLOR"/>
        </svg>)";

    case IconType::Cube3D:
        // Isometric 3D Cube
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M12 2.5 L20 7 V17 L12 21.5 L4 17 V7 Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
            <line x1="12" y1="2.5" x2="12" y2="21.5" stroke="COLOR" stroke-width="1.8"/>
            <line x1="12" y1="11.5" x2="20" y2="7" stroke="COLOR" stroke-width="1.8"/>
            <line x1="12" y1="11.5" x2="4" y2="7" stroke="COLOR" stroke-width="1.8"/>
        </svg>)";

    case IconType::Gamepad:
        // Retro Gamepad controller
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M6 8.5 H18 A4 4 0 0 1 22 12.5 V15 A3 3 0 0 1 19 18 L16.5 15.5 H7.5 L5 18 A3 3 0 0 1 2 15 V12.5 A4 4 0 0 1 6 8.5 Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
            <line x1="6.5" y1="12" x2="9.5" y2="12" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
            <line x1="8" y1="10.5" x2="8" y2="13.5" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
            <circle cx="15" cy="11.5" r="0.9" fill="COLOR"/>
            <circle cx="17" cy="13" r="0.9" fill="COLOR"/>
        </svg>)";

    case IconType::ArchiveBox:
        // Storage bin / archive box with lid
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M4.5 9 H19.5 V19.5 H4.5 Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
            <path d="M3 4.5 H21 V9 H3 Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
            <line x1="10" y1="13" x2="14" y2="13" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
        </svg>)";

    case IconType::Save:
        // Floppy Disk
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M4.5 4 H16.5 L19.5 7 V20 H4.5 Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
            <path d="M8 4 V9 H15 V4" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
            <path d="M7.5 20 V14 H16.5 V20" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
        </svg>)";

    case IconType::Folder:
        // Folder
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M3.5 5.5 H9 L11 8.5 H20.5 V19 H3.5 Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
        </svg>)";

    case IconType::ChevronLeft:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <polyline points="15,5 8,12 15,19" stroke="COLOR" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/>
        </svg>)";

    case IconType::ChevronRight:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <polyline points="9,5 16,12 9,19" stroke="COLOR" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/>
        </svg>)";

    case IconType::ChevronDown:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <polyline points="6,9 12,15 18,9" stroke="COLOR" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>
        </svg>)";

    case IconType::ChevronUp:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <polyline points="6,15 12,9 18,15" stroke="COLOR" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>
        </svg>)";

    case IconType::GridDots:
        // 3x3 Dots Grid
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <circle cx="6" cy="6" r="1.3" fill="COLOR"/>
            <circle cx="12" cy="6" r="1.3" fill="COLOR"/>
            <circle cx="18" cy="6" r="1.3" fill="COLOR"/>
            <circle cx="6" cy="12" r="1.3" fill="COLOR"/>
            <circle cx="12" cy="12" r="1.3" fill="COLOR"/>
            <circle cx="18" cy="12" r="1.3" fill="COLOR"/>
            <circle cx="6" cy="18" r="1.3" fill="COLOR"/>
            <circle cx="12" cy="18" r="1.3" fill="COLOR"/>
            <circle cx="18" cy="18" r="1.3" fill="COLOR"/>
        </svg>)";

    case IconType::Crosshair:
        // Target crosshair
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <circle cx="12" cy="12" r="2.5" stroke="COLOR" stroke-width="1.8"/>
            <line x1="12" y1="4" x2="12" y2="8" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
            <line x1="12" y1="16" x2="12" y2="20" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
            <line x1="4" y1="12" x2="8" y2="12" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
            <line x1="16" y1="12" x2="20" y2="12" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
        </svg>)";

    case IconType::SplineWire:
        // Bezier S-curve
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M4 19 C9 19 8 5 12 5 C16 5 15 19 20 19" stroke="COLOR" stroke-width="2.2" stroke-linecap="round"/>
        </svg>)";

    case IconType::OrthogonalWire:
        // Stepped Orthogonal line
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M4 18 H12 V6 H20" stroke="COLOR" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/>
        </svg>)";

    case IconType::Trash:
        // Waste bin
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M4.5 6.5 H19.5 M9 6.5 V3.5 H15 V6.5" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>
            <path d="M6 6.5 L7.2 19.5 H16.8 L18 6.5" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>
            <line x1="10" y1="10.5" x2="10" y2="15.5" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
            <line x1="14" y1="10.5" x2="14" y2="15.5" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
        </svg>)";

    case IconType::Grid2x2:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <rect x="4" y="4" width="6.5" height="6.5" rx="1.5" stroke="COLOR" stroke-width="1.8"/>
            <rect x="13.5" y="4" width="6.5" height="6.5" rx="1.5" stroke="COLOR" stroke-width="1.8"/>
            <rect x="4" y="13.5" width="6.5" height="6.5" rx="1.5" stroke="COLOR" stroke-width="1.8"/>
            <rect x="13.5" y="13.5" width="6.5" height="6.5" rx="1.5" stroke="COLOR" stroke-width="1.8"/>
        </svg>)";

    case IconType::TwoCapsules:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <rect x="3.5" y="5.5" width="17" height="5" rx="2.5" stroke="COLOR" stroke-width="1.8"/>
            <rect x="3.5" y="13.5" width="17" height="5" rx="2.5" stroke="COLOR" stroke-width="1.8"/>
        </svg>)";

    case IconType::VideoCamera:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <rect x="3.5" y="6.5" width="11" height="11" rx="2" stroke="COLOR" stroke-width="1.8"/>
            <path d="M14.5 10 L20.5 6.5 V17.5 L14.5 14" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
        </svg>)";

    case IconType::User:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <circle cx="12" cy="7.5" r="3.5" stroke="COLOR" stroke-width="1.8"/>
            <path d="M5.5 19.5 C5.5 15.5 8.5 13.5 12 13.5 C15.5 13.5 18.5 15.5 18.5 19.5" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
        </svg>)";
    }

    return QString();
}

QPixmap VectorIcons::getPixmap(IconType type, int size, const QString& color) {
    QString svg = getSvgTemplate(type);
    svg.replace("COLOR", color);

    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QSvgRenderer renderer(svg.toUtf8());
    renderer.render(&painter);

    return pix;
}

QIcon VectorIcons::get(IconType type, int size, const QString& normalColor, const QString& activeColor, const QString& hoverColor) {
    QIcon icon;
    icon.addPixmap(getPixmap(type, size, normalColor), QIcon::Normal, QIcon::Off);
    icon.addPixmap(getPixmap(type, size, hoverColor), QIcon::Active, QIcon::Off);
    icon.addPixmap(getPixmap(type, size, activeColor), QIcon::Normal, QIcon::On);
    icon.addPixmap(getPixmap(type, size, activeColor), QIcon::Active, QIcon::On);
    icon.addPixmap(getPixmap(type, size, activeColor), QIcon::Selected, QIcon::On);
    return icon;
}

} // namespace UI
