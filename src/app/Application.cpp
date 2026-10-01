#include "Application.h"
#include <QIcon>

namespace App {

Application::Application(int& argc, char** argv)
    : QApplication(argc, argv) {
    setApplicationName("Prompt Modifier");
    setApplicationVersion("2.0-native");
    setOrganizationName("PromptModifier");
}

bool Application::initialize() {
    m_mainWindow = std::make_unique<MainWindow>();
    m_mainWindow->show();
    return true;
}

} // namespace App
