#pragma once
#include "services/ModelCatalog.h"
#include <QComboBox>
#include <QStandardItemModel>

namespace UI {
inline void populateSpeechModels(QComboBox* combo) {
    combo->clear();
    for(const QString& provider:{QStringLiteral("Google"),QStringLiteral("OpenAI")}) {
        combo->addItem(provider);
        if(auto* items=qobject_cast<QStandardItemModel*>(combo->model()))items->item(combo->count()-1)->setEnabled(false);
        for(const auto& id:Services::Models::speech()) {
            if(id.startsWith("gemini-")==(provider=="Google"))combo->addItem(Services::Models::speechLabel(id),id);
        }
    }
    combo->setCurrentIndex(combo->findData(Services::Models::speechDefault()));
}
}
