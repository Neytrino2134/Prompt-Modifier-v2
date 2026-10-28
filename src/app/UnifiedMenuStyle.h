#pragma once
#include "GlassAppearance.h"
#include "PopupMotion.h"
#include "VectorIcons.h"
#include <QApplication>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QActionGroup>
#include <QStyleOptionMenuItem>
#include <QGraphicsDropShadowEffect>
#include <QProxyStyle>
#include <QStyle>
#include <functional>
#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

namespace UI {
// Qt's windows11 style gives popups a QGraphicsDropShadowEffect on every polish
// (also after each style sheet change). An effect renders inside the window, so
// the shadow is cut at the menu bounds: a grey band and square corner bottom-right
// of the rounded surface. Wrap the default style and drop that effect right after
// it is added; all other drawing stays the base style's.
class PopupShadowFreeStyle final : public QProxyStyle {
public:
    using QProxyStyle::QProxyStyle;
    void polish(QWidget* widget) override {
        QProxyStyle::polish(widget);
        const bool popup = qobject_cast<QMenu*>(widget) || (widget->isWindow() && widget->windowType() == Qt::Popup);
        if (popup && qobject_cast<QGraphicsDropShadowEffect*>(widget->graphicsEffect()))
            widget->setGraphicsEffect(nullptr);
    }
    using QProxyStyle::polish;
};
// Every popup, including menus created by libraries, uses the same surface.
class UnifiedMenuStyle final : public QObject {
public:
    static UnifiedMenuStyle& instance() {
        static auto* filter = new UnifiedMenuStyle(qApp);
        return *filter;
    }
    void setSurfaceProvider(std::function<void(QMenu*)> provider) { m_provider = std::move(provider); }
    void setBackdropRefresh(std::function<void(QMenu*)> refresh) { m_refresh = std::move(refresh); }
    static constexpr float radius = 10.0f;
    static constexpr int iconInset = 14, iconSize = 16, iconGap = 14;
    static void paint(QMenu* menu, const QImage& backdrop = {}) {
        QPainter painter(menu);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(menu->rect(),Qt::transparent);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath shape;
        shape.addRoundedRect(QRectF(menu->rect()).adjusted(.5,.5,-.5,-.5),radius,radius);
        const QRect passthrough=menu->property("glassPassthroughRect").toRect();
        if (menu->property("menuGlassEnabled").toBool() && menu->property("glassPassthrough").toBool()) {
            // Live GPU glass shows through the canvas part (see GlassSurfaceEffect::setPassthrough).
            painter.setPen(Qt::NoPen);
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            painter.fillPath(shape,Theme::color(QColor(18,29,46,220)));
            if (passthrough.isValid()) { painter.save(); painter.setClipRect(passthrough); painter.fillPath(shape,QColor(0,0,0,1)); painter.restore(); }
            painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        } else if (!backdrop.isNull()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QBrush(backdrop));
            painter.drawPath(shape);
        } else {
            const bool glass = menu->property("menuGlassEnabled").toBool();
            painter.setBrush(Theme::color(QColor(18,29,46,glass ? 220 : 255)));
            QColor border = GlassAppearance::borderColor;
            border.setAlpha(65);
            painter.setPen(GlassAppearance::borderEnabled ? QPen(border,1) : QPen(Qt::NoPen));
            painter.drawPath(shape);
        }
        const QColor accent=menu->property("menuBorderColor").value<QColor>();
        if(accent.isValid()){
            painter.setBrush(Qt::NoBrush);painter.setPen(QPen(accent,1.5));painter.drawPath(shape);
        }
    }
    static void paintItems(QMenu* menu) {
        QPainter painter(menu);
        const auto actions = menu->actions();
        bool checkable = false;
        int shortcutWidth = 0;
        for (auto* action : actions) {
            checkable |= action->isCheckable();
            shortcutWidth = qMax(shortcutWidth,menu->fontMetrics().horizontalAdvance(action->shortcut().toString(QKeySequence::NativeText)));
        }
        for (auto* action : actions) {
            if (!action->isVisible()) continue;
            if(qobject_cast<QWidgetAction*>(action))continue;
            QStyleOptionMenuItem option;
            option.initFrom(menu);
            option.rect = menu->actionGeometry(action);
            option.menuRect = menu->rect();
            option.font = action->font();
            option.fontMetrics = QFontMetrics(option.font);
            option.text = action->text();
            if (!action->shortcut().isEmpty() && !option.text.contains('\t'))
                option.text += '\t' + action->shortcut().toString(QKeySequence::NativeText);
            QString badge;
            if(option.text.contains('\t')){
                badge=option.text.section('\t',1).remove('[').remove(']');
                option.text=option.text.section('\t',0,0);
            }
            const QIcon menuIcon = action->icon();
            option.icon = QIcon(); // drawn below with equal spacing on both sides
            option.maxIconWidth = 18;
            option.reservedShortcutWidth = shortcutWidth;
            option.menuHasCheckableItems = checkable;
            option.checked = action->isChecked();
            option.checkType = !action->isCheckable() ? QStyleOptionMenuItem::NotCheckable :
                action->actionGroup() && action->actionGroup()->isExclusive() ? QStyleOptionMenuItem::Exclusive : QStyleOptionMenuItem::NonExclusive;
            option.menuItemType = action->isSeparator() ? QStyleOptionMenuItem::Separator :
                action == menu->defaultAction() ? QStyleOptionMenuItem::DefaultItem : QStyleOptionMenuItem::Normal;
            option.state.setFlag(QStyle::State_Enabled,action->isEnabled());
            option.state.setFlag(QStyle::State_Selected,menu->activeAction()==action);
            menu->style()->drawControl(QStyle::CE_MenuItem,&option,&painter,menu);
            if(!menuIcon.isNull()&&!action->isSeparator()){
                const auto mode=option.state.testFlag(QStyle::State_Selected)&&action->isEnabled()?QIcon::Active:action->isEnabled()?QIcon::Normal:QIcon::Disabled;
                menuIcon.paint(&painter,QRect(option.rect.left()+iconInset,option.rect.center().y()-iconSize/2,iconSize,iconSize),Qt::AlignCenter,mode);
            }
            if(action->menu()&&!action->isSeparator()){
                // Open chevron instead of the platform filled arrow.
                painter.save();painter.setRenderHint(QPainter::Antialiasing);
                const qreal cx=option.rect.right()-18,cy=option.rect.center().y();
                painter.setPen(QPen(QColor(action->isEnabled()?"#b4bcc8":"#5d6b7d"),1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
                painter.setBrush(Qt::NoBrush);
                QPolygonF chevron;chevron<<QPointF(cx-2,cy-4)<<QPointF(cx+2,cy)<<QPointF(cx-2,cy+4);
                painter.drawPolyline(chevron);painter.restore();
            }
            if(!badge.isEmpty()){
                painter.save();painter.setRenderHint(QPainter::Antialiasing);
                const int width=option.fontMetrics.horizontalAdvance(badge)+14;
                const QRectF rect(option.rect.right()-width-14,option.rect.center().y()-10,width,20);
                const auto blue=Theme::primary();
                painter.setPen(QPen(blue,1));auto fill=blue;fill.setAlpha(25);painter.setBrush(fill);
                painter.drawRoundedRect(rect,4,4);painter.setFont(option.font);painter.setPen(blue);
                painter.drawText(rect,Qt::AlignCenter,badge);painter.restore();
            }
        }
    }
protected:
    bool eventFilter(QObject* object, QEvent* event) override {
        auto* menu = qobject_cast<QMenu*>(object);
        if (!menu) {
            // Other popups (option panels, catalogs, quick search, connection panel) paint
            // their own rounded surface too: strip the same native shadow and frame.
            auto* popup = qobject_cast<QWidget*>(object);
            if (popup && popup->isWindow() && popup->windowType() == Qt::Popup) {
                if (event->type() == QEvent::Polish && !popup->testAttribute(Qt::WA_WState_Created))
                    popup->setWindowFlag(Qt::NoDropShadowWindowHint, true);
                else if (event->type() == QEvent::Show)
                    removeNativeFrame(popup);
                if (event->type() == QEvent::Polish || event->type() == QEvent::Show)
                    removeStyleShadow(popup);
            }
            return false;
        }
        if (event->type() == QEvent::Polish || event->type() == QEvent::Show) {
            PopupMotion::prepareMenu(menu);
            if (!menu->property("unifiedMenuStyle").toBool()) {
                menu->setProperty("unifiedMenuStyle",true);
                if (!menu->property("menuGlassEnabled").isValid())
                    menu->setProperty("menuGlassEnabled",true);
                menu->setProperty("testPanelGlass",true);
                menu->setProperty("shortcutBadges",true);
                // The native rectangular drop shadow shows as a square corner behind the rounded surface.
                if (!menu->isVisible()) menu->setWindowFlag(Qt::NoDropShadowWindowHint,true);
                menu->setAttribute(Qt::WA_TranslucentBackground);
                menu->setAttribute(Qt::WA_OpaquePaintEvent,false);
                menu->setAutoFillBackground(false);
                flattenEmoji(menu);
                bool hasIcons=false;
                for(auto* action:menu->actions())hasIcons|=!action->icon().isNull();
                const int leftPadding=hasIcons?iconInset+iconSize+iconGap:14;
                menu->setStyleSheet(QStringLiteral(
                    "QMenu { background: transparent; border: none; padding: 6px; color: #dce8f8; font-size: 12px; }"
                    "QMenu::item { padding: 7px 56px 7px %1px; margin: 1px 0; border: none; border-radius: 5px; background: transparent; }"
                    "QMenu::item:selected { background: #007dbd; color: #ffffff; }"
                    "QMenu::item:disabled { color: #708298; }"
                    "QMenu::separator { height: 1px; background: rgba(125,155,192,40); margin: 4px 8px; }").arg(leftPadding));
                menu->setProperty("unifiedMenuSheet",menu->styleSheet());
            }
            const auto sheet = menu->property("unifiedMenuSheet").toString();
            if (menu->styleSheet()!=sheet) menu->setStyleSheet(sheet);
            if (m_provider) m_provider(menu);
            removeStyleShadow(menu);
            if (event->type() == QEvent::Show) {
                removeNativeFrame(menu);
                // Detach a cascading submenu from its parent: small gap on the right.
                // The owner is not always the Qt parent (e.g. the Main Menu reuses menubar submenus).
                QMenu* parent = nullptr;
                for (auto* widget : QApplication::topLevelWidgets())
                    if (auto* candidate = qobject_cast<QMenu*>(widget); candidate && candidate != menu && candidate->isVisible()
                        && candidate->activeAction() && candidate->activeAction()->menu() == menu) { parent = candidate; break; }
                if (!parent) parent = qobject_cast<QMenu*>(menu->parentWidget());
                if (parent && menu->x() >= parent->geometry().center().x() && !menu->property("submenuGap").toBool()) {
                    menu->setProperty("submenuGap",true);
                    menu->move(menu->x() + 16, menu->y());
                }
            }
        } else if (event->type() == QEvent::Paint) {
            // Refresh before painting: a popup can move between canvas ticks.
            if (m_refresh) m_refresh(menu);
            if(menu->property("connectionMenuCustom").toBool())return false;
            paint(menu,menu->property("menuBackdrop").value<QImage>());
            paintItems(menu);
            PopupMotion::paintedMenu(menu);
            return true;
        } else if (event->type() == QEvent::ToolTip) {
            return true; // item names are already visible; no hover tooltips on menu items
        } else if (event->type() == QEvent::Hide) {
            PopupMotion::closingMenu(menu);
            menu->setProperty("menuBackdrop",QImage());
            menu->setProperty("submenuGap",false);
        }
        return false;
    }
private:
    // Colour emoji prefixes in item text become flat monochrome icons.
    static void flattenEmoji(QMenu* menu) {
        struct Rule { const char* word; IconType type; };
        using T = IconType;
        static const Rule rules[] = {
            {"cut",T::CutCircle},{"copy",T::Copy},{"paste",T::ClipboardPaste},{"duplicate",T::Stack},
            {"delete",T::TrashCan},{"удалить",T::TrashCan},{"unpin",T::PushPin},{"pin ",T::PushPin},
            {"edit",T::EditPointer},{"note",T::PromptDoc},{"frame view",T::Crosshair},{"search",T::Search},
            {"export",T::ArchiveBox},{"sync",T::ReloadArrow},{"provider",T::GenerationBolt},{"comfy",T::GenerationBolt},
            {"benchmark",T::GenerationBolt},{"add node",T::Plus},{"all available",T::Plus},{"text",T::LetterT},
            {"image",T::Image},{"media",T::VideoPlay},{"video",T::VideoPlay},{"sequence",T::FilmReel},
            {"character",T::User},{"pose",T::User},{"3d",T::Cube3D},{"procedural",T::Cube3D},{"astronaut",T::Cube3D},
            {"robot",T::Cube3D},{"drone",T::Cube3D},{"translator",T::MoreDots},{"chat",T::LetterA},
            {"script",T::Document},{"batch",T::Stack},{"data reader",T::Eye},{"viewer",T::Eye},{"reader",T::Eye},
            {"analy",T::Eye},{"sanitizer",T::ClearCacheBroom},{"processor",T::Stack},{"processing",T::Stack},
            {"output",T::Image},{"input",T::Image},{"gemini",T::SparkleLogo},{"ai &",T::SparkleLogo},
            {"save",T::Save},{"folder",T::Folder},{"reveal",T::Folder},{"browser",T::LinkChain},
            {"inspector",T::SettingsGear},{"properties",T::SettingsGear}};
        for (auto* action : menu->actions()) {
            if (action->isSeparator()) continue;
            const QString text = action->text();
            int skip = 0;
            while (skip < text.size() && !text[skip].isLetterOrNumber() && text[skip] != '&' && text[skip] != '(') ++skip;
            if (skip == 0 || text.startsWith(QStringLiteral("✓"))) continue;
            const QString plain = text.mid(skip).trimmed();
            action->setText(plain);
            if (!action->icon().isNull()) continue;
            T type = T::GridDots;
            const QString lower = plain.toLower();
            for (const auto& rule : rules)
                if (lower.contains(QLatin1String(rule.word))) { type = rule.type; break; }
            action->setIcon(VectorIcons::get(type,16,"#8fb8d9","#ffffff","#ffffff"));
        }
    }
    // Windows adds its own shadow, border and corner rounding around popups; they show as a grey
    // square behind the painted rounded surface.
    static void removeNativeFrame(QWidget* menu) {
#ifdef Q_OS_WIN
        const auto hwnd = reinterpret_cast<HWND>(menu->winId());
        SetClassLongPtrW(hwnd, GCL_STYLE, GetClassLongPtrW(hwnd, GCL_STYLE) & ~ULONG_PTR(0x00020000)); // CS_DROPSHADOW
        const int corners = 1;               // DWMWCP_DONOTROUND
        const unsigned long noBorder = 0xFFFFFFFE; // DWMWA_COLOR_NONE
        DwmSetWindowAttribute(hwnd, 33, &corners, sizeof(corners));
        DwmSetWindowAttribute(hwnd, 34, &noBorder, sizeof(noBorder));
#else
        Q_UNUSED(menu)
#endif
    }
    // Qt's windows11 style polishes popups with a QGraphicsDropShadowEffect. An
    // effect renders inside the window, so its shadow ends at the menu bounds as a
    // grey square in the corner outside the rounded surface. The surface is ours.
    static void removeStyleShadow(QWidget* popup) {
        if (qobject_cast<QGraphicsDropShadowEffect*>(popup->graphicsEffect()))
            popup->setGraphicsEffect(nullptr);
    }
    explicit UnifiedMenuStyle(QObject* parent) : QObject(parent) { qApp->installEventFilter(this); }
    std::function<void(QMenu*)> m_provider;
    std::function<void(QMenu*)> m_refresh;
};
}
