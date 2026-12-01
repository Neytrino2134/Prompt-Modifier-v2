#include "app/Localization.h"
#include <QApplication>
#include <QEvent>
#include <QEventLoop>
#include <QLabel>
#include <QSettings>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <iostream>

namespace {
class TrackedTabs : public QTabWidget {
public:
    int layoutRequests = 0;

protected:
    bool event(QEvent* event) override {
        if (event->type() == QEvent::LayoutRequest)
            ++layoutRequests;
        return QTabWidget::event(event);
    }
};

void runEventLoop() {
    QEventLoop loop;
    QTimer::singleShot(100, &loop, &QEventLoop::quit);
    loop.exec();
}
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QTemporaryDir settings;
    if (!settings.isValid())
        return 1;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    QSettings preferences(QSettings::IniFormat, QSettings::UserScope, "PromptModifier2", "PromptModifierApp");
    preferences.setValue("interface/language", "RU");

    auto& localization = UI::I18n::Controller::instance();
    localization.load();
    TrackedTabs tabs;
    tabs.addTab(new QLabel("Settings"), "Gallery (1)");
    tabs.resize(500, 300);
    tabs.show();
    runEventLoop();
    if (tabs.tabText(0) != QStringLiteral("Галерея (1)")) {
        std::cerr << "Initial tab title was not translated.\n";
        return 1;
    }

    tabs.setTabText(0, "Gallery (2)");
    runEventLoop();
    if (tabs.tabText(0) != QStringLiteral("Галерея (2)")) {
        std::cerr << "Updated tab title was not translated.\n";
        return 1;
    }
    tabs.layoutRequests = 0;
    runEventLoop();
    if (tabs.layoutRequests != 0) {
        std::cerr << "Unchanged tab title caused " << tabs.layoutRequests << " idle layout requests.\n";
        return 1;
    }

    localization.setLanguage("EN");
    runEventLoop();
    if (tabs.tabText(0) != QStringLiteral("Gallery (2)")) {
        std::cerr << "Changing language did not restore the latest source title.\n";
        return 1;
    }
    if (preferences.value("interface/language") != QStringLiteral("EN")) {
        std::cerr << "Language change was not saved to the isolated settings.\n";
        return 1;
    }
    return 0;
}
