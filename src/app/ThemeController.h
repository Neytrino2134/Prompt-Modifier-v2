#pragma once
#include "ThemePalette.h"
#include "HeaderAppearance.h"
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
            const auto color=Theme::color(original,auxiliary,control);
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
    void apply(const QString& name,bool backgrounds=Theme::tintBackgrounds) {
        if(!Theme::set(name,backgrounds))return;
        HeaderAppearance::notify();
        auto palette=QApplication::palette();palette.setColor(QPalette::Highlight,Theme::primary());
        palette.setColor(QPalette::Link,Theme::primary());palette.setColor(QPalette::LinkVisited,Theme::secondary());
        QApplication::setPalette(palette);
        for(auto* widget:QApplication::allWidgets()) {
            restyle(widget);
            if(auto* canvas=qobject_cast<CanvasWidget*>(widget)) {
                canvas->refreshTheme();
            }
            widget->update();
        }
        VectorIcons::refreshThemeIcons();
    }
    void load(){QSettings settings("PromptModifier2","PromptModifierApp");apply(settings.value("theme","Classic").toString(),settings.value("interface/theme_backgrounds",true).toBool());}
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
        if(auxiliary && !Theme::standard())
            themed+=style(" QPushButton:hover,QToolButton:hover {background:#163e60;} QPushButton:pressed,QToolButton:pressed {background:#075e98;} QPushButton:checked,QToolButton:checked {background:#007dbd;}",true);
        widget->setProperty("themeSourceStyle",source);widget->setProperty("themeRenderedStyle",themed);
        if(raw!=themed)widget->setStyleSheet(themed);
    }
};
}
