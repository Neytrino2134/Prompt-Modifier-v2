#include "ImageContractStages.h"
void ImageLibraryExportContracts(ImageContractFixture &fixture) {
    auto &dir = fixture.dir;
    auto &path = fixture.path;
    auto &error = fixture.error;
    auto &editor = fixture.editor;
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
    check(library.remove(folder) && library.items().size() == 4, "folder deletion lost unrelated prompts");
    QFile damaged(dir.path() + "/damaged-library.json");
    check(damaged.open(QIODevice::WriteOnly), "corrupt fixture open failed");
    damaged.write("damaged");
    damaged.close();
    Services::PromptLibrary recovery(damaged.fileName());
    check(!recovery.error().isEmpty() && !recovery.add("Recovered", "text").isEmpty(),
          "damaged library recovery failed");
    check(QDir(dir.path()).entryList({"damaged-library.json.corrupt-*"}, QDir::Files).size() == 1,
          "damaged library was not preserved");
    const auto originalPrompt = editor->getContentText();
    {
        UI::ImageEditorSettingsDialog dialog(editor);
        auto *field = dialog.findChild<QPlainTextEdit *>();
        check(field != nullptr, "settings prompt missing");
        field->setPlainText("cancelled draft");
        dialog.reject();
    }
    check(editor->getContentText() == originalPrompt, "cancelled settings changed live node");
    QStandardPaths::setTestModeEnabled(true);
    {
        UI::PromptLibraryDialog dialog("test", {}, nullptr);
        check(dialog.findChild<QTreeWidget *>()->topLevelItemCount() > 0, "library dialog tree empty");
    }
    const auto beforeState = Commands::EditorSettingsState::capture(*editor);
    auto afterState = beforeState;
    afterState.prompt = "new prompt";
    afterState.inputsA = {"new source"};
    Commands::EditorSettingsCommand change(editor, afterState);
    change.execute();
    editor->setEditorOutputImages({path.toStdString(), "", path.toStdString()});
    editor->setProperty("generation_token", "new job");
    change.undo();
    check(editor->getContentText() == beforeState.prompt && editor->getEditorOutputImages().size() == 3 &&
              editor->getProperty("generation_token", "") == "new job",
          "settings undo rolled back generated results");
    change.execute();
    check(editor->getContentText() == "new prompt", "settings redo failed");
    editor->setEditorOutputChecked(0, false);
    editor->setEditorOutputChecked(2, true);
    auto selected = Services::exportFrames(*editor, false);
    check(selected.size() == 1 && selected[0].frame == 3, "export compacted or ignored selection");
    const auto zipPath = QCoreApplication::applicationDirPath() + "/editor-export-fixture.zip";
    check(Services::exportFramesZip(selected, zipPath).count == 1, "ZIP export failed");
    QFile zip(zipPath);
    check(zip.open(QIODevice::ReadOnly), "ZIP read failed");
    const auto originalZip = zip.readAll();
    zip.close();
    check(!Services::exportFramesZip({{1, dir.path() + "/missing.png"}}, zipPath).error.isEmpty(),
          "missing ZIP image accepted");
    zip.open(QIODevice::ReadOnly);
    check(zip.readAll() == originalZip, "failed ZIP replaced existing export");
    zip.close();
    check(Services::exportFramesFolder(selected, dir.path()).count == 1 &&
              Services::exportFramesFolder(selected, dir.path()).count == 1,
          "folder collision did not preserve exports");
}
