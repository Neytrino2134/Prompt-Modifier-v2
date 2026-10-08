#pragma once

#include <QWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QComboBox>
#include <QTreeWidget>
#include <QButtonGroup>
#include "../hotkeys/HotkeyManager.h"

namespace QuickCanvas {

enum class KeymapSearchMode {
    ByName,
    ByKeyBinding
};

class KeymapWidget : public QWidget {
    Q_OBJECT

public:
    explicit KeymapWidget(QWidget* parent = nullptr);
    ~KeymapWidget() override = default;

public slots:
    void refreshKeymapList();
    void resetAllToDefaults();
    void exportKeymap();
    void importKeymap();

private slots:
    void onSearchTextChanged(const QString& text);
    void onSearchModeChanged(int id);
    void onCategoryFilterChanged(int index);

private:
    void setupUI();
    void populateTree();
    QWidget* createRowWidget(const CommandInfo& cmd);

    KeymapSearchMode m_searchMode{KeymapSearchMode::ByName};
    QButtonGroup* m_searchModeGroup{nullptr};
    QPushButton* m_btnModeName{nullptr};
    QPushButton* m_btnModeKey{nullptr};
    QLineEdit* m_searchEdit{nullptr};
    QComboBox* m_categoryCombo{nullptr};
    QTreeWidget* m_treeWidget{nullptr};

    QPushButton* m_btnResetAll{nullptr};
    QPushButton* m_btnExport{nullptr};
    QPushButton* m_btnImport{nullptr};

    QKeySequence m_filterKeySequence;
};

} // namespace QuickCanvas
