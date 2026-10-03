#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QObject>
#include <QString>
#include <QDateTime>
#include <vector>
#include <mutex>
#include <memory>

namespace Services {

enum class LogLevel {
    Info,
    Success,
    Warning,
    Error
};

struct LogEntry {
    QString id;
    qint64 timestamp{0};
    LogLevel level{LogLevel::Info};
    QString tag;
    QString message;
    QString details;
};

class LogService : public QObject {
    Q_OBJECT

public:
    static LogService& instance();

    void addLog(LogLevel level, const QString& tag, const QString& message, const QString& details = "");
    void logInfo(const QString& tag, const QString& message, const QString& details = "");
    void logSuccess(const QString& tag, const QString& message, const QString& details = "");
    void logWarning(const QString& tag, const QString& message, const QString& details = "");
    void logError(const QString& tag, const QString& message, const QString& details = "");

    std::vector<LogEntry> getLogs() const;
    void clearLogs();

signals:
    void logAdded(const LogEntry& entry);
    void logsCleared();

private:
    explicit LogService(QObject* parent = nullptr);
    ~LogService() override = default;

    mutable std::mutex m_mutex;
    std::vector<LogEntry> m_logs;
};

} // namespace Services
