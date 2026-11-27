#pragma once
#include <QJsonObject>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QTabWidget;
class QTableWidget;
class QTextBrowser;

namespace MeshFlow {class ToolDispatcher;}

namespace MeshFlow::Ui {
// Listing Editor: the production step before upload. Browses every pack's listing preset, creates a
// pack's listing from the template or another pack, shows the pack's facts from its Output reports,
// edits and validates the listing, saves versions and the pack copy (<pack>/Marketplace/FabListing.json).
// Agents do the same through the listing.* tools; the page follows their calls live.
class ListingEditorPage final : public QWidget {
    Q_OBJECT
public:
    ListingEditorPage(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    void followPackageBuilder(const QString& packRoot);
signals:
    void marketplaceRequested(const QString& packRoot);
private:
    QWidget* createPresetsBox();
    QWidget* createFactsBox();
    QWidget* createEditorBox();
    QWidget* createAgentBox();
    void refreshPresets();
    void setPack(const QString& packRoot);
    void loadPack();
    void loadVersion();
    void showManifest(const QJsonObject& manifest);
    QJsonObject manifestFromFields() const;
    void updateValidation();
    void updateFacts();
    void updateAgentExample();
    void createDraft();
    void saveListing(bool validated);
    void setStatus(const QString& text,bool error=false);

    ToolDispatcher& m_dispatcher;
    QString m_pack;
    QJsonObject m_manifest;
    bool m_loading=false;
    bool m_dirty=false;
    QLabel* m_chip=nullptr;
    QTableWidget* m_presets=nullptr;
    QComboBox* m_draftSource=nullptr;
    QLabel* m_packLabel=nullptr;
    QPlainTextEdit* m_facts=nullptr;
    QComboBox* m_versions=nullptr;
    QLineEdit* m_title=nullptr;
    QLabel* m_titleCount=nullptr;
    QTabWidget* m_descriptionTabs=nullptr;
    QPlainTextEdit* m_description=nullptr;
    QListWidget* m_related=nullptr;       // catalog products to link in the description
    void updateRelated();
    void insertRelated();
    QTextBrowser* m_preview=nullptr;
    QPlainTextEdit* m_json=nullptr;
    QLineEdit* m_category=nullptr;
    QLineEdit* m_tags=nullptr;
    QLabel* m_tagCount=nullptr;
    QDoubleSpinBox* m_personal=nullptr;
    QDoubleSpinBox* m_professional=nullptr;
    QCheckBox* m_ai=nullptr;
    QCheckBox* m_replaceTags=nullptr;
    QLabel* m_validation=nullptr;
    QLabel* m_status=nullptr;
    QPlainTextEdit* m_agentExample=nullptr;
};
}
