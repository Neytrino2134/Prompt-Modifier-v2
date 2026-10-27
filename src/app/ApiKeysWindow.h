#pragma once
#include "ApiKeyFields.h"
#include <QDialog>

namespace UI {
// Standalone "keys and authentication" window; shares storage and live sync with the Settings API tab.
class ApiKeysWindow final : public QDialog {
public:
    explicit ApiKeysWindow(QWidget* parent = nullptr);
private:
    void testGeminiKey();
    ApiKeyFields m_fields;
};
}
