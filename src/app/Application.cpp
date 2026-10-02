#include "Application.h"
#include <QFontDatabase>
#include <QDir>
#include <QFileInfo>
#include <QCoreApplication>
#include <QDebug>
#include <iostream>

namespace App {

static QString s_mainFontFamily = "Manrope";
static QString s_titleFontFamily = "Outfit";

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
        ":/fonts/Manrope/Manrope-VariableFont_wght.ttf",
        ":/fonts/Manrope/static/Manrope-Regular.ttf",
        ":/fonts/Manrope/static/Manrope-Medium.ttf",
        ":/fonts/Manrope/static/Manrope-SemiBold.ttf",
        ":/fonts/Manrope/static/Manrope-Bold.ttf",
        ":/fonts/Manrope/static/Manrope-ExtraBold.ttf",
        ":/fonts/Manrope/static/Manrope-Light.ttf",
        ":/fonts/Manrope/static/Manrope-ExtraLight.ttf",
        ":/fonts/Outfit/Outfit-VariableFont_wght.ttf",
        ":/fonts/Outfit/static/Outfit-Regular.ttf",
        ":/fonts/Outfit/static/Outfit-Medium.ttf",
        ":/fonts/Outfit/static/Outfit-SemiBold.ttf",
        ":/fonts/Outfit/static/Outfit-Bold.ttf",
        ":/fonts/Outfit/static/Outfit-ExtraBold.ttf",
        ":/fonts/Outfit/static/Outfit-Black.ttf",
        ":/fonts/Outfit/static/Outfit-Light.ttf",
        ":/fonts/Outfit/static/Outfit-ExtraLight.ttf",
        ":/fonts/Outfit/static/Outfit-Thin.ttf"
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
                if (resPath.contains("outfit", Qt::CaseInsensitive)) {
                    s_titleFontFamily = family;
                } else if (resPath.contains("manrope", Qt::CaseInsensitive)) {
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
