#pragma once

#include <QApplication>
#include <QFont>
#include <QString>
#include <memory>
#include "MainWindow.h"

namespace App {

class Application : public QApplication {
    Q_OBJECT

public:
    Application(int& argc, char** argv);
    ~Application() override = default;

    bool initialize();

    static QString getMainFontFamily();
    static QString getTitleFontFamily();
    static QFont getMainFont(float pointSize = 10.0f, QFont::Weight weight = QFont::Normal, bool italic = false);
    static QFont getTitleFont(float pointSize = 13.0f, QFont::Weight weight = QFont::Black);

private:
    void loadApplicationFonts();

    std::unique_ptr<MainWindow> m_mainWindow;
};

} // namespace App
