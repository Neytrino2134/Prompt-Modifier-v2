#include "QuickFavoritesPopup.h"
#include "HotkeyManager.h"
#include "BlenderContextMenu.h"

#include <QCursor>
#include <QLabel>
#include <QWidgetAction>
#include <QKeySequence>

namespace QuickCanvas {

QuickFavoritesPopup::QuickFavoritesPopup(QWidget* parent)
    : QMenu(parent) {
    setStyleSheet(
        "QMenu {"
        "  background-color: #0E131F;"
        "  border: 1px solid #1E2D4A;"
        "  border-radius: 8px;"
        "  padding: 6px;"
        "  font-family: 'Segoe UI', sans-serif;"
        "  font-size: 12px;"
        "}"
        "QMenu::item {"
        "  background-color: transparent;"
        "  color: #CBD5E1;"
        "  padding: 6px 24px 6px 12px;"
        "  margin: 1px 0px;"
        "  border-radius: 5px;"
        "}"
        "QMenu::item:selected {"
        "  background-color: #1E2D4A;"
        "  color: #38BDF8;"
        "}"
        "QMenu::separator {"
        "  height: 1px;"
        "  background: #1E2738;"
        "  margin: 4px 6px;"
        "}"
    );

    populate();
    BlenderContextMenu::attachToMenu(this);
}

void QuickFavoritesPopup::populate() {
    clear();

    // Header label
    auto* headerAction = new QWidgetAction(this);
    auto* headerLabel = new QLabel("★ Быстрое избранное (Quick Favorites)", this);
    headerLabel->setStyleSheet("color: #38BDF8; font-weight: bold; padding: 4px 12px 6px 12px; font-size: 11px; background: transparent;");
    headerAction->setDefaultWidget(headerLabel);
    addAction(headerAction);

    addSeparator();

    auto favorites = HotkeyManager::instance(this).getQuickFavorites();

    if (favorites.isEmpty()) {
        auto* emptyAction = new QWidgetAction(this);
        auto* emptyLabel = new QLabel("Нет элементов в избранном.\nНажмите ПКМ на любой инструмент\nили пункт меню для добавления.", this);
        emptyLabel->setStyleSheet("color: #64748B; font-style: italic; padding: 10px 16px; font-size: 11px; line-height: 1.4; background: transparent;");
        emptyAction->setDefaultWidget(emptyLabel);
        addAction(emptyAction);
        return;
    }

    // Group by category or list directly
    QString currentCategory = "";
    for (const auto& cmd : favorites) {
        if (!currentCategory.isEmpty() && cmd.category != currentCategory) {
            addSeparator();
        }
        currentCategory = cmd.category;

        QString itemText = cmd.name;
        if (!cmd.currentShortcut.isEmpty()) {
            itemText += QString("\t%1").arg(cmd.currentShortcut.toString(QKeySequence::NativeText));
        }

        auto* act = addAction(cmd.icon, itemText, [this, cmdId = cmd.id]() {
            HotkeyManager::instance(this).executeCommand(cmdId);
        });
        act->setProperty("commandId", cmd.id);
    }
}

void QuickFavoritesPopup::showAtCursor(QWidget* parent) {
    auto* popup = new QuickFavoritesPopup(parent);
    popup->setAttribute(Qt::WA_DeleteOnClose);
    popup->popup(QCursor::pos());
}

} // namespace QuickCanvas
