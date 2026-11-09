#include "VectorIcons.h"
#include <QSvgRenderer>
#include <QPainter>
#include <QHash>

namespace UI {

QString VectorIcons::getSvgTemplate(IconType type) {
    QString body;
    switch (type) {
    case IconType::ModelTerra:
        body=R"(<circle cx="12" cy="12" r="9" fill="COLOR" fill-opacity=".16"/><ellipse cx="12" cy="12" rx="3.8" ry="9"/><path d="M3.2 9.5h17.6M3.2 14.5h17.6"/>)";break;
    case IconType::ModelSol:
        body=R"(<circle cx="12" cy="12" r="4.2" fill="COLOR" fill-opacity=".28"/><path d="M12 2.8v2.4M12 18.8v2.4M2.8 12h2.4M18.8 12h2.4M5.5 5.5l1.7 1.7M16.8 16.8l1.7 1.7M5.5 18.5l1.7-1.7M16.8 7.2l1.7-1.7"/>)";break;
    case IconType::ModelLuna:
        body=R"(<path d="M19.5 14.6A8.2 8.2 0 0 1 9.4 4.5a8.2 8.2 0 1 0 10.1 10.1Z" fill="COLOR" fill-opacity=".22"/><path d="M17.5 3.5v3M16 5h3"/>)";break;
    case IconType::ModelAstra:
        body=R"(<path d="M12 2.5 14.4 9.6 21.5 12l-7.1 2.4L12 21.5 9.6 14.4 2.5 12l7.1-2.4Z" fill="COLOR" fill-opacity=".22"/><circle cx="12" cy="12" r="1.6" fill="COLOR"/>)";break;
    case IconType::ModelGemini:
        body=R"(<path d="M11 3c0 5-3 8.5-8 8.5 5 0 8 3.5 8 8.5 0-5 3-8.5 8-8.5-5 0-8-3.5-8-8.5Z" fill="COLOR" fill-opacity=".22"/><path d="M19 3v3M17.5 4.5h3" stroke-width="1.5"/>)";break;
    case IconType::ModelBanana:
        body=R"svg(<g transform="translate(-1 3.4) scale(.84)"><path d="M4 13c3.5-2 8-2 10 2a5.13 5.13 0 0 1 8 .5"/><path d="M5.15 17.89c5.52-1.52 8.65-6.89 7-12C11.55 4 11.5 2 13 2c3.22 0 5 5.5 5 8 0 6.5-4.2 12-10.49 12C5.11 22 2 22 2 20c0-1.5 1.14-1.55 3.15-2.11Z" fill="COLOR" fill-opacity=".22"/></g><path d="M18.6 1.6l1 2.5 2.5 1-2.5 1-1 2.5-1-2.5-2.5-1 2.5-1Z" fill="COLOR" fill-opacity=".4" stroke-width="1.4"/>)svg";break;
    case IconType::ModelBananaFlash:
        body=R"svg(<g transform="translate(-1 3.4) scale(.84)"><path d="M4 13c3.5-2 8-2 10 2a5.13 5.13 0 0 1 8 .5"/><path d="M5.15 17.89c5.52-1.52 8.65-6.89 7-12C11.55 4 11.5 2 13 2c3.22 0 5 5.5 5 8 0 6.5-4.2 12-10.49 12C5.11 22 2 22 2 20c0-1.5 1.14-1.55 3.15-2.11Z" fill="COLOR" fill-opacity=".22"/></g><g transform="translate(14.6 .4) scale(.4)"><path d="M4 14a1 1 0 0 1-.78-1.63l9.9-10.2a.5.5 0 0 1 .86.46l-1.92 6.02A1 1 0 0 0 13 10h7a1 1 0 0 1 .78 1.63l-9.9 10.2a.5.5 0 0 1-.86-.46l1.92-6.02A1 1 0 0 0 11 14z" fill="COLOR" fill-opacity=".4" stroke-width="3.4"/></g>)svg";break;
    case IconType::ModelFlare:
        body=R"(<path d="M12.5 2.5c.6 3.6-3.6 5-3.6 9 0 1.3.7 2.3 1.6 2.9-.2-1.7.5-3 1.7-4 .5 1.6 2.6 2.4 2.6 5 0 3-2 4.6-4.5 4.6-3.3 0-5.2-2.4-5.2-5.6 0-4.4 4.4-6.4 5.4-11.9Z" fill="COLOR" fill-opacity=".22"/><path d="M16 11.4c2.2 1.4 3.2 3.4 3.2 5.6"/>)";break;
    case IconType::ModelSunburst:
        body=R"(<circle cx="12" cy="12" r="3.4" fill="COLOR" fill-opacity=".28"/><path d="M12 2.5v4.2M12 17.3v4.2M2.5 12h4.2M17.3 12h4.2M5.3 5.3l3 3M15.7 15.7l3 3M5.3 18.7l3-3M15.7 8.3l3-3"/><circle cx="12" cy="12" r="8.2" stroke-opacity=".35" stroke-dasharray="1.2 3.2"/>)";break;
    case IconType::ModelSpeech:
        body=R"(<rect x="8.6" y="2.8" width="6.8" height="12" rx="3.4" fill="COLOR" fill-opacity=".22"/><path d="M5 11.2a7 7 0 0 0 14 0M12 18.2v3M8.6 21.2h6.8"/><path d="M21 8.5v3M3 8.5v3" stroke-opacity=".55"/>)";break;
    case IconType::AspectRatio:
        body=R"(<rect x="3" y="6" width="18" height="12" rx="2"/><path d="M7 10V8h2M17 14v2h-2M7 14v2h2M17 10V8h-2" stroke-width="1.6"/><path d="M3 2.5h4M17 2.5h4M3 21.5h4M17 21.5h4" stroke-opacity=".45"/>)";break;
    case IconType::Resolution:
        body=R"(<rect x="3" y="3" width="18" height="18" rx="2"/><path d="M3 9h18M3 15h18M9 3v18M15 3v18" stroke-opacity=".6" stroke-width="1.3"/><path d="M13 11l4-4M13 7h4v4" stroke-width="1.8"/>)";break;
    case IconType::MediaPlay:body=R"(<path fill="COLOR" stroke="none" d="M7 3l15 9L7 21z"/>)";break;
    case IconType::MediaPause:body=R"(<rect x="5" y="3" width="5" height="18" rx="1" fill="COLOR" stroke="none"/><rect x="14" y="3" width="5" height="18" rx="1" fill="COLOR" stroke="none"/>)";break;
    case IconType::MediaStop:body=R"(<rect x="4" y="4" width="16" height="16" rx="2" fill="COLOR" stroke="none"/>)";break;
    case IconType::MediaVolume:body=R"(<path d="M3 9h4l5-5v16l-5-5H3zM16 8a6 6 0 0 1 0 8M19 4a11 11 0 0 1 0 16"/>)";break;
    case IconType::MediaMusic:body=R"(<path d="M9 17V5l11-2v12M9 8l11-2"/><ellipse cx="6" cy="18" rx="3" ry="2" fill="COLOR"/><ellipse cx="17" cy="16" rx="3" ry="2" fill="COLOR"/>)";break;
    case IconType::MediaPrevious:body=R"(<path d="M5 4v16M20 4L7 12l13 8z"/>)";break;
    case IconType::MediaNext:body=R"(<path d="M19 4v16M4 4l13 8-13 8z"/>)";break;
    case IconType::PalettePicker:
        body =
            R"(<path d="M12 3a9 9 0 1 0 0 18h1a2 2 0 0 0 0-4h-1a2 2 0 0 1 0-4h4a5 5 0 0 0 5-5c0-3-4-5-9-5z"/><circle cx="7" cy="9" r="1" fill="COLOR"/><circle cx="11" cy="6.5" r="1" fill="COLOR"/><circle cx="16" cy="8" r="1" fill="COLOR"/><circle cx="6.5" cy="14" r="1" fill="COLOR"/>)";
        break;
    case IconType::GenerationBolt:
        body = R"(<path fill="COLOR" stroke="none" d="M13.5 2 5 13h6l-1 9L20 10h-6z"/>)";
        break;
    case IconType::HelpQuestion:
        body =
            R"(<circle cx="12" cy="12" r="9"/><path d="M9.5 9a2.6 2.6 0 0 1 5 .7c0 2-2.5 2-2.5 4"/><circle cx="12" cy="17" r=".9" fill="COLOR" stroke="none"/>)";
        break;
    case IconType::SettingsGear:
        body =
            R"(<path d="M18.929 9.130 L19.332 10.421 L21.877 10.436 L21.877 13.564 L19.332 13.579 L18.929 14.870 L18.929 14.870 L18.301 16.068 L20.090 17.878 L17.878 20.090 L16.068 18.301 L14.870 18.929 L14.870 18.929 L13.579 19.332 L13.564 21.877 L10.436 21.877 L10.421 19.332 L9.130 18.929 L9.130 18.929 L7.932 18.301 L6.122 20.090 L3.910 17.878 L5.699 16.068 L5.071 14.870 L5.071 14.870 L4.668 13.579 L2.123 13.564 L2.123 10.436 L4.668 10.421 L5.071 9.130 L5.071 9.130 L5.699 7.932 L3.910 6.122 L6.122 3.910 L7.932 5.699 L9.130 5.071 L9.130 5.071 L10.421 4.668 L10.436 2.123 L13.564 2.123 L13.579 4.668 L14.870 5.071 L14.870 5.071 L16.068 5.699 L17.878 3.910 L20.090 6.122 L18.301 7.932 L18.929 9.130 Z"/><circle cx="12" cy="12" r="3.2"/>)";
        break;
    case IconType::HistoryClock:
        body = R"(<circle cx="12" cy="12" r="9"/><path d="M12 6v6l4 2"/>)";
        break;
    case IconType::QueueDrawerDoc:
        body = R"(<path d="M6 3h9l4 4v14H6zM14 3v5h5M9 12h7M9 16h7"/>)";
        break;
    case IconType::MenuBurger:
        body = R"(<path d="M4 6h16M4 12h16M4 18h16"/>)";
        break;
    case IconType::StatusToggleBars:
        body =
            R"(<path d="M4 6h10M4 12h16M4 18h10"/><circle cx="19" cy="6" r="1.5" fill="COLOR" stroke="none"/>)";
        break;
    case IconType::PushPin:
        body = R"(<path fill="COLOR" stroke="none" d="M7 3h10v2h-1v5l3 4v2h-6v6h-2v-6H5v-2l3-4V5H7z"/>)";
        break;
    case IconType::Copy:
        body = R"(<rect x="8" y="3" width="12" height="14" rx="2"/><path d="M5 7H3v14h13v-2"/>)";
        break;
    case IconType::Save:
        body = R"(<path d="M4 3h13l3 3v15H4zM8 3v6h8V3M8 21v-7h8v7"/>)";
        break;
    case IconType::Folder:
        body = R"(<path d="M3 8V5h6l2 3h10v3M3 8v13h16l3-10H7z"/>)";
        break;
    case IconType::Image:
        body =
            R"(<rect x="3" y="3" width="18" height="18" rx="2"/><circle cx="8" cy="8" r="1.5" fill="COLOR" stroke="none"/><path d="m4 18 5-5 4 4 3-7 5 8"/>)";
        break;
    case IconType::Camera:
        body = R"(<path d="M3 7h5l2-3h4l2 3h5v14H3z"/><circle cx="12" cy="13" r="4"/>)";
        break;
    case IconType::CropPen:
        body = R"(<path d="M3 8V4h4M17 4h4v4M21 17v4h-4M7 21H3v-4M8 16l2-5 7-7 3 3-7 7zM10 11l3 3"/>)";
        break;
    case IconType::TrashCan:
        body = R"(<path d="M4 6h16M9 6V3h6v3M6 6l1 15h10l1-15M10 10v7M14 10v7"/>)";
        break;
    case IconType::Trash:
        body = R"(<path d="M4 6h16M9 6V3h6v3M6 6l1 15h10l1-15M10 10v7M14 10v7"/>)";
        break;
    case IconType::HomeHouse:
        body = R"(<path d="m3 11 9-8 9 8M5 10v11h14V10M9 21v-7h6v7"/>)";
        break;
    case IconType::FullscreenBox:
        body = R"(<path d="M3 9V3h6M15 3h6v6M21 15v6h-6M9 21H3v-6"/>)";
        break;
    case IconType::WinClose:
        body = R"(<path d="m5 5 14 14M19 5 5 19"/>)";
        break;
    case IconType::WinMaximize:
        body = R"(<rect x="4" y="4" width="16" height="16" rx="1"/>)";
        break;
    case IconType::WinMinimize:
        body = R"(<path d="M4 12h16"/>)";
        break;
    case IconType::TerminalConsole:
        body = R"(<rect x="3" y="4" width="18" height="16" rx="2"/><path d="m7 9 3 3-3 3M13 15h4"/>)";
        break;
    case IconType::Cube3D:
        body = R"(<path d="m12 2 9 5v10l-9 5-9-5V7zM3 7l9 5 9-5M12 12v10"/>)";
        break;
    case IconType::NotificationBell:
        body = R"(<path d="M18 8a6 6 0 0 0-12 0c0 7-3 7-3 9h18c0-2-3-2-3-9M10 21h4"/>)";
        break;
    case IconType::LinkChain:
        body=R"(<path d="m9 15 6-6M8 13l-2 2a3 3 0 0 0 4 4l3-3M16 11l2-2a3 3 0 0 0-4-4l-3 3"/>)";break;
    case IconType::ClipboardPaste:
        body=R"(<path d="M8 5H5v16h14V5h-3M9 3h6v4H9zM8 12h8M8 16h6"/>)";break;
    case IconType::NotificationBellCheck:
        body = R"(<path d="M18 8a6 6 0 0 0-12 0c0 7-3 7-3 9h18c0-2-3-2-3-9M10 21h4m-5-10 2 2 4-4"/>)";
        break;
    case IconType::TextFile:
        body = R"(<path d="M6 3h8l4 4v14H6z"/><path d="M14 3v4h4M9 12h6M9 15.5h6M9 19h3.5"/>)";
        break;
    case IconType::SortDate:
        body = R"(<rect x="3" y="5" width="18" height="16" rx="2"/><path d="M3 10h18M8 3v4M16 3v4M8 14h2M14 14h2M8 17.5h2"/>)";
        break;
    case IconType::SortType:
        body = R"(<path d="m12 3 9 5-9 5-9-5zM3 12.5l9 5 9-5M3 17l9 5 9-5"/>)";
        break;
    case IconType::WinSizeCycle:
        body = R"(<rect x="2.5" y="9" width="12" height="9" rx="1.5"/><path d="M7 9V7a1.5 1.5 0 0 1 1.5-1.5h11A1.5 1.5 0 0 1 21 7v7a1.5 1.5 0 0 1-1.5 1.5H14.5"/>)";
        break;
    case IconType::NotificationBellMinus:
        body = R"(<path d="M18 8a6 6 0 0 0-12 0c0 7-3 7-3 9h18c0-2-3-2-3-9M10 21h4M9 11h6"/>)";
        break;
    default:
        break;
    }
    if (!body.isEmpty())
        return QString(
                   R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">%1</svg>)")
            .arg(body);
    switch (type) {
    case IconType::Undo:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg"><path d="M9 4 4 9l5 5M4 9h10a6 6 0 0 1 0 12" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/></svg>)";
    case IconType::Redo:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg"><path d="m15 4 5 5-5 5M20 9H10a6 6 0 0 0 0 12" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/></svg>)";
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

    case IconType::MindArrow:
        // Diagonal arrow: round dot at the start, rounded triangular head
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <circle cx="5.5" cy="18.5" r="2.2" fill="COLOR"/>
            <line x1="5.5" y1="18.5" x2="16" y2="8" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
            <path d="M19.5 4.5 L18.6 12 L12 5.4 Z" fill="COLOR" stroke="COLOR" stroke-width="1.6" stroke-linejoin="round"/>
        </svg>)";

    case IconType::RectangleMark:
        // Hollow rectangle outline, the visual mark of the Rectangle tool
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <rect x="4" y="6" width="16" height="12" rx="2" stroke="COLOR" stroke-width="2" stroke-linejoin="round"/>
        </svg>)";

    case IconType::Copy:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg"><rect x="8" y="8" width="12" height="13" rx="2" stroke="COLOR" stroke-width="1.8"/><path d="M5 16H4a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1h11a1 1 0 0 1 1 1v1" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/></svg>)";
    case IconType::Hand:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg"><path d="M7 12V6a1.5 1.5 0 0 1 3 0v5-7a1.5 1.5 0 0 1 3 0v7-6a1.5 1.5 0 0 1 3 0v6-4a1.5 1.5 0 0 1 3 0v8c0 4-2 6-6 6h-1c-2 0-3-1-4-3l-4-6c-1-2 1-3 2-2l1 2Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round" stroke-linecap="round"/></svg>)";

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
            <line x1="6.5" y1="6.5" x2="17.5" y2="17.5" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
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

    case IconType::HideTools:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <circle cx="12" cy="12" r="8.5" stroke="COLOR" stroke-width="1.8"/>
            <path d="M7.8 12h8.4M13 8.8l3.2 3.2-3.2 3.2" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/></svg>)";
    case IconType::ShowTools:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <circle cx="12" cy="12" r="8.5" stroke="COLOR" stroke-width="1.8"/>
            <path d="M16.2 12H7.8M11 8.8L7.8 12l3.2 3.2" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/></svg>)";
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
        // Smart Guides Magnet Crosshair
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <line x1="12" y1="3" x2="12" y2="21" stroke="COLOR" stroke-width="2.0" stroke-linecap="round" stroke-dasharray="3 3"/>
            <line x1="3" y1="12" x2="21" y2="12" stroke="COLOR" stroke-width="2.0" stroke-linecap="round" stroke-dasharray="3 3"/>
        </svg>)";

    case IconType::SplineWire:
        // Bezier S-curve
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M4 19 C9 19 8 5 12 5 C16 5 15 19 20 19" stroke="COLOR" stroke-width="2.2" stroke-linecap="round"/>
        </svg>)";

    case IconType::StraightWire:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg"><path d="M4 18 L20 6" stroke="COLOR" stroke-width="2.2" stroke-linecap="round"/></svg>)";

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

    case IconType::Minus:
        // Zoom Minus horizontal line
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <line x1="5" y1="12" x2="19" y2="12" stroke="COLOR" stroke-width="2.2" stroke-linecap="round"/>
        </svg>)";

    case IconType::Plus:
        // Zoom Plus cross
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <line x1="12" y1="5" x2="12" y2="19" stroke="COLOR" stroke-width="2.2" stroke-linecap="round"/>
            <line x1="5" y1="12" x2="19" y2="12" stroke="COLOR" stroke-width="2.2" stroke-linecap="round"/>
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

    case IconType::SparkleLogo:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M12 2 L14.5 9.5 L22 12 L14.5 14.5 L12 22 L9.5 14.5 L2 12 L9.5 9.5 Z" fill="COLOR"/>
        </svg>)";

    case IconType::HelpQuestion:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <circle cx="12" cy="12" r="9" stroke="COLOR" stroke-width="1.8"/>
            <path d="M9.5 9 C9.5 7.6 10.6 6.5 12 6.5 C13.4 6.5 14.5 7.6 14.5 9 C14.5 10.5 13 11.2 12 12.5 V13.5" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
            <circle cx="12" cy="16.5" r="1" fill="COLOR"/>
        </svg>)";

    case IconType::ClearCacheBroom:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M19 4 L14 9 M15.5 7.5 L16.5 8.5 M13 10 L6 17 C5 18 5 19.5 6.5 19.5 C8 19.5 9 19 10 18 L17 11 Z" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>
            <path d="M3 21 L7 20" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
        </svg>)";

    case IconType::SettingsGear:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M10.3 4.3 C10.7 2.6 13.3 2.6 13.7 4.3 C14.3 4.8 15.1 5.3 15.9 4.9 C17.4 4 19.2 5.8 18.3 7.3 C18.8 8.1 19.3 8.9 19.8 9.5 C21.5 9.9 21.5 12.5 19.8 12.9 C19.3 13.5 18.8 14.3 18.3 15.1 C19.2 16.6 17.4 18.4 15.9 17.5 C15.1 17.1 14.3 17.6 13.7 18.1 C13.3 19.8 10.7 19.8 10.3 18.1 C9.7 17.6 8.9 17.1 8.1 17.5 C6.6 18.4 4.8 16.6 5.7 15.1 C5.2 14.3 4.7 13.5 4.2 12.9 C2.5 12.5 2.5 9.9 4.2 9.5 C4.7 8.9 5.2 8.1 5.7 7.3 C4.8 5.8 6.6 4 8.1 4.9 C8.9 5.3 9.7 4.8 10.3 4.3 Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
            <circle cx="12" cy="11.2" r="3" stroke="COLOR" stroke-width="1.8"/>
        </svg>)";

    case IconType::MenuBurger:
        // 3 horizontal menu lines
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <line x1="4" y1="6" x2="20" y2="6" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
            <line x1="4" y1="12" x2="20" y2="12" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
            <line x1="4" y1="18" x2="20" y2="18" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
        </svg>)";

    case IconType::StatusToggleBars:
        // Status & Queue tiered toggle bars
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <line x1="4" y1="6" x2="20" y2="6" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
            <line x1="4" y1="12" x2="15" y2="12" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
            <line x1="4" y1="18" x2="10" y2="18" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
        </svg>)";

    case IconType::HistoryClock:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <circle cx="12" cy="12" r="8.5" stroke="COLOR" stroke-width="1.8"/>
            <polyline points="12,7.5 12,12 15.5,14" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>
        </svg>)";

    case IconType::QueueDrawerDoc:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M19.5 14.25 V11.6 C19.5 9.7 18 8.2 16.1 8.2 H14.6 C14 8.2 13.5 7.7 13.5 7.1 V5.6 C13.5 3.7 12 2.2 10.1 2.2 H8.2 M10.5 2.2 H5.6 C5 2.2 4.5 2.7 4.5 3.3 V20.5 C4.5 21.1 5 21.6 5.6 21.6 H18.4 C19 21.6 19.5 21.1 19.5 20.5 V11.2" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>
        </svg>)";

    case IconType::PalettePicker:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M4.1 19.9 C2.8 18.6 2.8 16.5 4.1 15.2 L12.5 6.8 C13.8 5.5 15.9 5.5 17.2 6.8 L18.2 7.8 C19.5 9.1 19.5 11.2 18.2 12.5 L9.8 20.9 C8.5 22.2 6.4 22.2 5.1 20.9 Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
            <circle cx="7" cy="17" r="1.5" fill="COLOR"/>
        </svg>)";

    case IconType::PanelAnimationBg:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <rect x="3.5" y="4.5" width="17" height="15" rx="3" stroke="COLOR" stroke-width="1.8"/>
            <path d="M3.5 10 H20.5 M9 10 V19.5" stroke="COLOR" stroke-width="1.8"/>
        </svg>)";

    case IconType::CursorSkinArrow:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M5 3 L5 19 L9.5 15.3 L12.7 22 L16.2 20.3 L13 13.9 L19 13 Z" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
        </svg>)";

    case IconType::FullscreenBox:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M4 9 V4 H9 M15 4 H20 V9 M20 15 V20 H15 M9 20 H4 V15" stroke="COLOR" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>
        </svg>)";

    case IconType::ReloadArrow:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M16 9.3 H21 V4.3 M3 19.6 V14.6 H8" stroke="COLOR" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>
            <path d="M20.8 14.5 C19.6 18 16.1 20.5 12 20.5 C7 20.5 3 16.5 3 11.5 M3.2 9.5 C4.4 6 7.9 3.5 12 3.5 C17 3.5 21 7.5 21 12.5" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
        </svg>)";

    case IconType::PushPin:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M16 12 V4 H17 V2 H7 V2 H8 V12 L6 14 V16 H11.2 V22 H12.8 V16 H18 V14 Z" fill="COLOR"/>
        </svg>)";

    case IconType::WinMinimize:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <line x1="5" y1="12" x2="19" y2="12" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
        </svg>)";

    case IconType::WinMaximize:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <rect x="5" y="5" width="14" height="14" rx="2" stroke="COLOR" stroke-width="2"/>
        </svg>)";

    case IconType::WinRestore:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <rect x="8" y="4" width="12" height="12" rx="1.5" stroke="COLOR" stroke-width="1.8"/>
            <path d="M4 8 V19 C4 19.6 4.4 20 5 20 H16" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
        </svg>)";

    case IconType::WinClose:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <line x1="6" y1="6" x2="18" y2="18" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
            <line x1="18" y1="6" x2="6" y2="18" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
        </svg>)";

    case IconType::HomeHouse:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M3 11 L12 3 L21 11 M5 9.5 V20 C5 20.6 5.4 21 6 21 H18 C18.6 21 19 20.6 19 20 V9.5" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>
            <path d="M9.5 21 V14 H14.5 V21" stroke="COLOR" stroke-width="1.8" stroke-linejoin="round"/>
        </svg>)";

    case IconType::ResetCanvasLoop:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M16 9.3 H21 V4.3 M3 19.6 V14.6 H8" stroke="COLOR" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>
            <path d="M20.8 14.5 C19.6 18 16.1 20.5 12 20.5 C7 20.5 3 16.5 3 11.5 M3.2 9.5 C4.4 6 7.9 3.5 12 3.5 C17 3.5 21 7.5 21 12.5" stroke="COLOR" stroke-width="2" stroke-linecap="round"/>
        </svg>)";

    case IconType::TrashCan:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M4.5 6.5 H19.5 M9 6.5 V3.5 H15 V6.5" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>
            <path d="M6 6.5 L7.2 19.5 H16.8 L18 6.5" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>
            <line x1="10" y1="10.5" x2="10" y2="15.5" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
            <line x1="14" y1="10.5" x2="14" y2="15.5" stroke="COLOR" stroke-width="1.8" stroke-linecap="round"/>
        </svg>)";

    case IconType::TerminalConsole:
        return R"(<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <rect x="2.5" y="4.5" width="19" height="15" rx="3" stroke="COLOR" stroke-width="1.8"/>
            <path d="M7 9.5 L10.5 12 L7 14.5 M12.5 14.5 H17" stroke="COLOR" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>
        </svg>)";
    }

    return QString();
}

} // namespace UI
