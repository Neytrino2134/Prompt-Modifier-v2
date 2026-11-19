#pragma once
#include <QList>
#include <QString>
#include <QStringList>

namespace MeshFlow::Package {
// A preset fixes which categories are packed, how archives are named, the compression,
// the exclusion list and the structure rule. "Custom" keeps whatever the user set.
struct Preset {
    QString id;
    QString title;
    QString description;
    QStringList categories;   // Category keys included by default
    QString nameTemplate;
    int compressionLevel=6;
    QStringList exclusions;
    bool preserveFolderStructure=true;
    bool custom=false;
};
QStringList defaultExclusions();
const QList<Preset>& presets();
const Preset* preset(const QString& id);
}
