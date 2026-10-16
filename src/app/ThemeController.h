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

namespace UI {
// Owns live theme changes for existing and newly opened native surfaces. Source
// styles are retained verbatim so repeated switches never accumulate colour edits.
class ThemeController final:public QObject {
public:
    static ThemeController& instance(){static auto* value=new ThemeController(qApp);return *value;}
    static QString style(const QString& source,bool auxiliary=false) {
        if(Theme::standard())return source;
        static const QRegularExpression hex("#[0-9a-fA-F]{8}\\b|#[0-9a-fA-F]{6}\\b");
        QString result;int end=0;auto matches=hex.globalMatch(source);
        while(matches.hasNext()) {
            const auto match=matches.next();const QColor original(match.captured());
            const auto color=Theme::color(original,auxiliary);
            result+=source.mid(end,match.capturedStart()-end);
            result+=color.name(color.alpha()==255?QColor::HexRgb:QColor::HexArgb);end=int(match.capturedEnd());
        }
        result+=source.mid(end);return result;
    }
    void apply(const QString& name) {
        if(!Theme::set(name))return;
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
    void load(){apply(QSettings("PromptModifier2","PromptModifierApp").value("theme","Standard").toString());}
protected:
    bool eventFilter(QObject* object,QEvent* event) override {
        if(!m_styling && (event->type()==QEvent::StyleChange || event->type()==QEvent::Polish || event->type()==QEvent::Show))
            if(auto* widget=qobject_cast<QWidget*>(object))restyle(widget);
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
        const auto source=previous.isValid() && raw==previous.toString()?widget->property("themeSourceStyle").toString():raw;
        bool auxiliary=widget->property("themeAccentRole").toString()=="secondary";
        if(auto* button=qobject_cast<QAbstractButton*>(widget))auxiliary|=VectorIcons::usesSecondaryAccent(button->icon());
        auto themed=style(source,auxiliary);
        if(auxiliary && !Theme::standard())
            themed+=style(" QPushButton:hover,QToolButton:hover {background:#163e60;} QPushButton:pressed,QToolButton:pressed {background:#075e98;} QPushButton:checked,QToolButton:checked {background:#007dbd;}",true);
        widget->setProperty("themeSourceStyle",source);widget->setProperty("themeRenderedStyle",themed);
        if(raw!=themed)widget->setStyleSheet(themed);
    }
};
}