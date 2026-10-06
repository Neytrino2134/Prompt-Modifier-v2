// Scenario: PromptLibrary persistence, catalog round trip, damaged library
// recovery, and PromptLibraryDialog tree population.
#include "services/PromptLibrary.h"
#include "app/PromptLibraryDialog.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <iostream>
#include <stdexcept>

static void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}

int runPromptLibraryContracts(int argc, char **argv) {
    QApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    try {
        QTemporaryDir dir;
        Services::PromptLibrary library(dir.path() + "/library.json");
        const auto folder = library.add("Folder", {}, {}, true);
        const auto prompt = library.add("Prompt", "Unicode текст", folder);
        check(!prompt.isEmpty(), "library save failed");
        Services::PromptLibrary reopened(dir.path() + "/library.json");
        check(reopened.items().size() == library.items().size(), "library persistence failed");
        const auto catalog = library.exportCatalog(folder);
        check(reopened.importCatalog(catalog), "React library catalog round trip failed");
        const auto beforeCount = reopened.items().size();
        check(!reopened.importCatalog("{}") && reopened.items().size() == beforeCount,
              "bad catalog changed library");
        check(library.remove(folder) && library.items().size() == 4,
              "folder deletion lost unrelated prompts");
        QFile damaged(dir.path() + "/damaged-library.json");
        check(damaged.open(QIODevice::WriteOnly), "corrupt fixture open failed");
        damaged.write("damaged");
        damaged.close();
        Services::PromptLibrary recovery(damaged.fileName());
        check(!recovery.error().isEmpty() && !recovery.add("Recovered", "text").isEmpty(),
              "damaged library recovery failed");
        check(QDir(dir.path()).entryList({"damaged-library.json.corrupt-*"}, QDir::Files).size() == 1,
              "damaged library was not preserved");
        {
            UI::PromptLibraryDialog dialog("test", {}, nullptr);
            check(dialog.findChild<QTreeWidget *>()->topLevelItemCount() > 0, "library dialog tree empty");
        }

        std::cout << "PASS: prompt library persistence, catalog round trip, damaged library recovery and "
                     "preservation, dialog tree\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "prompt_library_contracts: " << e.what() << '\n';
        return 1;
    }
}
