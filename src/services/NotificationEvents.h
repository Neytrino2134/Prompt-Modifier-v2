#pragma once
#include <QCoreApplication>
#include <QEvent>
#include <QString>
namespace Services::Notifications {
inline QEvent::Type eventType() { static const auto type = static_cast<QEvent::Type>(QEvent::registerEventType()); return type; }
class Event : public QEvent {
public:
    Event(QString message, QString severity, QString filePath,bool important=false) : QEvent(eventType()), message(std::move(message)), severity(std::move(severity)), filePath(std::move(filePath)),important(important) {}
    QString message, severity, filePath;
    bool important;
};
inline void post(const QString& message, const QString& severity = "info", const QString& filePath = {},bool important=false) {
    if (auto* app = QCoreApplication::instance()) QCoreApplication::postEvent(app, new Event(message, severity, filePath,important||!filePath.isEmpty()));
}
inline QString& lastSavedPath() { static QString path; return path; }
inline void fileSaved(const QString& path, const QString& message = "Файл успешно сохранён") { if(!path.isEmpty())lastSavedPath()=path; post(message, "success", path); }
}
