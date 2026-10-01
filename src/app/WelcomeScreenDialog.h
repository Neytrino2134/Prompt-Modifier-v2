#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>

namespace UI {

enum class QuickTemplate {
    CyberpunkScene,
    CharacterConceptSheet,
    ImageInpaintingWorkflow,
    VideoStoryboardChaining
};

class WelcomeScreenDialog : public QDialog {
    Q_OBJECT

public:
    explicit WelcomeScreenDialog(QWidget* parent = nullptr);
    ~WelcomeScreenDialog() override = default;

    QuickTemplate getSelectedTemplate() const { return m_selectedTemplate; }
    bool isTemplateSelected() const { return m_templateSelected; }

signals:
    void templateChosen(QuickTemplate tmpl);

private slots:
    void onSelectTemplate(QuickTemplate tmpl);

private:
    void setupUi();
    QWidget* createTemplateCard(const QString& icon, const QString& title, const QString& desc, QuickTemplate tmpl);

    QuickTemplate m_selectedTemplate{QuickTemplate::CyberpunkScene};
    bool m_templateSelected{false};
};

} // namespace UI
