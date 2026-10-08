#pragma once
#include <QCoreApplication>
#include <QEvent>
#include <QString>
namespace Services::Notifications {
inline QEvent::Type eventType() { static const auto type = static_cast<QEvent::Type>(QEvent::registerEventType()); return type; }
class Event : public QEvent {
public:
    Event(QString message, QString severity, QString filePath) : QEvent(eventType()), message(std::move(message)), severity(std::move(severity)), filePath(std::move(filePath)) {}
    QString message, severity, filePath;
};
inline void post(const QString& message, const QString& severity = "info", const QString& filePath = {}) {
    if (auto* app = QCoreApplication::instance()) QCoreApplication::postEvent(app, new Event(message, severity, filePath));
}
inline void fileSaved(const QString& path, const QString& message = "Файл успешно сохранён") { post(message, "success", path); }
}
