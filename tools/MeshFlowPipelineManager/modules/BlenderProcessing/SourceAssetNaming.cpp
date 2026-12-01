#include "SourceAssetNaming.h"
#include "RetopoBridge.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <algorithm>

namespace MeshFlow::Blender {
namespace {
struct Move {
    QString from;
    QString to;
};
struct JsonEdit {
    QString path;
    QByteArray original;
    QByteArray replacement;
};

QString letters(qsizetype index) {
    QString suffix;
    for (++index; index > 0; index = (index - 1) / 26)
        suffix.prepend(QChar(ushort('A' + (index - 1) % 26)));
    return suffix;
}

bool saveJson(const QString& path, const QByteArray& bytes) {
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}

bool inside(const QFileInfo& info, const QString& parent) {
    return !info.isSymLink() && info.canonicalFilePath().startsWith(parent + '/', Qt::CaseInsensitive);
}

QString legacyManifestName(const QDir& source, const QJsonArray& frames) {
    static const QRegularExpression folderPattern(R"(^(.+)_\d+_(\d+x\d+)$)");
    const auto example = frames.first().toObject().value("file").toString().section('/', 0, 0);
    const auto folder = folderPattern.match(example);
    if (!folder.hasMatch()) return {};
    const auto prefix = folder.captured(1);
    const auto grid = folder.captured(2);
    const QRegularExpression archivePattern(
        "^" + QRegularExpression::escape(prefix) + '_' + QString::number(frames.size()) + '_' + grid +
        R"(_(?<stamp>\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2})\.zip$)",
        QRegularExpression::CaseInsensitiveOption);
    QString timestamp;
    for (const auto& zip : source.entryList(QDir::Files)) {
        const auto match = archivePattern.match(zip);
        if (!match.hasMatch()) continue;
        if (!timestamp.isEmpty()) return {};
        timestamp = match.captured("stamp");
    }
    if (timestamp.isEmpty()) return {};
    const QString mode = grid == "1x1" ? "Batch_Crop" : "Batch_MultiGrid";
    return QStringLiteral("%1_%2_Manifest_%3.json").arg(prefix, mode, timestamp);
}
}

SourceAssetNamingResult normalizeSourceAssets(const QString& packPath, bool dryRun) {
    const QFileInfo packInfo(packPath);
    const QDir pack(packInfo.absoluteFilePath());
    const QFileInfo sourceInfo(pack.filePath("!SourceFiles"));
    if (!packInfo.isAbsolute() || !packInfo.isDir() || !sourceInfo.isDir() ||
        !inside(sourceInfo, packInfo.canonicalFilePath()))
        return {{}, "Choose an absolute pack folder with a local !SourceFiles directory."};
    const QDir source(sourceInfo.absoluteFilePath());
    const auto prefix = defaultAssetName(pack.absolutePath());
    if (prefix.isEmpty()) return {{}, "Cannot derive an asset name from the pack folder."};
    QLockFile lock(source.filePath(".meshflow-source-naming.lock"));
    if (!dryRun && !lock.tryLock())
        return {{}, "Source asset naming is already running or !SourceFiles is not writable."};

    static const QRegularExpression folderPattern(R"(^.+_(\d+)_(\d+[xX]\d+)$)");
    QMap<QString, QString> folders, meshes;
    QList<Move> meshMoves, folderMoves, manifestMoves;
    for (const auto& folder : source.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase)) {
        const auto match = folderPattern.match(folder.fileName());
        if (!match.hasMatch()) continue;
        if (!inside(folder, sourceInfo.canonicalFilePath()))
            return {{}, "Asset folder is a link or lies outside !SourceFiles: " + folder.fileName()};
        const auto stem = prefix + '_' + match.captured(1);
        const auto targetFolder = stem + '_' + match.captured(2).toLower();
        folders.insert(folder.fileName(), targetFolder);
        if (folder.fileName() != targetFolder)
            folderMoves.append({folder.absoluteFilePath(), source.filePath(targetFolder)});

        QFileInfoList glbs;
        const QDir asset(folder.absoluteFilePath());
        for (const auto& file : asset.entryInfoList(QDir::Files, QDir::Name | QDir::IgnoreCase)) {
            if (file.suffix().compare("glb", Qt::CaseInsensitive) != 0) continue;
            if (!inside(file, folder.canonicalFilePath()))
                return {{}, "GLB is a link or lies outside its asset folder: " + file.absoluteFilePath()};
            glbs.append(file);
        }

        QStringList targets;
        for (qsizetype i = 0; i < glbs.size(); ++i)
            targets.append(stem + (glbs.size() == 1 ? QString() : "_" + letters(i)) + ".glb");
        QMap<QString, QString> assigned;
        // Keep existing letter assignments when a pack is prepared again.
        for (const auto& file : glbs) {
            for (auto target = targets.begin(); target != targets.end(); ++target) {
                if (file.fileName().compare(*target, Qt::CaseInsensitive) != 0) continue;
                assigned.insert(file.fileName(), *target);
                targets.erase(target);
                break;
            }
        }
        for (const auto& file : glbs) {
            const auto target = assigned.contains(file.fileName()) ? assigned.value(file.fileName()) : targets.takeFirst();
            meshes.insert(folder.fileName() + '/' + file.fileName(), targetFolder + '/' + target);
            if (file.fileName() != target) meshMoves.append({file.absoluteFilePath(), asset.filePath(target)});
        }
    }

    const auto updateReference = [&](QString path) {
        auto relative = QDir::fromNativeSeparators(path);
        QString sourcePrefix;
        if (relative.startsWith(source.absolutePath() + '/', Qt::CaseInsensitive))
            sourcePrefix = relative.left(source.absolutePath().size() + 1);
        else if (relative.startsWith("!SourceFiles/"))
            sourcePrefix = "!SourceFiles/";
        relative.remove(0, sourcePrefix.size());
        auto updated = meshes.value(relative, relative);
        const auto folder = relative.section('/', 0, 0);
        if (updated == relative && folders.contains(folder)) updated = folders.value(folder) + relative.mid(folder.size());
        if (updated == relative) return path;
        return sourcePrefix + updated;
    };

    QList<JsonEdit> edits;
    QString jsonError;
    const auto updateJson = [&](const QFileInfo& info, const auto& update) {
        if (!inside(info, packInfo.canonicalFilePath())) {
            jsonError = "Manifest is a link or lies outside the pack: " + info.fileName();
            return;
        }
        QFile file(info.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) {
            jsonError = file.errorString();
            return;
        }
        const auto bytes = file.readAll();
        const auto document = QJsonDocument::fromJson(bytes);
        if (!document.isObject()) {
            jsonError = "Invalid pack manifest: " + info.absoluteFilePath();
            return;
        }
        auto object = document.object();
        update(object);
        if (object != document.object())
            edits.append({file.fileName(), bytes, QJsonDocument(object).toJson()});
    };
    const auto updateFields = [&](QJsonObject row, const QStringList& keys) {
        for (const auto& key : keys) {
            if (row.value(key).isString()) row[key] = updateReference(row.value(key).toString());
        }
        return row;
    };
    const auto updateRows = [&](QJsonObject& object, const QString& list, const QStringList& keys) {
        if (!object.value(list).isArray()) return;
        QJsonArray rows;
        for (const auto& row : object.value(list).toArray())
            rows.append(row.isObject() ? QJsonValue(updateFields(row.toObject(), keys)) : row);
        object[list] = rows;
    };
    const auto updateFrameManifest = [&](const QFileInfo& info, bool inPackRoot) {
        updateJson(info, [&](QJsonObject& object) {
            if (object.value("format").toString() != "PromptModifier2.Frames") return;
            const auto frames = object.value("frames").toArray();
            if (frames.isEmpty()) return;
            if (inPackRoot && std::none_of(frames.begin(), frames.end(), [&](const auto& frame) {
                return folders.contains(frame.toObject().value("file").toString().section('/', 0, 0));
            })) return;
            auto name = info.fileName() == "manifest.json" ? legacyManifestName(source, frames) : QString();
            if (name.isEmpty()) name = info.fileName();
            const auto target = source.filePath(name);
            if (info.absoluteFilePath() != target) manifestMoves.append({info.absoluteFilePath(), target});
            updateRows(object, "frames", {"file"});
        });
    };
    // Frame manifests come with or without a time stamp; other JSON files are told apart by "format".
    const QStringList frameManifestPatterns{"manifest.json", "*_Manifest.json", "*_Manifest_*.json"};
    for (const auto& directory : {source, pack}) {
        for (const auto& info : directory.entryInfoList(frameManifestPatterns, QDir::Files)) {
            updateFrameManifest(info, directory == pack);
            if (!jsonError.isEmpty()) return {{}, jsonError};
        }
    }
    for (const auto& info : pack.entryInfoList({"pack.layout.json", "*_import_manifest.json"}, QDir::Files)) {
        updateJson(info, [&](QJsonObject& object) {
            if (info.fileName() != "pack.layout.json") {
                updateRows(object, "files", {"folder", "file"});
                return;
            }
            updateRows(object, "moves", {"destination"});
            auto moves = object.value("moves").toArray();
            for (const auto& move : manifestMoves) {
                auto from = pack.relativeFilePath(move.from);
                const auto to = pack.relativeFilePath(move.to);
                if (!from.contains('/')) {
                    moves.append(QJsonObject{{"source", from}, {"destination", to}});
                    continue;
                }
                for (qsizetype i = 0; i < moves.size(); ++i) {
                    auto row = moves.at(i).toObject();
                    if (row.value("destination").toString() != from) continue;
                    row["destination"] = to;
                    moves[i] = row;
                }
            }
            if (moves != object.value("moves").toArray()) object["moves"] = moves;
        });
        if (!jsonError.isEmpty()) return {{}, jsonError};
    }

    QSet<QString> folderTargets;
    for (const auto& name : folders) {
        if (folderTargets.contains(name.toCaseFolded()))
            return {{}, "Asset folders would have the same target name: " + name};
        folderTargets.insert(name.toCaseFolded());
    }
    QJsonArray changes;
    for (const auto& group : {meshMoves, folderMoves, manifestMoves}) {
        QSet<QString> sources, targets;
        for (const auto& move : group) sources.insert(move.from.toCaseFolded());
        for (const auto& move : group) {
            const QFileInfo target(move.to);
            const auto key = move.to.toCaseFolded();
            if (targets.contains(key) || ((target.exists() || target.isSymLink()) && !sources.contains(key)))
                return {{}, "Asset naming target already exists: " + move.to};
            targets.insert(key);
            changes.append(QJsonObject{{"from", pack.relativeFilePath(move.from)},
                                       {"to", pack.relativeFilePath(move.to)}});
        }
    }
    QJsonArray updatedManifests;
    for (const auto& edit : edits) updatedManifests.append(pack.relativeFilePath(edit.path));
    QJsonObject result{{"folders", folderMoves.size()}, {"glbs", meshMoves.size()},
                       {"manifest_renames", manifestMoves.size()}, {"changes", changes},
                       {"updated_manifests", updatedManifests}, {"dry_run", dryRun}};
    if (dryRun) return {result, {}};

    QList<Move> performed;
    QList<JsonEdit> written;
    const auto rename = [&](const Move& move) {
        if (!QDir().rename(move.from, move.to)) return false;
        performed.append(move);
        return true;
    };
    const auto apply = [&](const QList<Move>& group) -> QString {
        QList<Move> staged;
        for (const auto& move : group) {
            const auto stage = QFileInfo(move.from).absoluteDir().filePath(
                ".meshflow-rename-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
            if (!rename({move.from, stage})) return move.from;
            staged.append({stage, move.to});
        }
        for (const auto& move : staged) if (!rename(move)) return move.to;
        return {};
    };
    const auto rollback = [&](const QString& failure) -> SourceAssetNamingResult {
        QStringList errors;
        for (auto move = performed.crbegin(); move != performed.crend(); ++move)
            if (!QDir().rename(move->to, move->from)) errors << move->to;
        for (const auto& edit : written)
            if (!saveJson(edit.path, edit.original)) errors << edit.path;
        return {result, errors.isEmpty() ? failure : failure + "\nRollback incomplete: " + errors.join(", ")};
    };
    for (const auto& edit : edits) {
        if (!saveJson(edit.path, edit.replacement)) return rollback("Cannot update manifest: " + edit.path);
        written.append(edit);
    }
    for (const auto& group : {meshMoves, folderMoves, manifestMoves}) {
        const auto failure = apply(group);
        if (!failure.isEmpty()) return rollback("Cannot rename source asset: " + failure);
    }
    return {result, {}};
}
}
