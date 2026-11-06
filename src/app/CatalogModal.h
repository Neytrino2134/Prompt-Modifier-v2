#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QDialog>
#include <QSplitter>
#include <QShowEvent>
#include <QString>
#include <QVector>
#include <QLineEdit>
#include <QTabWidget>
#include <QPlainTextEdit>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <memory>
#include "CatalogExplorerPage.h"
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
    QString filePath;
    bool workflowGroup{false}; // promptSnippet holds a canvas group payload (CanvasWidget::insertGroupPayload)
};

class CatalogModal : public QDialog {
    Q_OBJECT

public:
    explicit CatalogModal(QWidget* parent = nullptr);
    ~CatalogModal() override = default;

    CatalogEntry getSelectedEntry() const { return m_selectedEntry; }
    bool isEntrySelected() const { return m_hasSelection; }
    // Rebuilds an entry from the JSON carried by a catalog drag (see kCatalogSpawnMime).
    static CatalogEntry entryFromJson(const QJsonObject& object);

signals:
    void spawnPresetRequested(const CatalogEntry& entry);

protected:
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
    void showEvent(QShowEvent* event) override;

private slots:
    void onSearchTextChanged(const QString& query);
    void onAddClicked();

private:
    void setupUi();
    void updateWindowShape();
    void populatePresets();
    CatalogEntry entryFor(const Services::PromptLibraryItem& item,const QString& category) const;
    void selectEntry(const CatalogEntry& entry);

    QWidget* m_windowOutline{nullptr};
    QSplitter* m_splitter{nullptr};
    bool m_splitterSized{false};
    QLineEdit* m_searchEdit{nullptr};
    QTabWidget* m_tabWidget{nullptr};
    QVector<CatalogExplorerPage*> m_pages;
    QVector<Services::PromptLibrary*> m_libraries;

    QLabel* m_previewTitle{nullptr};
    QLabel* m_previewDesc{nullptr};
    QPlainTextEdit* m_previewSnippet{nullptr};
    QPushButton* m_openFile{nullptr};
    QPushButton* m_addBtn{nullptr};

    QVector<CatalogEntry> m_entries;
    CatalogEntry m_selectedEntry;
    bool m_hasSelection{false};
};

} // namespace UI
