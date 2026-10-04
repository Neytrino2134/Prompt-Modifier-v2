#pragma once
#include <QDialog>
#include <QListWidget>
#include <QTableWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>
#include <QPlainTextEdit>
#include <QLineEdit>
#include "../canvas/NodeEntity.h"
#include "../commands/EditorSettingsCommand.h"
#include <functional>
namespace UI {
class ImageEditorSettingsDialog : public QDialog {
public:
    explicit ImageEditorSettingsDialog(std::shared_ptr<Canvas::NodeEntity> node,QWidget* parent=nullptr,std::function<bool(const Commands::EditorSettingsState&)> commit={});
private:
    void apply();
    QWidget* imageList(const QString& title,const std::vector<std::string>& images,bool checked,QListWidget** target);
    std::shared_ptr<Canvas::NodeEntity> m_node,m_liveNode;
    std::function<bool(const Commands::EditorSettingsState&)> m_commit;
    QListWidget *m_inputA{},*m_inputB{};
    QTableWidget* m_prompts{};
    QLineEdit *m_title{},*m_mask{},*m_outpaintTemplate{};
    QPlainTextEdit* m_prompt{};
    QComboBox *m_model{},*m_ratio{},*m_resolution{};
    QSpinBox *m_count{},*m_start{},*m_end{};
    QCheckBox *m_sequence{},*m_combine{},*m_framePrompt{},*m_editPrompt{},*m_fit{},*m_outpaint{},*m_crop{},*m_autoSave{},*m_batch{},*m_zip{};
};
}
