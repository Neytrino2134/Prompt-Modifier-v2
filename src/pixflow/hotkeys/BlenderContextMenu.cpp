#include "BlenderContextMenu.h"
#include "HotkeyManager.h"
#include "AssignShortcutDialog.h"

#include <QEvent>
#include <QMouseEvent>
#include <QLabel>
#include <QWidgetAction>
#include <QMessageBox>

namespace QuickCanvas {

namespace {

class MenuRightClickFilter : public QObject {
public:
    MenuRightClickFilter(QObject* parent = nullptr) : QObject(parent) {}

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::RightButton) {
                auto* menu = qobject_cast<QMenu*>(watched);
                if (menu) {
                    QAction* act = menu->actionAt(me->pos());
                    if (act && !act->isSeparator()) {
                        QString cmdId = act->property("commandId").toString();
                        if (cmdId.isEmpty()) {
                            // Find in HotkeyManager by action pointer
                            for (const auto& cmd : HotkeyManager::instance(this).getAllCommands()) {
                                if (cmd.action == act) {
                                    cmdId = cmd.id;
                                    break;
                                }
                            }
                        }

                        if (!cmdId.isEmpty()) {
                            BlenderContextMenu::showForCommand(cmdId, menu->mapToGlobal(me->pos()), menu);
                            return true;
                        }
                    }
                }
            }
        }
        return QObject::eventFilter(watched, event);
    }
};

class WidgetRightClickFilter : public QObject {
public:
    WidgetRightClickFilter(const QString& commandId, QObject* parent = nullptr)
        : QObject(parent), m_commandId(commandId) {}

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::ContextMenu) {
            auto* ce = static_cast<QContextMenuEvent*>(event);
            BlenderContextMenu::showForCommand(m_commandId, ce->globalPos(), qobject_cast<QWidget*>(watched));
            return true;
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QString m_commandId;
};

} // anonymous namespace

BlenderContextMenu::BlenderContextMenu(const QString& commandId, QWidget* parent)
    : QMenu(parent) {
    setStyleSheet(
        "QMenu {"
        "  background-color: #121824;"
        "  border: 1px solid #1E2D4A;"
        "  border-radius: 6px;"
        "  padding: 4px;"
        "  font-family: 'Segoe UI', sans-serif;"
        "  font-size: 12px;"
        "}"
        "QMenu::item {"
        "  background-color: transparent;"
        "  color: #CBD5E1;"
        "  padding: 6px 20px 6px 10px;"
        "  border-radius: 4px;"
        "}"
        "QMenu::item:selected {"
        "  background-color: #1E2D4A;"
        "  color: #38BDF8;"
        "}"
        "QMenu::item:disabled {"
        "  color: #64748B;"
        "}"
        "QMenu::separator {"
        "  height: 1px;"
        "  background: #1E2738;"
        "  margin: 4px 6px;"
        "}"
    );

    populate(commandId);
}

void BlenderContextMenu::populate(const QString& commandId) {
    const auto* cmd = HotkeyManager::instance(this).getCommand(commandId);
    if (!cmd) return;

    // Header label: command name
    auto* headerAction = new QWidgetAction(this);
    auto* headerLabel = new QLabel(QString("<b>%1</b>").arg(cmd->name), this);
    headerLabel->setStyleSheet("color: #38BDF8; padding: 4px 10px 2px 10px; font-size: 11px; background: transparent;");
    headerAction->setDefaultWidget(headerLabel);
    addAction(headerAction);

    addSeparator();

    // 1. Quick Favorites (Add / Remove)
    bool isFav = cmd->isQuickFavorite;
    QString favText = isFav ? "★ Удалить из быстрого избранного" : "☆ Добавить в быстрое избранное (Q)";
    auto* actFav = addAction(favText, [commandId, this]() {
        HotkeyManager::instance(this).toggleQuickFavorite(commandId);
    });
    Q_UNUSED(actFav);

    addSeparator();

    // 2. Assign Shortcut...
    QString assignText = cmd->currentShortcut.isEmpty()
        ? "⌨️ Назначить горячую клавишу..."
        : QString("⌨️ Изменить клавишу (%1)...").arg(cmd->currentShortcut.toString(QKeySequence::NativeText));

    addAction(assignText, [commandId, this]() {
        AssignShortcutDialog dlg(commandId, this->parentWidget());
        dlg.exec();
    });

    // 3. Reset Shortcut (if changed)
    if (cmd->currentShortcut != cmd->defaultShortcut) {
        QString resetText = cmd->defaultShortcut.isEmpty()
            ? "🔄 Сбросить (без клавиши)"
            : QString("🔄 Сбросить по умолч. (%1)").arg(cmd->defaultShortcut.toString(QKeySequence::NativeText));

        addAction(resetText, [commandId, this]() {
            HotkeyManager::instance(this).resetShortcut(commandId);
        });
    }

    // 4. Clear Shortcut (if has shortcut)
    if (!cmd->currentShortcut.isEmpty()) {
        addAction("❌ Удалить горячую клавишу", [commandId, this]() {
            HotkeyManager::instance(this).clearShortcut(commandId);
        });
    }

    addSeparator();

    // 5. Help / Description
    auto* actHelp = addAction("ℹ️ Справка и описание", [cmd, this]() {
        QString desc = cmd->description.isEmpty() ? cmd->name : cmd->description;
        QString sc = cmd->currentShortcut.isEmpty() ? "Не назначена" : cmd->currentShortcut.toString(QKeySequence::NativeText);
        QString def = cmd->defaultShortcut.isEmpty() ? "Отсутствует" : cmd->defaultShortcut.toString(QKeySequence::NativeText);

        QMessageBox::information(this->parentWidget(), cmd->name,
            QString("<b>%1</b> (%2)<br><br>"
                    "<b>Описание:</b> %3<br>"
                    "<b>Текущая клавиша:</b> %4<br>"
                    "<b>По умолчанию:</b> %5")
                .arg(cmd->name, cmd->category, desc, sc, def));
    });
    Q_UNUSED(actHelp);
}

void BlenderContextMenu::showForCommand(const QString& commandId, const QPoint& globalPos, QWidget* parent) {
    auto* menu = new BlenderContextMenu(commandId, parent);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(globalPos);
}

void BlenderContextMenu::attachToWidget(QWidget* widget, const QString& commandId) {
    if (!widget) return;
    widget->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(widget, &QWidget::customContextMenuRequested, widget, [commandId, widget](const QPoint& pos) {
        BlenderContextMenu::showForCommand(commandId, widget->mapToGlobal(pos), widget);
    });
}

void BlenderContextMenu::attachToMenu(QMenu* menu) {
    if (!menu) return;
    menu->installEventFilter(new MenuRightClickFilter(menu));
}

} // namespace QuickCanvas
