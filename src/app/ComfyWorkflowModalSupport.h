#pragma once
#include "ComfyWorkflowModal.h"
#include "ImageViewerModal.h"
#include "../services/ComfyWorkflow.h"
#include "../services/ImageExecutionService.h"
#include "../services/GenerationQueue.h"
#include <QFileInfo>
#include <QFileDialog>
#include <QDesktopServices>
#include <QUrl>
#include <QMessageBox>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QPixmap>
#include <QImageReader>
#include <QUuid>
#include <QGroupBox>
#include <QFormLayout>
#include <QSplitter>
#include <QRegularExpression>

namespace UI {
namespace {
QJsonObject imageBindingsFromFields(QLineEdit *const *nodes, QLineEdit *const *inputs) {
    QJsonObject bindings;
    const QStringList roles{"a", "b", "mask"};
    for (int i = 0; i < 3; ++i) {
        const auto ids = nodes[i]->text().split(QRegularExpression("[,;\\s]+"), Qt::SkipEmptyParts);
        const auto names = inputs[i]->text().split(QRegularExpression("[,;\\s]+"), Qt::SkipEmptyParts);
        QJsonArray list;
        for (int j = 0; j < ids.size(); ++j)
            list.append(QJsonObject{{"nodeId", ids[j]},
                                    {"input", names.size() == 1 ? names.first() : names.value(j, "image")}});
        if (list.size() == 1)
            bindings[roles[i]] = list.first();
        else if (!list.isEmpty())
            bindings[roles[i]] = list;
    }
    return bindings;
}
} // namespace

} // namespace UI
