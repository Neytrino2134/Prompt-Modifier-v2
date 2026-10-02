#include "app/Application.h"
#include <iostream>

int main(int argc, char* argv[]) {
    // High DPI scaling is default in Qt 6
    App::Application app(argc, argv);

    if (!app.initialize()) {
        std::cerr << "Failed to initialize PromptModifier2 application." << std::endl;
        return -1;
    }

    return app.exec();
}
