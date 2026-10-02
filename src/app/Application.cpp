#include "Application.h"
#include <QIcon>

namespace App {

Application::Application(int& argc, char** argv)
    : QApplication(argc, argv) {
    setApplicationName("PromptModifier2");
    setApplicationVersion("0.1.0");
    setOrganizationName("PromptModifier2");
}

bool Application::initialize() {
    m_mainWindow = std::make_unique<MainWindow>();
    m_mainWindow->show();
    return true;
}

} // namespace App
