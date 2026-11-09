#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QIcon>
#include <QPixmap>
#include <QString>

namespace UI {

enum class IconType {
    // Left Tools
    EditPointer,
    CutCircle,
    SelectMarquee,
    RerouteFast,

    // Node palette / Dock
    Search,
    Hand,
    Copy,
    Lines,
    Clock,
    Document,
    PromptDoc,
    Eye,
    EyeOff,
    LetterT,
    Image,
    VideoPlay,
    Stack,
    Camera,
    CropPen,
    FilmReel,
    LetterA,
    MoreDots,
    Cube3D,
    Gamepad,
    ArchiveBox,
    Save,
    Folder,

    // View Controls
    ChevronLeft,
    ChevronRight,
    ChevronDown,
    ChevronUp,
    GridDots,
    Crosshair,
    SplineWire,
    OrthogonalWire,
    StraightWire,
    Trash,
    Minus,
    Plus,

    // Mini dock tabs
    Grid2x2,
    TwoCapsules,
    VideoCamera,
    User,

    // Header & Window Icons
    NotificationBell,
    SparkleLogo,
    HelpQuestion,
    ClearCacheBroom,
    SettingsGear,
    MenuBurger,
    StatusToggleBars,
    HistoryClock,
    QueueDrawerDoc,
    PalettePicker,
    PanelAnimationBg,
    CursorSkinArrow,
    FullscreenBox,
    ReloadArrow,
    PushPin,
    WinMinimize,
    WinMaximize,
    WinRestore,
    WinClose,
    HomeHouse,
    ResetCanvasLoop,
    TrashCan,
    Undo,
    Redo,
    GenerationBolt,
    TerminalConsole,
    MediaPlay,MediaPause,MediaStop,MediaVolume,MediaMusic,MediaPrevious,MediaNext,
    NotificationBellCheck,NotificationBellMinus,LinkChain,ClipboardPaste,
    ModelTerra, ModelSol, ModelLuna, ModelAstra, ModelGemini, ModelBanana,
    ModelFlare, ModelSunburst, ModelSpeech, ModelBananaFlash,
    TextFile, SortDate, SortType, WinSizeCycle, HideTools, ShowTools,
    AspectRatio, Resolution,
    // Hand-drawn on an 11x11 pixel grid: use at 11x11 without scaling so the 1px strokes stay sharp.
    PxGrid, PxCapsules, PxSearch, PxVideo, PxUser, PxEye, PxEyeOff, PxChevronDown, PxChevronUp,
    MindArrow, RectangleMark
};

inline IconType modelIcon(const QString& id, IconType fallback = IconType::Document) {
    if (id.contains("transcribe") || id.contains("whisper")) return IconType::ModelSpeech;
    if (id.contains("terra")) return IconType::ModelTerra;
    if (id.contains("sol")) return IconType::ModelSol;
    if (id.contains("luna")) return IconType::ModelLuna;
    if (id.contains("astra")) return IconType::ModelAstra;
    if (id.contains("sunburst")) return IconType::ModelSunburst;
    if (id.contains("flare")) return IconType::ModelFlare;
    if (id.startsWith("gpt-image")) return IconType::Image;
    if (id.startsWith("gemini-") && (id.contains("image") || id.contains("banana")))
        return id.contains("flash") ? IconType::ModelBananaFlash : IconType::ModelBanana;
    if (id.startsWith("gemini-")) return IconType::ModelGemini;
    return fallback;
}

class VectorIcons {
public:
    static QIcon get(IconType type, int size = 20, const QString& normalColor = "#94a3b8", const QString& activeColor = "#ffffff", const QString& hoverColor = "#e2e8f0");
    static QPixmap getPixmap(IconType type, int size = 20, const QString& color = "#94a3b8");
    static QString getSvgTemplate(IconType type);
    static bool usesSecondaryAccent(const QIcon& icon);
    static void refreshThemeIcons();
    // Re-renders a pixmap made by getPixmap() in the current theme; other pixmaps are returned unchanged.
    static QPixmap retheme(const QPixmap& pixmap);
};

} // namespace UI
