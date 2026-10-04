#include "NodeHeaderSmoke.h"
#include "../app/Application.h"
#include "../app/MainWindow.h"
#include "../serialization/NativeFormat.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <iostream>

bool verifyNodeHeader(App::Application& app, App::MainWindow& main) {
    auto* canvas = main.findChild<UI::CanvasWidget*>();
    auto* header = main.findChild<UI::NodeHeaderOverlay*>();
    auto* rename = main.findChild<QToolButton*>("renameNodeButton");
    auto* collapse = main.findChild<QToolButton*>("collapseNodeButton");
    auto* remove = main.findChild<QToolButton*>("deleteNodeButton");
    auto* title = main.findChild<QLineEdit*>("nodeTitleEditor");
    auto* field = main.findChild<QPlainTextEdit*>("inlineNodeTextEditor");
    auto* tabs = main.findChild<QTabBar*>("canvasTabs");
    auto fail = [&](int line) { std::cerr << "FAIL node header checkpoint " << line << '\n'; app.exit(10); return false; };
    if (!header || !rename || !collapse || !remove || !title || !field || !tabs) return fail(__LINE__);
    const auto exercise = [&](bool source) -> bool {
        auto node = header->attachedNode();
        if (!node || header->isHidden()) return fail(__LINE__);
        const auto fullHeight = node->getBounds().height; const auto id = node->getId();
        const auto count = canvas->getScene().getTotalEntityCount();
        rename->click(); if (title->isHidden()) return fail(__LINE__);
        title->setText("  Заголовок 😀 中文  "); QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier); QApplication::sendEvent(title, &enter);
        if (node->getTitle() != "Заголовок 😀 中文" || !title->isHidden()) return fail(__LINE__);
        rename->click(); title->setText("Cancel me"); QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier); QApplication::sendEvent(title, &escape);
        if (node->getTitle() != "Заголовок 😀 中文") return fail(__LINE__);
        rename->click(); title->setText("   "); QApplication::sendEvent(title, &enter);
        if (node->getTitle() != "Заголовок 😀 中文") return fail(__LINE__);
        field->setPlainText("Pending before collapse 😀"); collapse->click();
        if (!node->isCollapsed() || node->getBounds().height != (source ? 44 : node->getHeaderHeight()) ||
            node->getExpandedHeight() != fullHeight || node->getContentText() != "Pending before collapse 😀" || !field->isHidden() || header->isHidden()) return fail(__LINE__);
        QTemporaryDir temp;
        if (!temp.isValid() || !main.saveCanvas(temp.filePath("collapsed.pmcx"))) return fail(__LINE__);
        QFile file(temp.filePath("collapsed.pmcx")); if (!file.open(QIODevice::ReadOnly)) return fail(__LINE__);
        const auto document = Serialization::NativeFormat::decode(QJsonDocument::fromJson(file.readAll()).object());
        if (!document) return fail(__LINE__);
        if (source) {
            const auto records = document.retained->canvas()[QLatin1String("nodes")].toArray(); bool found = false;
            for (const auto& value : records) if (value[QLatin1String("title")].toString() == "Заголовок 😀 中文") {
                found = value[QLatin1String("isCollapsed")].toBool() && value[QLatin1String("height")].toDouble() == fullHeight;
            }
            if (!found) return fail(__LINE__);
        } else {
            auto saved = std::dynamic_pointer_cast<Canvas::NodeEntity>(document.tabs[0]->scene->getEntity(id));
            if (!saved || !saved->isCollapsed() || saved->getExpandedHeight() != fullHeight || saved->getTitle() != node->getTitle()) return fail(__LINE__);
        }
        const auto tabId = tabs->tabData(tabs->currentIndex()).toString();
        rename->click(); title->setText("Flush title on tab switch 😀"); main.addTab();
        if (node->getTitle() != "Flush title on tab switch 😀" || !header->isHidden() || !main.activateWorkspaceTab(tabId)) return fail(__LINE__);
        if (header->isHidden() || !node->isCollapsed()) return fail(__LINE__);
        remove->click(); if (canvas->getScene().getEntity(id) || !header->isHidden()) return fail(__LINE__);
        canvas->getCommandHistory().undo(); canvas->getScene().select(id);
        if (canvas->getScene().getTotalEntityCount() != count || !node->isCollapsed() || header->isHidden()) return fail(__LINE__);
        canvas->getCommandHistory().undo(); // Undo the title flushed on tab switch.
        canvas->getCommandHistory().undo(); // Undo collapse.
        if (node->isCollapsed() || node->getBounds().height != fullHeight || field->isHidden()) return fail(__LINE__);
        canvas->getCommandHistory().redo(); if (!node->isCollapsed()) return fail(__LINE__);
        collapse->click(); if (node->isCollapsed()) return fail(__LINE__);
        auto* label = main.findChild<QLabel*>("nodeHeaderTitle");
        QMouseEvent doubleClick(QEvent::MouseButtonDblClick, QPointF(10, 10), label->mapToGlobal(QPointF(10, 10)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(label, &doubleClick); if (!node->isCollapsed()) return fail(__LINE__);
        collapse->click(); header->syncGeometry();
        const auto suffix = source ? "source" : "native";
        const auto scale = header->devicePixelRatioF() > 1.5 ? "2x" : "1x";
        header->grab().save(QDir::current().filePath(QString("node-header-%1-%2.png").arg(suffix, scale)));
        return true;
    };
    if (!exercise(false)) return false;
    const auto index = app.arguments().indexOf("--inline-smoke");
    if (index + 1 < app.arguments().size()) {
        if (!main.loadDocument(app.arguments()[index+1], nullptr, false)) return fail(__LINE__);
        main.addTextNode(false);
        const auto before = main.workspace()->snapshot().document->json();
        if (!exercise(true)) return false;
        const auto after = main.workspace()->snapshot().document->json();
        if (before[QLatin1String("settings")] != after[QLatin1String("settings")] || before[QLatin1String("catalogs")] != after[QLatin1String("catalogs")]) return fail(__LINE__);
    }
    std::cout << "PASS native/source header buttons, rename Enter/Escape/empty input, pending body/title flush, collapse/delete Undo/Redo, collapsed .pmcx payload and double-click collapse\n";
    return true;
}
