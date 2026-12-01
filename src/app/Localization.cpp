#include "Localization.h"
#include <QApplication>
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QComboBox>
#include <QEvent>
#include <QFile>
#include <QGroupBox>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMenu>
#include <QLineEdit>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QSettings>
#include <QSignalBlocker>
#include <QStyleOptionComboBox>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTextEdit>
#include <QTimer>
#include <QTranslator>
#include <QLocale>
#include <typeinfo>

namespace UI::I18n {
namespace {
struct Pattern {QString prefix,target;QRegularExpression expression;QList<int> placeholders;};
Pattern pattern(const QString& source,const QString& target) {
    static const QRegularExpression token("%([1-9][0-9]?)");
    Pattern result;result.target=target;
    QString expression="\\A";int position=0;auto matches=token.globalMatch(source);
    while(matches.hasNext()) {
        const auto match=matches.next();
        if(position==0)result.prefix=source.left(match.capturedStart());
        expression+=QRegularExpression::escape(source.mid(position,match.capturedStart()-position))+"(.*?)";
        result.placeholders<<match.captured(1).toInt();position=int(match.capturedEnd());
    }
    expression+=QRegularExpression::escape(source.mid(position))+"\\z";
    result.expression=QRegularExpression(expression,QRegularExpression::DotMatchesEverythingOption);
    return result;
}
class Bridge final:public QTranslator {
public:
    using QTranslator::QTranslator;
    bool isEmpty() const override{return false;}
    QString translate(const char*,const char* source,const char*,int) const override {
        const auto original=QString::fromUtf8(source);const auto result=text(original);
        return result==original?QString():result;
    }
};
// Keep model values intact: selected item text is also used by provider/settings logic.
class ItemDelegate final:public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
protected:
    void initStyleOption(QStyleOptionViewItem* option,const QModelIndex& index) const override {
        QStyledItemDelegate::initStyleOption(option,index);option->text=text(option->text);
    }
};
bool skip(QObject* object) {
    for(auto* current=object;current;current=current->parent())
        if(current->property("i18nSkip").toBool())return true;
    return false;
}
}
struct Controller::State {
    QString language="RU";
    QHash<QString,QString> ru,en;
    QList<Pattern> ruPatterns,enPatterns;
    mutable QHash<QString,QString> cache;
    Bridge bridge;
    quint64 revision=1;
    bool applying=false,loaded=false;
};
Controller& Controller::instance(){static auto* controller=new Controller;return *controller;}
Controller::Controller():QObject(qApp),m(std::make_unique<State>()) {
    QFile file(":/i18n/en-ru.tsv");
    if(file.open(QIODevice::ReadOnly))for(const auto& line:QString::fromUtf8(file.readAll()).split('\n')) {
        const int tab=line.indexOf('\t');if(tab<1 || line.startsWith('#'))continue;
        const auto en=line.left(tab).trimmed().replace("\\n","\n"),ru=line.mid(tab+1).trimmed().replace("\\n","\n");
        if(!m->ru.contains(en))m->ru.insert(en,ru);
        if(!m->en.contains(ru))m->en.insert(ru,en);
        if(en.contains(QRegularExpression("%[1-9]"))) {
            m->ruPatterns<<pattern(en,ru);m->enPatterns<<pattern(ru,en);
        }
    }
    qApp->installEventFilter(this);
}
// The controller is a child of qApp, so it usually dies inside ~QCoreApplication, when qApp is already null.
Controller::~Controller(){if(auto* app=QCoreApplication::instance()){app->removeEventFilter(this);app->removeTranslator(&m->bridge);}}
void Controller::load() {
    if(m->loaded)return;
    m->loaded=true;
    QSettings settings(QSettings::defaultFormat(),QSettings::UserScope,"PromptModifier2","PromptModifierApp");
    m->language=settings.value("interface/language","RU").toString().toUpper()=="EN"?"EN":"RU";
    QLocale::setDefault(QLocale(m->language=="RU"?"ru_RU":"en_US"));
    qApp->installTranslator(&m->bridge);
}
QString Controller::language() const{return m->language;}
quint64 Controller::revision() const{return m->revision;}
QString Controller::translate(const QString& source) const {
    if(source.isEmpty())return source;
    if(auto cached=m->cache.constFind(source);cached!=m->cache.cend())return *cached;
    const auto& catalog=m->language=="RU"?m->ru:m->en;
    QString result=source;
    if(auto exact=catalog.constFind(source);exact!=catalog.cend())result=*exact;
    else {
        const auto& patterns=m->language=="RU"?m->ruPatterns:m->enPatterns;
        for(const auto& candidate:patterns) {
            if(!source.startsWith(candidate.prefix))continue;
            const auto match=candidate.expression.match(source);if(!match.hasMatch())continue;
            result=candidate.target;
            QHash<int,QString> captures;
            for(int i=0;i<candidate.placeholders.size();++i)captures.insert(candidate.placeholders[i],match.captured(i+1));
            // Replace higher numbered placeholders first (%1 must not consume %10).
            for(int slot=99;slot>0;--slot)if(captures.contains(slot))result.replace("%"+QString::number(slot),captures[slot]);
            break;
        }
        if(result==source) {
            const auto trimmed=source.trimmed();
            if(trimmed!=source && catalog.contains(trimmed))result=source.left(source.indexOf(trimmed))+catalog.value(trimmed)+source.mid(source.indexOf(trimmed)+trimmed.size());
            else if(source.contains('\t')) {const int tab=source.indexOf('\t');result=translate(source.left(tab))+source.mid(tab);}
            else if(source.startsWith('&') && !source.startsWith("&&"))result=translate(source.mid(1));
            else if(source.endsWith("...") && !source.endsWith("...."))result=translate(source.chopped(3))+"...";
            else if(source.endsWith(QChar(0x2026)))result=translate(source.chopped(1))+QChar(0x2026);
            else if(source.contains('\n')) {auto lines=source.split('\n');for(auto& line:lines)line=translate(line);result=lines.join('\n');}
            else if(source.contains(" · ")) {auto parts=source.split(" · ");for(auto& part:parts)part=translate(part);result=parts.join(" · ");}
            else if(source.contains('<') && source.contains('>')) {
                static const QRegularExpression html(">([^<>]+)<");auto nodes=html.globalMatch(source);
                QString translated;int position=0;
                while(nodes.hasNext()) {const auto node=nodes.next();translated+=source.mid(position,node.capturedStart(1)-position)+translate(node.captured(1));position=int(node.capturedEnd(1));}
                result=translated+source.mid(position);
            } else {
                auto clean=source;clean.remove('&');
                if(clean!=source && catalog.contains(clean))result=catalog.value(clean);
                else {
                    static const QRegularExpression decoration("^[^\\p{L}\\p{N}%<&]+");
                    const auto prefix=decoration.match(source);
                    if(prefix.hasMatch() && prefix.capturedLength()<source.size())result=prefix.captured()+translate(source.mid(prefix.capturedLength()));
                    else {
                        static const QRegularExpression shortcut("^(.*?)(\\s+\\([^)]*\\))$");
                        const auto suffix=shortcut.match(source);
                        if(suffix.hasMatch() && catalog.contains(suffix.captured(1)))result=catalog.value(suffix.captured(1))+suffix.captured(2);
                        else {const int colon=source.indexOf(": ");if(colon>0 && catalog.contains(source.left(colon)))result=catalog.value(source.left(colon))+": "+translate(source.mid(colon+2));}
                    }
                }
            }
        }
    }
    if(m->cache.size()>4096)m->cache.clear();
    m->cache.insert(source,result);return result;
}
void Controller::setLanguage(const QString& requested) {
    const auto language=requested.toUpper()=="EN"?QString("EN"):QString("RU");
    if(language==m->language)return;
    m->language=language;++m->revision;m->cache.clear();
    QSettings settings(QSettings::defaultFormat(),QSettings::UserScope,"PromptModifier2","PromptModifierApp");
    settings.setValue("interface/language",language);
    QLocale::setDefault(QLocale(language=="RU"?"ru_RU":"en_US"));
    QList<QPointer<QWidget>> targets;for(auto* widget:QApplication::allWidgets())targets<<widget;
    for(const auto& target:targets) {
        auto* widget=target.data();if(!widget)continue;
        refresh(widget);widget->setLocale(QLocale());
        QEvent changed(QEvent::LanguageChange);QApplication::sendEvent(widget,&changed);
        widget->updateGeometry();widget->update();
    }
    emit languageChanged();
}
void Controller::queueRefresh(QObject* object) {
    if(!object || object->property("i18nPending").toBool())return;
    object->setProperty("i18nPending",true);QPointer<QObject> target(object);
    QTimer::singleShot(0,this,[this,target] {
        if(!target)return;target->setProperty("i18nPending",false);refresh(target);
        for(auto* child:target->children())refresh(child);
    });
}
void Controller::refresh(QObject* object) {
    if(!object || m->applying || skip(object))return;
    QScopedValueRollback<bool> applying(m->applying,true);
    const QSignalBlocker blocker(object);
    const auto property=[&](const char* name) {
        if(object->metaObject()->indexOfProperty(name)<0)return;
        const auto raw=object->property(name).toString();
        const auto sourceKey=QByteArray("i18nSource_")+name,renderedKey=QByteArray("i18nRendered_")+name;
        const auto rendered=object->property(renderedKey.constData());
        const auto source=rendered.isValid() && rendered.toString()==raw?object->property(sourceKey.constData()).toString():raw;
        const auto translated=translate(source);
        object->setProperty(sourceKey.constData(),source);object->setProperty(renderedKey.constData(),translated);
        if(raw!=translated)object->setProperty(name,translated);
    };
    for(auto* key:{"toolTip","statusTip","whatsThis","windowTitle","accessibleName","accessibleDescription"})property(key);
    if(!object->property("i18nKeepText").toBool() && (qobject_cast<QLabel*>(object) || qobject_cast<QAbstractButton*>(object) || qobject_cast<QAction*>(object)))property("text");
    if(qobject_cast<QGroupBox*>(object))property("title");
    if(qobject_cast<QLineEdit*>(object) || qobject_cast<QTextEdit*>(object) || qobject_cast<QPlainTextEdit*>(object))property("placeholderText");
    if(auto* combo=qobject_cast<QComboBox*>(object)) {
        if(!combo->property("i18nDelegate").toBool()) {
            combo->setProperty("i18nDelegate",true);combo->setItemDelegate(new ItemDelegate(combo));
        }
        combo->view()->viewport()->update();
    } else if(auto* view=qobject_cast<QAbstractItemView*>(object)) {
        if(auto* header=qobject_cast<QHeaderView*>(view);header && header->orientation()==Qt::Horizontal && header->model()) {
            auto sources=header->property("i18nHeaderSources").toStringList(),rendered=header->property("i18nHeaderRendered").toStringList();
            for(int i=0;i<header->count();++i) {
                const auto raw=header->model()->headerData(i,Qt::Horizontal).toString();
                if(i>=sources.size()){sources<<raw;rendered<<raw;}
                if(raw!=rendered[i])sources[i]=raw;
                rendered[i]=translate(sources[i]);
                if(raw!=rendered[i])header->model()->setHeaderData(i,Qt::Horizontal,rendered[i]);
            }
            header->setProperty("i18nHeaderSources",sources);header->setProperty("i18nHeaderRendered",rendered);
        }
        if(!qobject_cast<QHeaderView*>(view) && !view->property("i18nDataView").toBool() && !view->property("i18nDelegate").toBool()) {
            // Custom editors/delegates continue to own their documents and previews.
            if(typeid(*view->itemDelegate())==typeid(QStyledItemDelegate)) {
                view->setProperty("i18nDelegate",true);view->setItemDelegate(new ItemDelegate(view));
            }
        }
        view->viewport()->update();
    }
    if(auto* tabs=qobject_cast<QTabWidget*>(object)) {
        auto sources=tabs->property("i18nTabSources").toStringList(),rendered=tabs->property("i18nTabRendered").toStringList();
        for(int i=0;i<tabs->count();++i) {
            const auto raw=tabs->tabText(i);
            if(i>=sources.size()){sources<<raw;rendered<<raw;}
            if(raw!=rendered[i])sources[i]=raw;
            rendered[i]=translate(sources[i]);
            // Even an unchanged tab title posts LayoutRequest, which queues this refresh again.
            if(raw!=rendered[i])tabs->setTabText(i,rendered[i]);
        }
        tabs->setProperty("i18nTabSources",sources);tabs->setProperty("i18nTabRendered",rendered);
    }
    for(auto* action:object->findChildren<QAction*>(QString(),Qt::FindDirectChildrenOnly)) {
        QScopedValueRollback<bool> nested(m->applying,false);refresh(action);
    }
    if(auto* menu=qobject_cast<QMenu*>(object))for(auto* action:menu->actions()) {
        QScopedValueRollback<bool> nested(m->applying,false);refresh(action);
    }
}
bool Controller::eventFilter(QObject* object,QEvent* event) {
    if(m->applying || skip(object))return false;
    if(event->type()==QEvent::Paint) {
        if(!object->property("i18nKeepText").toBool() && (qobject_cast<QLabel*>(object) || qobject_cast<QAbstractButton*>(object)) &&
           object->property("text").toString()!=object->property("i18nRendered_text").toString())queueRefresh(object);
        auto* combo=qobject_cast<QComboBox*>(object);
        if(combo && !combo->isEditable()) {
            QStyleOptionComboBox option;option.initFrom(combo);option.rect=combo->rect();
            option.frame=combo->hasFrame();option.editable=false;option.currentText=text(combo->currentText());
            option.currentIcon=combo->itemIcon(combo->currentIndex());option.iconSize=combo->iconSize();
            option.subControls=QStyle::SC_All;
            if(combo->view()->isVisible())option.state|=QStyle::State_On;
            QPainter painter(combo);combo->style()->drawComplexControl(QStyle::CC_ComboBox,&option,&painter,combo);
            combo->style()->drawControl(QStyle::CE_ComboBoxLabel,&option,&painter,combo);return true;
        }
    }
    switch(event->type()) {
    case QEvent::Polish:case QEvent::Show:case QEvent::LayoutRequest:case QEvent::LanguageChange:case QEvent::ActionAdded:case QEvent::ActionChanged:
        queueRefresh(object);break;
    case QEvent::ToolTip:refresh(object);break;
    default:break;
    }
    return false;
}
}
