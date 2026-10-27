#pragma once

#include <QApplication>
#include <QFont>
#include <QString>
#include <QStringList>
#include <memory>
#include <QPointer>
#include <QElapsedTimer>
#include <QPoint>
#include "MainWindow.h"

namespace App {

class Application : public QApplication {
    Q_OBJECT

public:
    Application(int& argc, char** argv);
    ~Application() override = default;

    bool initialize(bool restorePreviousSession = true);
    void showStartupWelcome(bool animateIn = false);
    bool notify(QObject* receiver, QEvent* event) override;
    MainWindow* mainWindow() const { return m_mainWindow.get(); }

    static QString getMainFontFamily();
    static float getMainFontSize();
    static void setMainFontFamily(const QString& family, float pointSize = -1.0f);
    static QString getMainFontStyle();
    static void setMainFontStyle(const QString& style);
    static QString getTitleFontFamily();
    static void setTitleFontFamily(const QString& family);
    static QStringList getAvailableFontFamilies();

    static QFont getMainFont(float pointSize = -1.0f, QFont::Weight weight = QFont::Normal, bool italic = false);
    static QFont getTitleFont(float pointSize = 13.5f, QFont::Weight weight = QFont::Bold);

signals:
    void startupWelcomeVisible();
    void fontChanged(const QString& family, float size);

private:
    void loadApplicationFonts();

    std::unique_ptr<MainWindow> m_mainWindow;
    QPointer<QWidget> m_nativeDoubleClickTarget;
    QElapsedTimer m_nativeDoubleClickClock;
    QPoint m_nativeDoubleClickPosition;
};

} // namespace App
