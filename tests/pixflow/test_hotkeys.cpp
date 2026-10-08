#include <cassert>
#include <iostream>
#include <QTemporaryFile>
#include <QSettings>
#include "../../src/pixflow/hotkeys/HotkeyManager.h"

using namespace QuickCanvas;

int runHotkeyTests() {
    std::cout << "[TEST] Running Hotkey & Keymap Tests..." << std::endl;

    // Clean up any previously saved test keys
    {
        QSettings s("PromptModifier", "ImageEditor");
        s.beginGroup("Keymap");
        s.remove("test.brush");
        s.remove("test.eraser");
        s.remove("test.save");
        s.endGroup();
    }

    auto& hk = HotkeyManager::instance();

    // 1. Registration
    bool brushExecuted = false;
    hk.registerCommand("test.brush", "Инструменты", "Кисть (Brush)", "Рисование кистью", QKeySequence("B"), [&brushExecuted]() {
        brushExecuted = true;
    });

    hk.registerCommand("test.eraser", "Инструменты", "Ластик (Eraser)", "Стирание пикселей", QKeySequence("E"), nullptr);
    hk.registerCommand("test.save", "Файл", "Сохранить", "Сохранение документа", QKeySequence("Ctrl+S"), nullptr);

    hk.resetShortcut("test.brush");
    hk.setQuickFavorite("test.brush", false);

    if (!hk.hasCommand("test.brush") || !hk.hasCommand("test.eraser") || !hk.hasCommand("test.save")) {
        std::cerr << "Command registration failed!" << std::endl;
        return 1;
    }

    const auto* cmd = hk.getCommand("test.brush");
    if (!cmd || cmd->name != "Кисть (Brush)" || cmd->currentShortcut != QKeySequence("B")) {
        std::cerr << "Command verification failed!" << std::endl;
        return 1;
    }

    // 2. Execution
    hk.executeCommand("test.brush");
    if (!brushExecuted) {
        std::cerr << "Command execution failed!" << std::endl;
        return 1;
    }

    // 3. Shortcut Reassignment
    hk.setShortcut("test.brush", QKeySequence("Shift+B"));
    if (hk.getCommand("test.brush")->currentShortcut != QKeySequence("Shift+B")) {
        std::cerr << "Shortcut reassignment failed!" << std::endl;
        return 1;
    }

    // 4. Conflict Detection
    auto conflicts = hk.findConflicts(QKeySequence("Shift+B"), "test.other");
    if (conflicts.isEmpty()) {
        std::cerr << "Conflict detection failed!" << std::endl;
        return 1;
    }

    auto noConflicts = hk.findConflicts(QKeySequence("Shift+B"), "test.brush");
    if (!noConflicts.isEmpty()) {
        std::cerr << "Self-conflict exclusion failed!" << std::endl;
        return 1;
    }

    // 5. Quick Favorites
    if (hk.isQuickFavorite("test.brush")) {
        std::cerr << "Initial quick favorite state should be false!" << std::endl;
        return 1;
    }
    hk.setQuickFavorite("test.brush", true);
    if (!hk.isQuickFavorite("test.brush") || hk.getQuickFavorites().isEmpty()) {
        std::cerr << "Set quick favorite failed!" << std::endl;
        return 1;
    }

    hk.toggleQuickFavorite("test.brush");
    if (hk.isQuickFavorite("test.brush")) {
        std::cerr << "Toggle quick favorite failed!" << std::endl;
        return 1;
    }

    // 6. Reset Single Shortcut
    hk.resetShortcut("test.brush");
    if (hk.getCommand("test.brush")->currentShortcut != QKeySequence("B")) {
        std::cerr << "Reset single shortcut failed!" << std::endl;
        return 1;
    }

    // 7. Clear Shortcut
    hk.clearShortcut("test.brush");
    if (!hk.getCommand("test.brush")->currentShortcut.isEmpty()) {
        std::cerr << "Clear shortcut failed!" << std::endl;
        return 1;
    }

    // 8. Reset All
    hk.resetAllToDefaults();
    if (hk.getCommand("test.brush")->currentShortcut != QKeySequence("B")) {
        std::cerr << "Reset all shortcuts failed!" << std::endl;
        return 1;
    }

    // 9. Export and Import JSON
    QTemporaryFile tempFile;
    if (tempFile.open()) {
        QString path = tempFile.fileName();
        tempFile.close();

        hk.setShortcut("test.brush", QKeySequence("Ctrl+Alt+B"));
        hk.setQuickFavorite("test.brush", true);

        bool exported = hk.exportToFile(path);
        if (!exported) {
            std::cerr << "Export to JSON failed!" << std::endl;
            return 1;
        }

        hk.resetAllToDefaults();
        if (hk.getCommand("test.brush")->currentShortcut != QKeySequence("B")) {
            std::cerr << "Reset after export failed!" << std::endl;
            return 1;
        }

        bool imported = hk.importFromFile(path);
        if (!imported || hk.getCommand("test.brush")->currentShortcut != QKeySequence("Ctrl+Alt+B") || !hk.isQuickFavorite("test.brush")) {
            std::cerr << "Import from JSON failed!" << std::endl;
            return 1;
        }
    }

    // Clean up test keys
    {
        QSettings s("PromptModifier", "ImageEditor");
        s.beginGroup("Keymap");
        s.remove("test.brush");
        s.remove("test.eraser");
        s.remove("test.save");
        s.endGroup();
    }

    std::cout << "[PASS] All Hotkey & Keymap Tests Passed!" << std::endl;
    return 0;
}
