#pragma once
#include "GenerationQueue.h"
#include <QSet>
namespace Services {
class GenerationStatistics : public QObject {
    Q_OBJECT
public:
    static GenerationStatistics& instance();
    GenerationStatistics(GenerationQueue& queue,const QString& path,QObject* parent=nullptr);
    const QJsonArray& records() const {return m_records;}
    void synchronize(bool includeSeen=false);
    void clear();
    static bool is3D(const GenerationTask& task);
signals:
    void changed();
private:
    GenerationQueue& m_queue;QString m_path;QJsonArray m_records;QSet<QString> m_seen;bool m_valid=true;
    bool persist();
};
}
