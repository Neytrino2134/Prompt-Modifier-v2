#include "app/ShortcutRegistry.h"
#include "HotkeyManager.h"
#include <QSettings>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QDebug>

namespace QuickCanvas {
namespace {QString centralId(const QString& id){return id=="file.quick_favorites"?QString("app.favorites"):"pixflow."+id;}}

HotkeyManager& HotkeyManager::instance(QObject* context) {
    for (QObject* owner = context; owner; owner = owner->parent()) {
        auto* manager = owner->findChild<HotkeyManager*>("pixflowKeymap", Qt::FindDirectChildrenOnly);
        if (manager) return *manager;
    }
    static HotkeyManager inst;
    return inst;
}

HotkeyManager::HotkeyManager(QObject* parent)
    : QObject(parent) {
    connect(&UI::ShortcutRegistry::instance(),&UI::ShortcutRegistry::changed,this,[this]{
        for(auto& command:m_commands){updateActionShortcut(command);emit shortcutChanged(command.id,command.currentShortcut);}
        emit allShortcutsReset();
    });
    m_categoriesOrder = {
        "Инструменты",
        "Файл",
        "Правка",
        "Слой",
        "Выделение",
        "Изображение",
        "Вид",
        "Холст",
        "Глобальные снимки"
    };
}

void HotkeyManager::registerCommand(const QString& id,
                                   const QString& category,
                                   const QString& name,
                                   const QString& description,
                                   const QKeySequence& defaultShortcut,
                                   std::function<void()> callback,
                                   QAction* action,
                                   bool isGlobal,
                                   const QIcon& icon) {
    CommandInfo cmd;
    cmd.id = id;
    cmd.category = category;
    cmd.name = name;
    cmd.description = description;
    cmd.defaultShortcut = defaultShortcut;
    cmd.currentShortcut = defaultShortcut;
    cmd.callback = std::move(callback);
    cmd.action = action;
    cmd.isGlobal = isGlobal;
    cmd.icon = icon;

    if (!m_categoriesOrder.contains(category)) {
        m_categoriesOrder.append(category);
    }

    // Check if there was already custom shortcut or favorite saved in settings
    QSettings s("PromptModifier", "ImageEditor");
    s.beginGroup("Keymap");
    if (s.contains(id + "/shortcut")) {
        QString seqStr = s.value(id + "/shortcut").toString();
        cmd.currentShortcut = QKeySequence(seqStr);
    }
    if (s.contains(id + "/favorite")) {
        cmd.isQuickFavorite = s.value(id + "/favorite").toBool();
    }
    s.endGroup();

    if(!isGlobal || cmd.callback || action)UI::ShortcutRegistry::instance().add(centralId(id),"PixFlow: "+category,name,{defaultShortcut},this,[this,id]{executeCommand(id);});
    m_commands[id] = cmd;

    if (action) {
        updateActionShortcut(m_commands[id]);
    }
}

void HotkeyManager::registerAction(const QString& id,
                                  const QString& category,
                                  const QString& name,
                                  const QString& description,
                                  const QKeySequence& defaultShortcut,
                                  QAction* action,
                                  bool isGlobal) {
    registerCommand(id, category, name, description, defaultShortcut, nullptr, action, isGlobal, action ? action->icon() : QIcon());
}

void HotkeyManager::setCommandAction(const QString& id, QAction* action) {
    if (m_commands.contains(id)) {
        m_commands[id].action = action;
        if (action && !action->icon().isNull()) {
            m_commands[id].icon = action->icon();
        }
        updateActionShortcut(m_commands[id]);
    }
}

void HotkeyManager::setCommandCallback(const QString& id, std::function<void()> callback) {
    if (m_commands.contains(id)) {
        m_commands[id].callback = std::move(callback);
    }
}

bool HotkeyManager::hasCommand(const QString& id) const {
    return m_commands.contains(id);
}

CommandInfo* HotkeyManager::getCommand(const QString& id) {
    auto it = m_commands.find(id);
    if (it != m_commands.end()) return &it.value();
    return nullptr;
}

const CommandInfo* HotkeyManager::getCommand(const QString& id) const {
    auto it = m_commands.find(id);
    if (it != m_commands.end()) return &it.value();
    return nullptr;
}

QList<CommandInfo> HotkeyManager::getAllCommands() const {
    return m_commands.values();
}

QList<CommandInfo> HotkeyManager::getCommandsByCategory(const QString& category) const {
    QList<CommandInfo> res;
    for (const auto& cmd : m_commands) {
        if (cmd.category == category) {
            res.append(cmd);
        }
    }
    return res;
}

QStringList HotkeyManager::getCategories() const {
    return m_categoriesOrder;
}

bool HotkeyManager::setShortcut(const QString& id, const QKeySequence& shortcut) {
    if (!m_commands.contains(id)) return false;

    CommandInfo& cmd = m_commands[id];
    const auto* entry=UI::ShortcutRegistry::instance().command(centralId(id));if(!entry)return false;
    auto keys=entry->keys;
    if(keys.isEmpty())keys.append(shortcut);else keys[0]=shortcut;
    if(!UI::ShortcutRegistry::instance().setKeys(centralId(id),keys))return false;
    cmd.currentShortcut = shortcut;
    updateActionShortcut(cmd);

    // Save to settings
    QSettings s("PromptModifier", "ImageEditor");
    s.beginGroup("Keymap");
    s.setValue(id + "/shortcut", shortcut.toString());
    s.endGroup();

    emit shortcutChanged(id, shortcut);
    return true;
}

void HotkeyManager::resetShortcut(const QString& id) {
    if (!m_commands.contains(id)) return;
    setShortcut(id, m_commands[id].defaultShortcut);
}

void HotkeyManager::clearShortcut(const QString& id) {
    if (!m_commands.contains(id)) return;
    setShortcut(id, QKeySequence());
}

void HotkeyManager::resetAllToDefaults() {
    for (auto it = m_commands.begin(); it != m_commands.end(); ++it) {
        UI::ShortcutRegistry::instance().setKeys(centralId(it.key()),{it.value().defaultShortcut});
        it.value().currentShortcut = it.value().defaultShortcut;
        updateActionShortcut(it.value());
    }

    QSettings s("PromptModifier", "ImageEditor");
    s.remove("Keymap");

    emit allShortcutsReset();
}

void HotkeyManager::setQuickFavorite(const QString& id, bool favorite) {
    if (!m_commands.contains(id)) return;
    UI::ShortcutRegistry::instance().setFavorite(centralId(id),favorite);
    m_commands[id].isQuickFavorite = favorite;

    QSettings s("PromptModifier", "ImageEditor");
    s.beginGroup("Keymap");
    s.setValue(id + "/favorite", favorite);
    s.endGroup();

    emit quickFavoritesChanged();
}

void HotkeyManager::toggleQuickFavorite(const QString& id) {
    if (!m_commands.contains(id)) return;
    setQuickFavorite(id, !m_commands[id].isQuickFavorite);
}

bool HotkeyManager::isQuickFavorite(const QString& id) const {
    if (m_commands.contains(id)) {
        return m_commands[id].isQuickFavorite;
    }
    return false;
}

QList<CommandInfo> HotkeyManager::getQuickFavorites() const {
    QList<CommandInfo> favs;
    for (const auto& cmd : m_commands) {
        if (cmd.isQuickFavorite) {
            favs.append(cmd);
        }
    }
    return favs;
}

bool HotkeyManager::executeCommand(const QString& id) {
    if (!m_commands.contains(id)) return false;

    const auto& cmd = m_commands[id];
    if (cmd.action) {
        cmd.action->trigger();
        return true;
    } else if (cmd.callback) {
        cmd.callback();
        return true;
    }
    return false;
}

QStringList HotkeyManager::findConflicts(const QKeySequence& shortcut, const QString& excludeId) const {
    QStringList conflicts;
    if (shortcut.isEmpty()) return conflicts;

    for (const auto& cmd : m_commands) {
        if (cmd.id != excludeId && !cmd.currentShortcut.isEmpty()) {
            if (cmd.currentShortcut == shortcut) {
                conflicts.append(QString("%1 (%2)").arg(cmd.name, cmd.category));
            }
        }
    }
    return conflicts;
}

void HotkeyManager::loadFromSettings() {
    QSettings s("PromptModifier", "ImageEditor");
    s.beginGroup("Keymap");

    for (auto it = m_commands.begin(); it != m_commands.end(); ++it) {
        QString id = it.key();
        if (s.contains(id + "/shortcut")) {
            it.value().currentShortcut = QKeySequence(s.value(id + "/shortcut").toString());
        }
        if (s.contains(id + "/favorite")) {
            it.value().isQuickFavorite = s.value(id + "/favorite").toBool();
        }
        updateActionShortcut(it.value());
    }

    s.endGroup();
}

void HotkeyManager::saveToSettings() {
    QSettings s("PromptModifier", "ImageEditor");
    s.beginGroup("Keymap");

    for (const auto& cmd : m_commands) {
        s.setValue(cmd.id + "/shortcut", cmd.currentShortcut.toString());
        s.setValue(cmd.id + "/favorite", cmd.isQuickFavorite);
    }

    s.endGroup();
}

bool HotkeyManager::exportToFile(const QString& filePath) const {
    QJsonObject rootObj;
    rootObj["version"] = 1;

    QJsonArray itemsArray;
    for (const auto& cmd : m_commands) {
        QJsonObject cmdObj;
        cmdObj["id"] = cmd.id;
        cmdObj["category"] = cmd.category;
        cmdObj["name"] = cmd.name;
        cmdObj["shortcut"] = cmd.currentShortcut.toString();
        cmdObj["favorite"] = cmd.isQuickFavorite;
        itemsArray.append(cmdObj);
    }
    rootObj["keymap"] = itemsArray;

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.write(QJsonDocument(rootObj).toJson(QJsonDocument::Indented));
    return true;
}

bool HotkeyManager::importFromFile(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return false;

    QJsonObject rootObj = doc.object();
    QJsonArray itemsArray = rootObj["keymap"].toArray();

    for (const auto& val : itemsArray) {
        QJsonObject obj = val.toObject();
        QString id = obj["id"].toString();
        if (m_commands.contains(id)) {
            QString sc = obj["shortcut"].toString();
            UI::ShortcutRegistry::instance().setKeys(centralId(id),{QKeySequence(sc)});
            UI::ShortcutRegistry::instance().setFavorite(centralId(id),obj["favorite"].toBool());
            m_commands[id].currentShortcut = QKeySequence(sc);
            m_commands[id].isQuickFavorite = obj["favorite"].toBool();
            updateActionShortcut(m_commands[id]);
        }
    }

    saveToSettings();
    emit allShortcutsReset();
    return true;
}

void HotkeyManager::updateActionShortcut(CommandInfo& cmd) {
    if(const auto* central=UI::ShortcutRegistry::instance().command(centralId(cmd.id))){cmd.currentShortcut=central->keys.value(0);cmd.isQuickFavorite=central->favorite;}

    if (cmd.action) {
        if (!cmd.isGlobal) {
            UI::ShortcutRegistry::instance().bind(cmd.action,centralId(cmd.id),"PixFlow: "+cmd.category);
            cmd.action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        }
        // Update tooltip with hotkey
        QString tip = cmd.name;
        if (!cmd.currentShortcut.isEmpty()) {
            tip += QString(" (%1)").arg(cmd.currentShortcut.toString(QKeySequence::NativeText));
        }
        cmd.action->setToolTip(tip);
    }
}

} // namespace QuickCanvas
