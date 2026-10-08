#pragma once

#include <QObject>
#include <QString>
#include <QKeySequence>
#include <QAction>
#include <QIcon>
#include <QMap>
#include <QList>
#include <functional>
#include <memory>

namespace QuickCanvas {

struct CommandInfo {
    QString id;                 // Unique identifier, e.g. "tool.brush", "file.save"
    QString category;           // e.g. "Инструменты", "Файл", "Правка", "Слой", "Выделение", "Вид", "Холст", "Глобальные снимки"
    QString name;               // e.g. "Кисть (Brush)", "Сохранить"
    QString description;        // Tooltip or detailed description
    QKeySequence defaultShortcut;
    QKeySequence currentShortcut;
    bool isQuickFavorite{false};
    bool isGlobal{false};       // Global OS hotkey
    QAction* action{nullptr};   // Associated QAction if any
    std::function<void()> callback; // Direct callback if action is not used
    QIcon icon;
};

class HotkeyManager : public QObject {
    Q_OBJECT

public:
    static HotkeyManager& instance(QObject* context = nullptr);
    explicit HotkeyManager(QObject* parent = nullptr);
    ~HotkeyManager() override = default;

    // Command registration
    void registerCommand(const QString& id,
                         const QString& category,
                         const QString& name,
                         const QString& description,
                         const QKeySequence& defaultShortcut,
                         std::function<void()> callback = nullptr,
                         QAction* action = nullptr,
                         bool isGlobal = false,
                         const QIcon& icon = QIcon());

    void registerAction(const QString& id,
                        const QString& category,
                        const QString& name,
                        const QString& description,
                        const QKeySequence& defaultShortcut,
                        QAction* action,
                        bool isGlobal = false);

    void setCommandAction(const QString& id, QAction* action);
    void setCommandCallback(const QString& id, std::function<void()> callback);

    // Queries
    bool hasCommand(const QString& id) const;
    CommandInfo* getCommand(const QString& id);
    const CommandInfo* getCommand(const QString& id) const;
    QList<CommandInfo> getAllCommands() const;
    QList<CommandInfo> getCommandsByCategory(const QString& category) const;
    QStringList getCategories() const;

    // Shortcuts modification
    bool setShortcut(const QString& id, const QKeySequence& shortcut);
    void resetShortcut(const QString& id);
    void clearShortcut(const QString& id);
    void resetAllToDefaults();

    // Quick Favorites (Blender-like 'Q' menu)
    void setQuickFavorite(const QString& id, bool favorite);
    void toggleQuickFavorite(const QString& id);
    bool isQuickFavorite(const QString& id) const;
    QList<CommandInfo> getQuickFavorites() const;

    // Execution
    bool executeCommand(const QString& id);

    // Conflict detection
    QStringList findConflicts(const QKeySequence& shortcut, const QString& excludeId = QString()) const;

    // Settings persistence
    void loadFromSettings();
    void saveToSettings();

    // Import / Export JSON
    bool exportToFile(const QString& filePath) const;
    bool importFromFile(const QString& filePath);

signals:
    void shortcutChanged(const QString& id, const QKeySequence& newShortcut);
    void quickFavoritesChanged();
    void allShortcutsReset();

private:
    void updateActionShortcut(CommandInfo& cmd);

    QMap<QString, CommandInfo> m_commands;
    QStringList m_categoriesOrder;
};

} // namespace QuickCanvas
