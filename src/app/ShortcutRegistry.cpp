#include "ShortcutRegistry.h"
#include "DialogChrome.h"
#include "CollapsibleSection.h"
#include <QScrollArea>
#include <memory>
#include <QApplication>
#include <QWidget>
#include <QAbstractButton>
#include <QMenu>
#include <QMenuBar>
#include <QShortcut>
#include <QKeyEvent>
#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QKeySequenceEdit>
#include <QTableWidget>
#include <QHeaderView>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QComboBox>
#include <QCheckBox>
#include <QLabel>
#include <QDialog>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QInputDialog>
#include <QSettings>
#include <QTimer>
#include <QRegularExpression>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#ifdef _WIN32
#include <windows.h>
#endif
namespace UI {
namespace {
QString clean(QString text){text.remove('&');text.remove(QRegularExpression("\\s*\\([^)]*\\)\\s*$"));return text.trimmed();}
QStringList serialized(const QList<QKeySequence>& keys){QStringList result;for(const auto& key:keys)if(!key.isEmpty())result<<key.toString(QKeySequence::PortableText);return result;}
QList<QKeySequence> sequences(const QStringList& values){QList<QKeySequence> result;for(const auto& v:values){QKeySequence key(v,QKeySequence::PortableText);if(!key.isEmpty()&&!result.contains(key))result<<key;}return result;}
bool editorObject(QObject* object){for(auto* p=object;p;p=p->parent())if(p->property("shortcutEditor").toBool())return true;return false;}
QWidget* contextWindow(QObject* object){auto* w=qobject_cast<QWidget*>(object);if(!w && object)w=qobject_cast<QWidget*>(object->parent());while(w && qobject_cast<QMenu*>(w) && w->parentWidget())w=w->parentWidget();return w?w->window():nullptr;}
bool typing(QWidget* w){return qobject_cast<QLineEdit*>(w)||qobject_cast<QTextEdit*>(w)||qobject_cast<QPlainTextEdit*>(w)||qobject_cast<QKeySequenceEdit*>(w);}
}
ShortcutRegistry& ShortcutRegistry::instance(){static auto* registry=new ShortcutRegistry;return *registry;}
ShortcutRegistry::ShortcutRegistry():QObject(qApp){}
void ShortcutRegistry::install(){if(m_installed)return;add("app.favorites","Общие","Quick Favorites",{QKeySequence("Q")});m_installed=true;qApp->installEventFilter(this);qApp->installNativeEventFilter(this);}
const ShortcutCommand* ShortcutRegistry::command(const QString& id)const{auto it=m_commands.constFind(id);return it==m_commands.cend()?nullptr:&it.value();}
void ShortcutRegistry::add(const QString& id,const QString& category,const QString& title,const QList<QKeySequence>& defaults,QObject* owner,std::function<void()> run,bool global){
    if(!m_commands.contains(id)){
        ShortcutCommand c;c.id=id;c.category=category;c.title=clean(title);c.defaults=defaults;c.keys=defaults;c.global=global;
        QSettings s("PromptModifier2","PromptModifierApp");const QString path="shortcuts/bindings/"+id;
        if(s.contains(path))c.keys=sequences(s.value(path).toStringList());c.favorite=s.value("shortcuts/favorites/"+id,false).toBool();m_commands.insert(id,c);
    }
    if(owner && run){auto& targets=m_commands[id].targets;for(auto it=targets.begin();it!=targets.end();)if(!it->owner || it->owner==owner)it=targets.erase(it);else ++it;targets.append({owner,std::move(run)});}
    apply(id);
}
void ShortcutRegistry::bind(QAction* action,const QString& id,const QString& category){
    if(!action || action->isSeparator())return;
    const bool first=!action->property("shortcutCommand").isValid();
    if(first && category=="App::MainWindow" && action->shortcut()==QKeySequence("F12"))action->setShortcuts({QKeySequence("F12"),QKeySequence("Ctrl+`")});
    QString unified=id;
    if(category=="App::MainWindow"&&!action->shortcut().isEmpty())for(const auto& c:m_commands)if(c.category=="Холст"&&c.defaults.contains(action->shortcut())){unified=c.id;break;}
    action->setProperty("shortcutCommand",unified);
    if(first){add(unified,category,action->text(),action->shortcuts(),action,[guard=QPointer<QAction>(action)]{if(guard&&guard->isEnabled()){if(guard->menu())guard->menu()->popup(QCursor::pos());else guard->trigger();}});m_actions[unified].append(action);}
    apply(unified);
}
void ShortcutRegistry::bindWidget(QWidget* widget,const QString& id){if(widget)widget->setProperty("shortcutCommand",id);}
void ShortcutRegistry::apply(const QString& id){
    auto& c=m_commands[id];for(auto a:m_actions.value(id))if(a){a->setShortcuts(c.keys);a->setToolTip(c.title+(badge(id).isEmpty()?QString():" ["+badge(id)+"]"));}
#ifdef _WIN32
    for(auto it=m_nativeKeys.begin();it!=m_nativeKeys.end();)if(it.value()==id){UnregisterHotKey(nullptr,it.key());it=m_nativeKeys.erase(it);}else ++it;
    c.error.clear();
    if(c.global&&!qApp->arguments().contains("--smoke-test"))for(const auto& key:c.keys){
        if(key.count()!=1){c.error="Глобальная клавиша должна быть одним сочетанием";continue;}
        const auto combination=key[0];const auto mods=combination.keyboardModifiers();int vk=combination.key();
        if(vk>=Qt::Key_F1&&vk<=Qt::Key_F24)vk=VK_F1+vk-Qt::Key_F1;
        else if(vk==Qt::Key_Print)vk=VK_SNAPSHOT;
        else if(vk==Qt::Key_Space)vk=VK_SPACE;
        else if(vk==Qt::Key_Escape)vk=VK_ESCAPE;
        else if(vk==Qt::Key_Return)vk=VK_RETURN;
        else if(vk==Qt::Key_Tab)vk=VK_TAB;
        else if(vk<32||vk>126){c.error="Эта клавиша не поддерживается глобально";continue;}
        const UINT flags=MOD_NOREPEAT|((mods&Qt::ControlModifier)?MOD_CONTROL:0)|((mods&Qt::AltModifier)?MOD_ALT:0)|((mods&Qt::ShiftModifier)?MOD_SHIFT:0)|((mods&Qt::MetaModifier)?MOD_WIN:0);
        const int nativeId=m_nextNativeId++;if(RegisterHotKey(nullptr,nativeId,flags,vk))m_nativeKeys[nativeId]=id;else c.error="Сочетание занято Windows или другим приложением";
    }
#endif
}
QString ShortcutRegistry::badge(const QString& id)const{QStringList values;if(const auto* c=command(id))for(const auto& key:c->keys)values<<key.toString(QKeySequence::NativeText);return values.join(" / ");}
QKeySequence ShortcutRegistry::normalized(const QKeyEvent* event){
    const auto vk=event->nativeVirtualKey();
    if((vk>=0x41&&vk<=0x5a)||(vk>=0x30&&vk<=0x39)){
        const int key=vk>=0x41?int(Qt::Key_A+vk-0x41):int(Qt::Key_0+vk-0x30);
        return QKeySequence(QKeyCombination(event->modifiers(),Qt::Key(key)));
    }
    return QKeySequence(event->keyCombination());
}
bool ShortcutRegistry::matches(const QString& id,const QKeyEvent* event)const{const auto* c=command(id);return c&&(c->keys.contains(QKeySequence(event->keyCombination()))||c->keys.contains(normalized(event)));}
QKeySequence ShortcutRegistry::translate(const QStringList& scopes,const QKeySequence& input,bool* blocked)const{
    if(blocked)*blocked=false;
    for(const auto& scope:scopes)for(const auto& c:m_commands)if(c.category==scope&&c.keys.contains(input)&&!c.defaults.isEmpty())return c.defaults.first();
    for(const auto& scope:scopes)for(const auto& c:m_commands)if(c.category==scope&&c.defaults.contains(input)&&!c.keys.contains(input)){if(blocked)*blocked=true;return {};}
    return input;
}
QString ShortcutRegistry::shortcutForDefault(const QString& scope,const QString& value)const{QKeySequence original(value);for(const auto& c:m_commands)if(c.category==scope&&c.defaults.contains(original))return badge(c.id);return value;}
QString ShortcutRegistry::tooltipShortcut(QWidget* widget,const QString& raw)const{
    if(widget && widget->property("shortcutCommand").isValid())return badge(widget->property("shortcutCommand").toString());
    return raw;
}
bool ShortcutRegistry::setKeys(const QString& id,const QList<QKeySequence>& keys,QString* error){
    if(!m_commands.contains(id))return false;auto& c=m_commands[id];
    QList<QKeySequence> unique;for(const auto& key:keys)if(!key.isEmpty()&&!unique.contains(key))unique<<key;
    if(c.global)for(const auto& key:unique)if(key.count()!=1){if(error)*error="Глобальные клавиши не поддерживают последовательности";return false;}
    for(const auto& other:m_commands)if(other.id!=id&&(other.category==c.category||(other.category.startsWith("PixFlow:")&&c.category.startsWith("PixFlow:"))||(QStringList{"Холст","App::MainWindow","Общие","Windows"}.contains(other.category)&&QStringList{"Холст","App::MainWindow","Общие","Windows"}.contains(c.category))))for(const auto& key:unique)if(other.keys.contains(key)){if(error)*error="Сочетание уже назначено: "+other.title;return false;}
    c.keys=unique;QSettings("PromptModifier2","PromptModifierApp").setValue("shortcuts/bindings/"+id,serialized(unique));apply(id);emit changed();return true;
}
void ShortcutRegistry::setFavorite(const QString& id,bool on){if(!m_commands.contains(id))return;m_commands[id].favorite=on;QSettings("PromptModifier2","PromptModifierApp").setValue("shortcuts/favorites/"+id,on);emit changed();}
void ShortcutRegistry::reset(){QSettings s("PromptModifier2","PromptModifierApp");s.remove("shortcuts/bindings");s.remove("shortcuts/favorites");for(auto& c:m_commands){c.keys=c.defaults;c.favorite=false;apply(c.id);}emit changed();}
QStringList ShortcutRegistry::presets()const{QSettings s("PromptModifier2","PromptModifierApp");s.beginGroup("shortcuts/presets");return s.childKeys();}
void ShortcutRegistry::savePreset(const QString& name){if(name.trimmed().isEmpty())return;QJsonObject root;QSettings stored("PromptModifier2","PromptModifierApp");stored.beginGroup("shortcuts/bindings");const auto storedIds=stored.allKeys();for(const auto& id:storedIds){QJsonArray values;for(const auto& value:stored.value(id).toStringList())values.append(value);QSettings favorites("PromptModifier2","PromptModifierApp");root[id]=QJsonObject{{"keys",values},{"favorite",favorites.value("shortcuts/favorites/"+id,false).toBool()}};}stored.endGroup();for(const auto& c:m_commands){QJsonArray values;for(const auto& v:serialized(c.keys))values.append(v);root[c.id]=QJsonObject{{"keys",values},{"favorite",c.favorite}};}QSettings("PromptModifier2","PromptModifierApp").setValue("shortcuts/presets/"+name,QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact)));emit changed();}
void ShortcutRegistry::loadPreset(const QString& name){QSettings s("PromptModifier2","PromptModifierApp");const auto root=QJsonDocument::fromJson(s.value("shortcuts/presets/"+name).toString().toUtf8()).object();if(root.isEmpty())return;s.remove("shortcuts/bindings");s.remove("shortcuts/favorites");for(auto it=root.begin();it!=root.end();++it){const auto obj=it.value().toObject();QStringList values;for(const auto& value:obj["keys"].toArray())values<<value.toString();s.setValue("shortcuts/bindings/"+it.key(),values);s.setValue("shortcuts/favorites/"+it.key(),obj["favorite"].toBool());}for(auto& c:m_commands){const auto obj=root[c.id].toObject();QStringList keys;for(const auto& v:obj["keys"].toArray())keys<<v.toString();c.keys=root.contains(c.id)?sequences(keys):c.defaults;c.favorite=obj["favorite"].toBool();s.setValue("shortcuts/bindings/"+c.id,serialized(c.keys));s.setValue("shortcuts/favorites/"+c.id,c.favorite);apply(c.id);}emit changed();}
void ShortcutRegistry::invoke(const QString& id,QWidget* context){const auto* c=command(id);if(!c)return;auto targets=c->targets;for(auto it=targets.crbegin();it!=targets.crend();++it)if(it->owner){auto* w=qobject_cast<QWidget*>(it->owner.data());if(!w)w=qobject_cast<QWidget*>(it->owner->parent());if(c->global||!context||!w||contextWindow(it->owner)==contextWindow(context)){it->run();return;}}}
void ShortcutRegistry::showFavorites(QWidget* context,const QPoint& position){auto* menu=new QMenu(context);menu->setAttribute(Qt::WA_DeleteOnClose);menu->setProperty("shortcutEditor",true);for(const auto& c:m_commands)if(c.favorite){auto* action=menu->addAction(c.title+(badge(c.id).isEmpty()?QString():"\t"+badge(c.id)));bool available=false;for(const auto& t:c.targets)if(t.owner){auto* w=qobject_cast<QWidget*>(t.owner.data());if(!w)w=qobject_cast<QWidget*>(t.owner->parent());if(!w||!context||contextWindow(t.owner)==contextWindow(context))available=true;}action->setEnabled(available);connect(action,&QAction::triggered,menu,[this,id=c.id,context]{invoke(id,context);});}if(menu->actions().isEmpty()){auto* a=menu->addAction("Добавьте команды через правый клик");a->setEnabled(false);}menu->popup(position);}
void ShortcutRegistry::assign(const QString& id,QWidget* parent){
    const auto* c=command(id);if(!c)return;
    QDialog dialog(parent);dialog.setObjectName("AssignShortcutDialog");dialog.setProperty("shortcutEditor",true);
    dialog.setWindowTitle("Назначить горячие клавиши");dialog.setMinimumWidth(520);
    auto* root=new QVBoxLayout(&dialog);root->setContentsMargins(0,0,0,0);root->setSpacing(0);
    auto* body=new QWidget(&dialog);auto* layout=new QVBoxLayout(body);layout->setContentsMargins(18,16,18,12);layout->setSpacing(12);
    auto* title=new QLabel(c->title,body);title->setWordWrap(true);layout->addWidget(title);
    QList<QKeySequenceEdit*> edits;
    const QStringList labels={"Основное сочетание","Дополнительное сочетание 1","Дополнительное сочетание 2"};
    for(int i=0;i<3;++i){
        auto* row=new QHBoxLayout;row->addWidget(new QLabel(labels[i],body),1);
        auto* edit=new QKeySequenceEdit(c->keys.value(i),body);edit->setMaximumSequenceLength(1);edit->setMinimumWidth(210);edit->setFixedHeight(40);edit->setAttribute(Qt::WA_StyledBackground);
        if(auto* input=edit->findChild<QLineEdit*>())input->setPlaceholderText("Нажмите сочетание");
        row->addWidget(edit,1);layout->addLayout(row);edits<<edit;
    }
    auto* error=new QLabel(body);error->setWordWrap(true);error->setStyleSheet("color:#ff7777");layout->addWidget(error);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel|QDialogButtonBox::Reset,body);
    buttons->button(QDialogButtonBox::Save)->setText("Сохранить");buttons->button(QDialogButtonBox::Cancel)->setText("Отмена");buttons->button(QDialogButtonBox::Reset)->setText("По умолчанию");
    Design::role(buttons->button(QDialogButtonBox::Save),"primary");layout->addWidget(buttons);root->addWidget(body,1);
    installDialogChrome(&dialog,root);Design::applyDialog(&dialog);
    for(auto* button:buttons->buttons()) {
        button->ensurePolished();
        const int width=qMax(112,button->fontMetrics().horizontalAdvance(button->text())+button->iconSize().width()+38);
        button->setMinimumWidth(width);button->setFixedHeight(38);
        button->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);
    }
    dialog.setStyleSheet(dialog.styleSheet()+
        " QKeySequenceEdit {background:#0b1420;border:1px solid #304962;border-radius:7px;padding:2px;}"
        " QKeySequenceEdit[shortcutFocused=\"true\"] {background:#112c42;border:1px solid #25baf0;}"
        " QKeySequenceEdit QLineEdit {border:0;background:transparent;padding:5px 8px;color:#e2ecfa;selection-background-color:#007dbd;}");
    auto highlight=[edits](QWidget* focus) {
        for(auto* edit:edits) {
            const bool active=focus && (focus==edit || edit->isAncestorOf(focus));
            if(edit->property("shortcutFocused").isValid() && edit->property("shortcutFocused").toBool()==active)continue;
            edit->setProperty("shortcutFocused",active);edit->style()->unpolish(edit);edit->style()->polish(edit);edit->update();
        }
    };
    connect(qApp,&QApplication::focusChanged,&dialog,[highlight](QWidget*,QWidget* focus){highlight(focus);});
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons->button(QDialogButtonBox::Reset),&QPushButton::clicked,&dialog,[=]{for(int i=0;i<edits.size();++i)edits[i]->setKeySequence(c->defaults.value(i));});
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{QList<QKeySequence> keys;for(auto* edit:edits)keys<<edit->keySequence();QString message;if(setKeys(id,keys,&message))dialog.accept();else error->setText(message);});
    edits.first()->setFocus();highlight(edits.first());dialog.exec();
}
void ShortcutRegistry::contextMenu(const QString& id,QWidget* widget,const QPoint& position){const auto* c=command(id);if(!c)return;QMenu menu(widget);menu.setProperty("shortcutEditor",true);menu.addAction("Назначить горячие клавиши…",[this,id,widget]{assign(id,widget);});menu.addAction(c->favorite?"Убрать из Quick Favorites":"Добавить в Quick Favorites",[this,id,on=!c->favorite]{setFavorite(id,on);});menu.exec(position);}
QString ShortcutRegistry::widgetId(QWidget* widget)const{QString path=QString::fromLatin1(widget->window()->metaObject()->className());QString label=widget->objectName();if(label.isEmpty()){auto* b=qobject_cast<QAbstractButton*>(widget);label=b?b->text():QString();if(label.isEmpty())label=widget->toolTip().section('\n',0,0);}return "button/"+path+"/"+clean(label);}
void ShortcutRegistry::discover(QWidget* root){
    if(!root||editorObject(root))return;
    const QString scope=QString::fromLatin1(contextWindow(root)->metaObject()->className());
    const QString legacyPrefix=QString::fromLatin1(root->metaObject()->className())+".";
    const auto ids=m_commands.keys();for(const auto& id:ids)if(id.startsWith(legacyPrefix)&&!m_commands[id].defaults.isEmpty()) {
        const auto original=m_commands[id].defaults.first();add(id,m_commands[id].category,m_commands[id].title,m_commands[id].defaults,root,[guard=QPointer<QWidget>(root),original]{if(!guard)return;guard->setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,original[0].key(),original[0].keyboardModifiers());QApplication::sendEvent(guard,&key);guard->setProperty("shortcutBypass",false);});
    }

    QList<QMenu*> menus=root->findChildren<QMenu*>();if(auto* menu=qobject_cast<QMenu*>(root))menus.prepend(menu);
    for(auto* menu:menus){if(editorObject(menu))continue;QString path=clean(menu->title());for(auto* p=menu->parent();p;p=p->parent())if(auto* pm=qobject_cast<QMenu*>(p))path=clean(pm->title())+"/"+path;for(auto* action:menu->actions())if(!action->isSeparator()&&!action->property("shortcutCommand").isValid())bind(action,"menu/"+scope+"/"+path+"/"+clean(action->text()),scope);}
    for(auto* button:root->findChildren<QAbstractButton*>()){
        if(editorObject(button)||button->property("shortcutCommand").isValid())continue;
        const auto id=widgetId(button);QString title=clean(button->toolTip().section('\n',0,0));if(title.isEmpty())title=clean(button->text());if(title.isEmpty())title=button->objectName();if(title.isEmpty())continue;
        QString shared;
        const auto match=QRegularExpression("[\\(\\[]([^()\\[\\]]*)[\\)\\]]").match(button->toolTip());
        if(match.hasMatch()){const auto shortcutText=match.captured(1).split('/').first().trimmed();const QKeySequence hint(shortcutText);for(const auto& c:m_commands)if(!hint.isEmpty()&&c.defaults.contains(hint)&&((scope=="App::MainWindow"&&(c.category=="Холст"||c.category==scope||c.category=="Windows"))||c.category==scope)){shared=c.id;break;}}
        if(!shared.isEmpty()){bindWidget(button,shared);continue;}
        add(id,scope,title,{},button,[guard=QPointer<QAbstractButton>(button)]{if(guard&&guard->isEnabled()){if(auto* menuButton=qobject_cast<QPushButton*>(guard.data());menuButton && menuButton->menu())menuButton->showMenu();else guard->click();}});bindWidget(button,id);
    }
}
bool ShortcutRegistry::eventFilter(QObject* object,QEvent* event){
    auto* widget=qobject_cast<QWidget*>(object);if(!widget||editorObject(widget))return false;
    if(event->type()==QEvent::Show){QTimer::singleShot(0,widget,[this,guard=QPointer<QWidget>(widget)]{if(guard)discover(guard);});}
    if(event->type()==QEvent::MouseButtonPress && static_cast<QMouseEvent*>(event)->button()==Qt::RightButton){
        QString id=widget->property("shortcutCommand").toString();auto* mouse=static_cast<QMouseEvent*>(event);
        if(auto* menu=qobject_cast<QMenu*>(widget)){if(auto* action=menu->actionAt(mouse->position().toPoint()))id=action->property("shortcutCommand").toString();}
        if(auto* bar=qobject_cast<QMenuBar*>(widget)){if(auto* action=bar->actionAt(mouse->position().toPoint())){if(!action->property("shortcutCommand").isValid())bind(action,"menu/"+QString::fromLatin1(bar->window()->metaObject()->className())+"/"+clean(action->text()),QString::fromLatin1(bar->window()->metaObject()->className()));id=action->property("shortcutCommand").toString();}}
        if(!id.isEmpty()){contextMenu(id,widget,mouse->globalPosition().toPoint());return true;}
    }
    if(event->type()==QEvent::ContextMenu&&!widget->property("shortcutCommand").toString().isEmpty())return true;
    if((event->type()==QEvent::KeyPress||event->type()==QEvent::ShortcutOverride)&&!typing(widget)&&!widget->property("shortcutBypass").toBool()&&!widget->property("shortcutTextEditing").toBool()){
        auto* key=static_cast<QKeyEvent*>(event);if(matches("app.favorites",key) && !widget->property("suppressQuickFavorites").toBool()){
            key->accept();if(event->type()==QEvent::KeyPress)showFavorites(widget,QCursor::pos());return true;
        }
        for(const auto& c:m_commands)if(c.id.startsWith("button/")&&c.keys.contains(normalized(key))){for(const auto& t:c.targets)if(auto* owner=qobject_cast<QWidget*>(t.owner.data());owner&&owner->window()==widget->window()&&owner->isVisible()&&owner->isEnabled()){key->accept();if(event->type()==QEvent::KeyPress)t.run();return true;}}
    }
    return false;
}
bool ShortcutRegistry::nativeEventFilter(const QByteArray& eventType,void* message,qintptr* result){
#ifdef _WIN32
    if(!message || (eventType!="windows_generic_MSG" && eventType!="windows_dispatcher_MSG"))return false;
    auto* msg=static_cast<MSG*>(message);
    if(msg->message==WM_HOTKEY&&m_nativeKeys.contains(int(msg->wParam))){
        const auto id=m_nativeKeys.value(int(msg->wParam));
        QTimer::singleShot(0,this,[this,id]{invoke(id,nullptr);});
        // Qt's thread-message dispatcher calls native filters without a result pointer.
        if(result)*result=0;
        return true;
    }
#endif
    return false;
}
QWidget* ShortcutRegistry::createEditor(QWidget* parent,bool readOnly){
    auto* page=new QWidget(parent);page->setProperty("shortcutEditor",true);page->setObjectName("shortcutSettings");auto* layout=new QVBoxLayout(page);
    auto* top=new QHBoxLayout;auto* search=new QLineEdit;search->setPlaceholderText("Поиск команды, категории или сочетания…");top->addWidget(search,1);
    auto* favorites=new QCheckBox("Quick Favorites");top->addWidget(favorites);layout->addLayout(top);
    auto* scroll=new QScrollArea(page);scroll->setObjectName("shortcutSections");scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* host=new QWidget;host->setObjectName("shortcutSectionsHost");host->setStyleSheet("QWidget#shortcutSectionsHost {background:transparent;}");auto* hostLayout=new QVBoxLayout(host);hostLayout->setContentsMargins(0,0,6,0);hostLayout->setSpacing(10);scroll->setWidget(host);layout->addWidget(scroll,1);
    auto expandedState=std::make_shared<QHash<QString,bool>>();
    auto groupOf=[](const ShortcutCommand& c)->QString{
        static const QStringList nodeIds{"text","viewer","images","processor","output","analyzer","media","translator","note","sequence","video","chat","imageEditor","imageAnalyzer","character","data","storyboard","threeD","videoPrompt","videoOutput","characterCard","characterAnalyzer"};
        if(c.id.startsWith("canvas.align"))return QString("Холст: выделение и выравнивание");
        if(c.id.startsWith("canvas.")&&nodeIds.contains(c.id.mid(7)))return QString("Ноды: создание");
        if(c.category.contains("::")||c.category.contains("Окна")||c.category.contains("панел"))return QString("Окна и панели");
        if(c.category=="Просмотр изображения"||c.category=="Мини просмотр")return QString("Image Viewer: ")+c.category;
        if(c.category=="Маска")return QString("Image Editor: Маска");
        if(c.category.startsWith("PixFlow: "))return QString("Image Editor: ")+c.category.mid(9);
        return c.category;
    };
    auto rebuild=[this,hostLayout,host,search,favorites,readOnly,expandedState,groupOf]{
        while(auto* item=hostLayout->takeAt(0)){if(auto* widget=item->widget())widget->deleteLater();delete item;}
        QStringList order;QHash<QString,QList<const ShortcutCommand*>> groups;
        for(const auto& c:m_commands){if(favorites->isChecked()&&!c.favorite)continue;if(!(c.category+" "+c.title+" "+badge(c.id)).contains(search->text(),Qt::CaseInsensitive))continue;const auto key=groupOf(c);if(!groups.contains(key))order<<key;groups[key].append(&c);}
        const bool searching=!search->text().isEmpty()||favorites->isChecked();
        for(const auto& key:order) {
            auto* section=new CollapsibleSection(key,host);auto* table=new QTableWidget(section);table->setObjectName("shortcutTable");
            table->setColumnCount(readOnly?2:5);table->setHorizontalHeaderLabels(readOnly?QStringList{"Команда","Сочетания"}:QStringList{"Команда","Основное","Дополнительное 1","Дополнительное 2","Избранное"});
            table->verticalHeader()->hide();table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
            // Rows are plain items; a key editor widget exists only for the cell being edited.
            table->setRowCount(groups[key].size());int row=0;
            for(const auto* cp:groups[key]) {
                const auto& c=*cp;auto* title=new QTableWidgetItem(c.title);title->setToolTip(c.error.isEmpty()?c.id:c.error);title->setData(Qt::UserRole,c.id);table->setItem(row,0,title);
                if(readOnly){table->setItem(row++,1,new QTableWidgetItem(badge(c.id)));continue;}
                for(int col=0;col<3;++col){auto* cell=new QTableWidgetItem(c.keys.value(col).toString(QKeySequence::NativeText));cell->setToolTip("Клик — назначить сочетание");table->setItem(row,col+1,cell);}
                auto* favorite=new QTableWidgetItem;favorite->setFlags(Qt::ItemIsEnabled|Qt::ItemIsUserCheckable);favorite->setCheckState(c.favorite?Qt::Checked:Qt::Unchecked);table->setItem(row++,4,favorite);
            }
            if(!readOnly){
                connect(table,&QTableWidget::itemChanged,table,[this,table](QTableWidgetItem* item){if(item->column()==4)setFavorite(table->item(item->row(),0)->data(Qt::UserRole).toString(),item->checkState()==Qt::Checked);});
                connect(table,&QTableWidget::cellClicked,table,[this,table](int row,int column){
                    if(column<1||column>3||table->cellWidget(row,column))return;
                    for(int r=0;r<table->rowCount();++r)for(int c=1;c<=3;++c)if(table->cellWidget(r,c))table->removeCellWidget(r,c);
                    const auto id=table->item(row,0)->data(Qt::UserRole).toString();const auto* current=command(id);if(!current)return;
                    const int col=column-1;auto* edit=new QKeySequenceEdit(current->keys.value(col),table);edit->setMaximumSequenceLength(1);table->setCellWidget(row,column,edit);edit->setFocus();
                    connect(edit,&QKeySequenceEdit::editingFinished,table,[this,table,id,row,column,col,edit]{
                        auto* current=command(id);if(!current)return;auto keys=current->keys;while(keys.size()<=col)keys.append(QKeySequence());keys[col]=edit->keySequence();QString error;
                        if(!setKeys(id,keys,&error))QMessageBox::warning(edit,"Конфликт горячих клавиш",error);
                        if(auto* item=table->item(row,column))item->setText(command(id)->keys.value(col).toString(QKeySequence::NativeText));
                        QTimer::singleShot(0,table,[table,row,column,guard=QPointer<QKeySequenceEdit>(edit)]{if(guard&&table->cellWidget(row,column)==guard)table->removeCellWidget(row,column);});
                    });
                });
            }
            const int rowHeight=readOnly?30:36;for(int row=0;row<table->rowCount();++row)table->setRowHeight(row,rowHeight);
            table->setFixedHeight(table->horizontalHeader()->height()+table->rowCount()*rowHeight+4);
            section->contentLayout()->addWidget(table);
            const bool open=searching||expandedState->value(key,order.indexOf(key)==0);
            section->onToggled=[expandedState,key](bool on){expandedState->insert(key,on);};
            section->setExpanded(open,false);hostLayout->addWidget(section);
        }
        hostLayout->addStretch(1);
    };
    connect(search,&QLineEdit::textChanged,page,[rebuild]{rebuild();});connect(favorites,&QCheckBox::toggled,page,[rebuild]{rebuild();});connect(this,&ShortcutRegistry::changed,page,[page,rebuild]{if(!page->isVisible()){page->setProperty("shortcutDirty",true);return;}QTimer::singleShot(0,page,rebuild);});
    struct ShowRebuild final:QObject{std::function<void()> run;QWidget* target;using QObject::QObject;bool eventFilter(QObject*,QEvent* event) override{if(event->type()==QEvent::Show&&target->property("shortcutDirty").toBool()){target->setProperty("shortcutDirty",false);QTimer::singleShot(0,target,run);}return false;}};
    {auto* showFilter=new ShowRebuild(page);showFilter->run=rebuild;showFilter->target=page;page->installEventFilter(showFilter);}
    if(!readOnly){auto* bottom=new QHBoxLayout;auto* presetsCombo=new QComboBox;presetsCombo->addItems(presets());bottom->addWidget(new QLabel("Пресеты"));bottom->addWidget(presetsCombo,1);auto* save=new QPushButton("Сохранить пресет…");auto* load=new QPushButton("Применить");auto* resetButton=new QPushButton("Сбросить всё");bottom->addWidget(save);bottom->addWidget(load);bottom->addWidget(resetButton);layout->addLayout(bottom);connect(save,&QPushButton::clicked,page,[this,page,presetsCombo]{bool ok=false;const auto name=QInputDialog::getText(page,"Пресет горячих клавиш","Название",QLineEdit::Normal,{},&ok).trimmed();if(ok&&!name.isEmpty()&&!name.contains('/')){savePreset(name);presetsCombo->clear();presetsCombo->addItems(presets());presetsCombo->setCurrentText(name);}});connect(load,&QPushButton::clicked,page,[this,presetsCombo]{loadPreset(presetsCombo->currentText());});connect(resetButton,&QPushButton::clicked,page,[this,page]{if(QMessageBox::question(page,"Сброс настроек","Вернуть все сочетания по умолчанию и очистить Quick Favorites?")==QMessageBox::Yes)reset();});layout->addWidget(new QLabel("Правый клик по кнопке или пункту меню: назначить сочетание / добавить в Quick Favorites. Q — избранное."));}
    rebuild();return page;
}
}
