#pragma once

#include <QFileInfo>
#include <QJsonObject>

namespace ClipboardHubTool::DownloadSort {
QString storageDirectory();
QString formatFor(const QFileInfo& file);
QString destinationFor(const QJsonObject& state, const QString& format, const QJsonObject& rule);
bool validDestination(const QString& destination);
QJsonObject load(const QString& directory, QString* error);
bool save(const QString& directory, const QJsonObject& state, QString* error);
void appendOperation(QJsonObject& state, const QString& action, const QString& source,
                     const QString& target, const QString& error = {});
void recordMove(QJsonObject& state, const QString& action, const QString& source, const QString& target);
bool matchesLast(const QJsonObject& last, const QFileInfo& current);
QString moveFile(const QFileInfo& expected, const QString& folder, QString* error, bool* busy = nullptr);
QString moveLast(const QString& directory, const QString& folder, QString* error);
}
