#include "app/Application.h"
#include <iostream>
#include <QTimer>
#include <QStandardPaths>
#include <cstring>

int main(int argc, char* argv[]) {
    bool smoke=false;
    for(int i=1;i<argc;++i) if(std::strcmp(argv[i],"--smoke-test")==0) smoke=true;
    if(smoke) QStandardPaths::setTestModeEnabled(true);
    // High DPI scaling is default in Qt 6
    App::Application app(argc, argv);

    if (!app.initialize()) {
        std::cerr << "Failed to initialize PromptModifier2 application." << std::endl;
        return -1;
    }

    if(smoke) QTimer::singleShot(1500,&app,[&app] {
        QString error;
        const bool ok=app.mainWindow()->verifyNativeWorkspace(&error);
        std::cout<<(ok?"PASS: native D3D11, workspace tabs, editor round trip, damaged project rejection, queue/history dialogs":"FAIL: "+error.toStdString())<<std::endl;
        app.exit(ok?0:2);
    });
    return app.exec();
}
