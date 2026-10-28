#pragma once
#include <QObject>
#include <QPointer>
#include <QKeySequence>
#include <QMap>
#include <QAction>
#include <QAbstractNativeEventFilter>
#include <functional>
class QWidget; class QKeyEvent;
namespace UI {
struct ShortcutCommand {
    QString id, category, title, description;
    QList<QKeySequence> defaults, keys;
    bool favorite=false, global=false, editable=true;
    QString error;
    struct Target {QPointer<QObject> owner; std::function<void()> run;};
    QList<Target> targets;
};
// One persistent catalog for the canvas, modal tools, actions and system hotkeys.
class ShortcutRegistry : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
public:
    static ShortcutRegistry& instance();
    void install();
    void add(const QString& id,const QString& category,const QString& title,const QList<QKeySequence>& defaults={},QObject* owner=nullptr,std::function<void()> run={},bool global=false);
    void bind(QAction* action,const QString& id,const QString& category);
    void bindWidget(QWidget* widget,const QString& id);
    void discover(QWidget* root);
    const QMap<QString,ShortcutCommand>& commands() const {return m_commands;}
    const ShortcutCommand* command(const QString& id) const;
    QString badge(const QString& id) const;
    QString tooltipShortcut(QWidget* widget,const QString& raw) const;
    QString shortcutForDefault(const QString& scope,const QString& value) const;
    bool setKeys(const QString& id,const QList<QKeySequence>& keys,QString* error=nullptr);
    bool matches(const QString& id,const QKeyEvent* event) const;
    // Key combination from the physical key (virtual key), so letters work on any keyboard layout.
    static QKeySequence normalized(const QKeyEvent* event);
    QKeySequence translate(const QStringList& scopes,const QKeySequence& input,bool* blocked=nullptr) const;
    void setFavorite(const QString& id,bool on);
    void reset();
    QStringList presets() const;
    void savePreset(const QString& name);
    void loadPreset(const QString& name);
    void showFavorites(QWidget* context,const QPoint& position);
    void assign(const QString& id,QWidget* parent);
    QWidget* createEditor(QWidget* parent=nullptr,bool readOnly=false);
signals:
    void changed();
protected:
    bool eventFilter(QObject*,QEvent*) override;
    bool nativeEventFilter(const QByteArray&,void*,qintptr*) override;
private:
    ShortcutRegistry();
    void apply(const QString& id);
    void contextMenu(const QString& id,QWidget*,const QPoint&);
    void invoke(const QString& id,QWidget* context);
    QString widgetId(QWidget*) const;
    QMap<QString,ShortcutCommand> m_commands;
    QMap<QString,QList<QPointer<QAction>>> m_actions;
    QMap<int,QString> m_nativeKeys;
    bool m_installed=false;
    int m_nextNativeId=0x6000;
};
}
