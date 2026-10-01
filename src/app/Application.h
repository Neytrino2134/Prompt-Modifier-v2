#pragma once

#include <QApplication>
#include <memory>
#include "MainWindow.h"

namespace App {

class Application : public QApplication {
    Q_OBJECT

public:
    Application(int& argc, char** argv);
    ~Application() override = default;

    bool initialize();

private:
    std::unique_ptr<MainWindow> m_mainWindow;
};

} // namespace App
