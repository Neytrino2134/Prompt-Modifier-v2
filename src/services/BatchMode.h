#pragma once
#include "canvas/NodeEntity.h"
#include <QObject>
#include <QSettings>

namespace Services {
// Global Normal / Batch API switch. The app header, the Task Queue panel, the settings dialog and the generation
// nodes all read and change this one state, so they always agree. It is remembered between runs.
class BatchMode final : public QObject {
    Q_OBJECT
public:
    static BatchMode& instance() {
        static auto* mode = new BatchMode;
        return *mode;
    }
    bool enabled() const { return Canvas::NodeEntity::globalBatchMode(); }
    void set(bool on) {
        if (on == enabled())
            return;
        Canvas::NodeEntity::globalBatchMode() = on;
        QSettings("PromptModifier2", "PromptModifierApp").setValue("generation/batch_mode", on);
        emit changed(on);
    }
    void toggle() { set(!enabled()); }
signals:
    void changed(bool enabled);
private:
    BatchMode() {
        Canvas::NodeEntity::globalBatchMode() =
            QSettings("PromptModifier2", "PromptModifierApp").value("generation/batch_mode", false).toBool();
    }
};
}
