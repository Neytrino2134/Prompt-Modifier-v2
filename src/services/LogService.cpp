#include "LogService.h"
#include <QUuid>
#include <QStandardPaths>
#include <QFile>
#include <QSaveFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

namespace Services {
namespace {
QString logPath() { return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/system-log.json"; }
void saveLogs(const std::vector<LogEntry>& logs) {
    QJsonArray entries;
    for(const auto& e:logs)entries.append(QJsonObject{{"id",e.id},{"timestamp",e.timestamp},{"level",int(e.level)},
        {"tag",e.tag},{"message",e.message},{"details",e.details}});
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    QSaveFile file(logPath());
    const auto bytes=QJsonDocument(entries).toJson(QJsonDocument::Compact);
    if(file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size())file.commit();
}
}

LogService& LogService::instance() {
    static LogService s_instance;
    return s_instance;
}

LogService::LogService(QObject* parent)
    : QObject(parent) {
    QFile file(logPath());
    if(file.open(QIODevice::ReadOnly)) {
        const auto entries=QJsonDocument::fromJson(file.readAll()).array();
        for(const auto& value:entries) {
            const auto e=value.toObject();const int level=e["level"].toInt(-1);
            if(level<0 || level>int(LogLevel::Error))continue;
            m_logs.push_back({e["id"].toString(),e["timestamp"].toInteger(),LogLevel(level),e["tag"].toString(),e["message"].toString(),e["details"].toString()});
        }
        if(m_logs.size()>500)m_logs.erase(m_logs.begin(),m_logs.end()-500);
    }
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
        saveLogs(m_logs);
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
        saveLogs(m_logs);
    }
    emit logsCleared();
}

} // namespace Services
