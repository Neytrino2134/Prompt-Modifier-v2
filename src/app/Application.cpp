#include "Application.h"
#include <QFontDatabase>
#include <QDir>
#include <QFileInfo>
#include <QCoreApplication>
#include <QDebug>
#include <iostream>

namespace App {

static QString s_mainFontFamily = "Alleyn";
static QString s_titleFontFamily = "Artegra Sans Extended";

QString Application::getMainFontFamily() {
    return s_mainFontFamily;
}

QString Application::getTitleFontFamily() {
    return s_titleFontFamily;
}

QFont Application::getMainFont(float pointSize, QFont::Weight weight, bool italic) {
    QFont font(s_mainFontFamily);
    font.setPointSizeF(pointSize);
    font.setWeight(weight);
    font.setItalic(italic);
    // Enable high-quality ClearType / subpixel antialiasing & hinting
    font.setStyleStrategy(static_cast<QFont::StyleStrategy>(
        QFont::PreferAntialias | QFont::PreferQuality
    ));
    font.setHintingPreference(QFont::PreferFullHinting);
    return font;
}

QFont Application::getTitleFont(float pointSize, QFont::Weight weight) {
    QFont font(s_titleFontFamily);
    font.setPointSizeF(pointSize);
    font.setWeight(weight);
    // Enable high-quality ClearType / subpixel antialiasing & hinting
    font.setStyleStrategy(static_cast<QFont::StyleStrategy>(
        QFont::PreferAntialias | QFont::PreferQuality
    ));
    font.setHintingPreference(QFont::PreferFullHinting);
    return font;
}

void Application::loadApplicationFonts() {
    QStringList fontResources = {
        ":/fonts/artegrasansextended-black.otf",
        ":/fonts/Alleyn/Alleyn-Regular.ttf",
        ":/fonts/Alleyn/Alleyn-RegularItalic.ttf",
        ":/fonts/Alleyn/Alleyn-Medium.ttf",
        ":/fonts/Alleyn/Alleyn-MediumItalic.ttf",
        ":/fonts/Alleyn/Alleyn-Semibold.ttf",
        ":/fonts/Alleyn/Alleyn-SemiboldItalic.ttf",
        ":/fonts/Alleyn/Alleyn-Bold.ttf",
        ":/fonts/Alleyn/Alleyn-BoldItalic.ttf",
        ":/fonts/Alleyn/Alleyn-Light.ttf",
        ":/fonts/Alleyn/Alleyn-LightItalic.ttf",
        ":/fonts/Alleyn/Alleyn-Book.ttf",
        ":/fonts/Alleyn/Alleyn-BookItalic.ttf"
    };

    QString appDir = QCoreApplication::applicationDirPath();
    QStringList diskFallbacks = {
        appDir + "/Fonts",
        appDir + "/../Fonts",
        appDir + "/../../Fonts",
        "Fonts",
        "d:/Projects/Prompt-Modifier-v2/Fonts"
    };

    for (const QString& resPath : fontResources) {
        int id = QFontDatabase::addApplicationFont(resPath);
        if (id == -1) {
            QString relPath = resPath.mid(8); // strip ":/fonts/"
            for (const QString& dir : diskFallbacks) {
                QString fullPath = dir + "/" + relPath;
                if (QFileInfo::exists(fullPath)) {
                    id = QFontDatabase::addApplicationFont(fullPath);
                    if (id != -1) break;
                }
            }
        }

        if (id != -1) {
            QStringList families = QFontDatabase::applicationFontFamilies(id);
            if (!families.isEmpty()) {
                QString family = families.first();
                if (resPath.contains("artegra", Qt::CaseInsensitive)) {
                    s_titleFontFamily = family;
                } else if (resPath.contains("alleyn", Qt::CaseInsensitive)) {
                    s_mainFontFamily = family;
                }
            }
        }
    }

    // Configure global application font with ClearType / Subpixel antialiasing
    QFont defaultFont = getMainFont(10.0f, QFont::Normal);
    setFont(defaultFont);
}

Application::Application(int& argc, char** argv)
    : QApplication(argc, argv) {
    setApplicationName("PromptModifier2");
    setApplicationVersion("0.1.0");
    setOrganizationName("PromptModifier2");

    loadApplicationFonts();
}

bool Application::initialize() {
    m_mainWindow = std::make_unique<MainWindow>();
    m_mainWindow->show();
    return true;
}

} // namespace App
