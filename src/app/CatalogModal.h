#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QDialog>
#include <QString>
#include <QVector>
#include <QLineEdit>
#include <QTabWidget>
#include <QListWidget>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <memory>
#include "../canvas/NodeEntity.h"

namespace UI {

struct CatalogEntry {
    QString id;
    QString title;
    QString category;
    QString description;
    QString promptSnippet;
    Canvas::NodeKind defaultKind;
    QString icon;
};

class CatalogModal : public QDialog {
    Q_OBJECT

public:
    explicit CatalogModal(QWidget* parent = nullptr);
    ~CatalogModal() override = default;

    CatalogEntry getSelectedEntry() const { return m_selectedEntry; }
    bool isEntrySelected() const { return m_hasSelection; }

signals:
    void spawnPresetRequested(const CatalogEntry& entry);

protected:
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private slots:
    void onSearchTextChanged(const QString& query);
    void onItemDoubleClicked(QListWidgetItem* item);
    void onAddClicked();

private:
    void setupUi();
    void updateWindowShape();
    void populatePresets();
    void filterList(QListWidget* list, const QString& query, const QString& category);

    QWidget* m_windowOutline{nullptr};
    QLineEdit* m_searchEdit{nullptr};
    QTabWidget* m_tabWidget{nullptr};
    QListWidget* m_groupsList{nullptr};
    QListWidget* m_charactersList{nullptr};
    QListWidget* m_promptsList{nullptr};
    QListWidget* m_sequencesList{nullptr};

    QLabel* m_previewTitle{nullptr};
    QLabel* m_previewDesc{nullptr};
    QLabel* m_previewSnippet{nullptr};
    QPushButton* m_addBtn{nullptr};
    QPushButton* m_closeBtn{nullptr};

    QVector<CatalogEntry> m_entries;
    CatalogEntry m_selectedEntry;
    bool m_hasSelection{false};
};

} // namespace UI
