#include "LogService.h"
#include <QUuid>

namespace Services {

LogService& LogService::instance() {
    static LogService s_instance;
    return s_instance;
}

LogService::LogService(QObject* parent)
    : QObject(parent) {
    // Initial welcome log
    logInfo("System", "Prompt Modifier v2.0 initialized. Ready.");
}

void LogService::addLog(LogLevel level, const QString& tag, const QString& message, const QString& details) {
    LogEntry entry;
    entry.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    entry.timestamp = QDateTime::currentMSecsSinceEpoch();
    entry.level = level;
    entry.tag = tag;
    entry.message = message;
    entry.details = details;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_logs.push_back(entry);
        if (m_logs.size() > 500) {
            m_logs.erase(m_logs.begin(), m_logs.begin() + 100);
        }
    }

    emit logAdded(entry);
}

void LogService::logInfo(const QString& tag, const QString& message, const QString& details) {
    addLog(LogLevel::Info, tag, message, details);
}

void LogService::logSuccess(const QString& tag, const QString& message, const QString& details) {
    addLog(LogLevel::Success, tag, message, details);
}

void LogService::logWarning(const QString& tag, const QString& message, const QString& details) {
    addLog(LogLevel::Warning, tag, message, details);
}

void LogService::logError(const QString& tag, const QString& message, const QString& details) {
    addLog(LogLevel::Error, tag, message, details);
}

std::vector<LogEntry> LogService::getLogs() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_logs;
}

void LogService::clearLogs() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_logs.clear();
    }
    emit logsCleared();
}

} // namespace Services
