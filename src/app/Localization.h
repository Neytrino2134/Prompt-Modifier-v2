#pragma once
#include <QObject>
#include <QHash>
#include <QString>
#include <memory>

namespace UI::I18n {
class Controller final:public QObject {
    Q_OBJECT
public:
    static Controller& instance();
    void load();
    void setLanguage(const QString& language);
    QString language() const;
    QString translate(const QString& source) const;
    quint64 revision() const;
signals:
    void languageChanged();
protected:
    bool eventFilter(QObject* object,QEvent* event) override;
private:
    Controller();
    ~Controller() override;
    struct State;
    std::unique_ptr<State> m;
    void refresh(QObject* object);
    void queueRefresh(QObject* object);
};
inline QString text(const QString& source){return Controller::instance().translate(source);}
}
