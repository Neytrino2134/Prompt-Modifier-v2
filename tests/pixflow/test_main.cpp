#include <QGuiApplication>
#include <iostream>
#include <QTemporaryDir>
#include <QSettings>

int runDocumentTests();
int runSelectionTests();
int runLayersTests();
int runSerializationTests();
int runHotkeyTests();

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName("PromptModifierTests");
    QCoreApplication::setApplicationName("PixFlowCoreTests");
    QTemporaryDir settingsDir;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());
    int status = 0;

    std::cout << "========== Running QuickCanvas Core Test Suite ==========" << std::endl;

    status |= runDocumentTests();
    status |= runSelectionTests();
    status |= runLayersTests();
    status |= runSerializationTests();
    status |= runHotkeyTests();

    if (status == 0) {
        std::cout << "========== ALL TESTS PASSED SUCCESSFULLY ==========" << std::endl;
    } else {
        std::cout << "========== SOME TESTS FAILED ==========" << std::endl;
    }

    return status;
}
