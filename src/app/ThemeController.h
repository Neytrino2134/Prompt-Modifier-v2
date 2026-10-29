#pragma once
#include "ThemePalette.h"
#include "HeaderAppearance.h"
#include "ThemeTransition.h"
#include "VectorIcons.h"
#include "canvas/CanvasWidget.h"
#include <QApplication>
#include <QAbstractButton>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QSettings>
#include <QTimer>
#include <QPointer>

namespace UI {
// Owns live theme changes for existing and newly opened native surfaces. Source
// styles are retained verbatim so repeated switches never accumulate colour edits.
class ThemeController final:public QObject {
public:
    static ThemeController& instance(){static auto* value=new ThemeController(qApp);return *value;}
    static QString style(const QString& source,bool auxiliary=false) {
        if(source.isEmpty())return source;
        // Many widgets share identical sheets; translate each one once per theme revision.
        static QHash<QString,QString> cache[2];static quint64 cachedRevision=0;static double cachedFont=0;
        const double fontSize=QApplication::font().pointSizeF();
        if(cachedRevision!=Theme::revision || cachedFont!=fontSize){cache[0].clear();cache[1].clear();cachedRevision=Theme::revision;cachedFont=fontSize;}
        auto& memo=cache[auxiliary?1:0];
        if(auto i=memo.constFind(source);i!=memo.cend())return *i;
        if(memo.size()>4096)memo.clear();
        return *memo.insert(source,translate(source,auxiliary));
    }
    static QString translate(const QString& source,bool auxiliary) {
        static const QRegularExpression hex("#[0-9a-fA-F]{8}\\b|#[0-9a-fA-F]{6}\\b");
        QString result;int end=0;auto matches=hex.globalMatch(source);
        while(matches.hasNext()) {
            const auto match=matches.next();const QColor original(match.captured());
            const int position=int(match.capturedStart());
            const int brace=source.lastIndexOf('{',position);
            const int declaration=qMax(brace,source.lastIndexOf(';',position))+1;
            const auto property=source.mid(declaration,position-declaration).section(':',0,0).trimmed();
            const auto selector=source.mid(source.lastIndexOf('}',brace)+1,brace-source.lastIndexOf('}',brace)-1);
            const bool interactive=selector.contains("QPushButton") || selector.contains("QToolButton") || selector.contains(":hover") || selector.contains(":checked") || selector.contains(":selected") || selector.contains(":pressed") || selector.contains(":focus");
            const bool control=interactive && (property.contains("background") || property.contains("border"));
            const bool keep=!Theme::tintBackgrounds && property.contains("background");
            const auto color=keep?original:Theme::color(original,auxiliary,control);
            result+=source.mid(end,match.capturedStart()-end);
            result+=color.name(color.alpha()==255?QColor::HexRgb:QColor::HexArgb);end=int(match.capturedEnd());
        }
        result+=source.mid(end);
        static const QRegularExpression sizes("font-size\\s*:\\s*([0-9.]+)(px|pt)");
        const double factor=QApplication::font().pointSizeF()/10.;
        if(factor>0 && !qFuzzyCompare(factor,1.)) {
            QString scaled;int cursor=0;auto fonts=sizes.globalMatch(result);
            while(fonts.hasNext()) {
                const auto font=fonts.next();scaled+=result.mid(cursor,font.capturedStart()-cursor);
                scaled+="font-size:"+QString::number(font.captured(1).toDouble()*factor,'f',2)+font.captured(2);
                cursor=int(font.capturedEnd());
            }
            result=scaled+result.mid(cursor);
        }
        return result;
    }
    void refreshTypography() {
        for(auto* widget:QApplication::allWidgets())restyle(widget);
    }
    // Interactive switch: plays the transition overlay around the blocking restyle.
    // `after` runs behind the overlay right after the restyle (heavy follow-up work such as saving settings).
    void apply(const QString& name,bool backgrounds=Theme::tintBackgrounds,std::function<void()> after={}) {
        m_pendingName=name;m_pendingBackgrounds=backgrounds;m_pendingAfter=std::move(after);
        if(m_transition && m_transition->pending())return; // the running intro applies the latest request
        const auto& next=Theme::find(name);
        if(next.id==Theme::current.id && backgrounds==Theme::tintBackgrounds){runPending();return;}
        m_transition=ThemeTransitionOverlay::start(next,[this]{runPending();});
        if(!m_transition)runPending();
    }
    void applyNow(const QString& name,bool backgrounds) {
        if(!Theme::set(name,backgrounds))return;
        HeaderAppearance::notify();
        auto palette=QApplication::palette();palette.setColor(QPalette::Highlight,Theme::primary());
        palette.setColor(QPalette::Link,Theme::primary());palette.setColor(QPalette::LinkVisited,Theme::secondary());
        QApplication::setPalette(palette);
        // Hold repaints of every window until all sheets are swapped, so each widget paints once.
        QList<QPointer<QWidget>> frozen;
        for(auto* window:QApplication::topLevelWidgets())
            if(window->isVisible() && window->updatesEnabled() && !window->property("themeTransition").toBool()){window->setUpdatesEnabled(false);frozen<<window;}
        for(auto* widget:QApplication::allWidgets()) {
            restyle(widget);
            if(auto* canvas=qobject_cast<CanvasWidget*>(widget)) {
                canvas->refreshTheme();
            }
        }
        VectorIcons::refreshThemeIcons();
        for(const auto& window:frozen)if(window){window->setUpdatesEnabled(true);window->update();}
    }
    void load(){QSettings settings("PromptModifier2","PromptModifierApp");applyNow(settings.value("theme","Classic").toString(),settings.value("interface/theme_backgrounds",true).toBool());}
protected:
    bool eventFilter(QObject* object,QEvent* event) override {
        if(!m_styling && (event->type()==QEvent::StyleChange || event->type()==QEvent::Polish || event->type()==QEvent::Show))
            if(auto* widget=qobject_cast<QWidget*>(object)) {
                // Let Qt finish installing/polishing the current sheet before
                // replacing it; nested setStyleSheet loses child pseudo-states.
                if(!widget->property("themeRestylePending").toBool()) {
                    widget->setProperty("themeRestylePending",true);
                    QPointer<QWidget> target(widget);
                    QTimer::singleShot(0,this,[this,target] {
                        if(!target)return;
                        target->setProperty("themeRestylePending",false);
                        restyle(target);
                    });
                }
            }
        return false;
    }
private:
    explicit ThemeController(QObject* parent):QObject(parent){qApp->installEventFilter(this);}
    bool m_styling=false;
    QPointer<ThemeTransitionOverlay> m_transition;QString m_pendingName;bool m_pendingBackgrounds=true;std::function<void()> m_pendingAfter;
    void runPending() {
        applyNow(m_pendingName,m_pendingBackgrounds);
        if(auto after=std::exchange(m_pendingAfter,nullptr))after();
    }
    void restyle(QWidget* widget) {
        if(!widget || widget->property("themeFixedColors").toBool())return;
        QScopedValueRollback<bool> styling(m_styling,true);
        const auto previous=widget->property("themeRenderedStyle");
        const auto raw=widget->styleSheet();
        QString source=raw;
        if(previous.isValid() && raw==previous.toString())source=widget->property("themeSourceStyle").toString();
        else if(previous.isValid() && !previous.toString().isEmpty() && raw.startsWith(previous.toString()))
            source=widget->property("themeSourceStyle").toString()+raw.mid(previous.toString().size());
        bool auxiliary=widget->property("themeAccentRole").toString()=="secondary";
        // Secondary colours are explicit, never inferred from the action icon.
        auto themed=style(source,auxiliary);
        if(auxiliary && !Theme::standard() && Theme::tintBackgrounds)
            themed+=style(" QPushButton:hover,QToolButton:hover {background:#163e60;} QPushButton:pressed,QToolButton:pressed {background:#075e98;} QPushButton:checked,QToolButton:checked {background:#007dbd;}",true);
        widget->setProperty("themeSourceStyle",source);widget->setProperty("themeRenderedStyle",themed);
        if(raw!=themed)widget->setStyleSheet(themed);
    }
};
}
