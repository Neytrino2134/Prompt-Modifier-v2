#pragma once
#include "ToolPanelSurface.h"
#include <QTabWidget>
#include <QListWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QLabel>
#include <QSpinBox>
#include <QJsonObject>
#include <QTimer>
#include <QVariantAnimation>
#include <QPointer>
class QDialog;
class QPushButton;
namespace UI {
class GenerationPanel : public ToolPanelSurface {
    Q_OBJECT
public:
    explicit GenerationPanel(bool history,QWidget* parent=nullptr);
    void refresh();
    void openDetailedStatistics();
    void setExpanded(bool expanded);
    bool expanded()const{return m_expanded;}
    void setPanelGeometry(const QRect& geometry);
    bool detached()const{return !m_floatingWindow.isNull();}
    bool dockedLeft()const{return m_left;}
    void detachPanel();
    void dockPanel(bool left);
    QTabWidget* tabs()const{return m_tabs;}
protected:
    void wheelEvent(QWheelEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
signals:
    void switchPanelRequested();
    void closed();
    void placementChanged();
    void restoreRequested(const QString& path,const QString& prompt,const QJsonObject& recipe);
    void batchModeRequested(bool enabled);
private:
    QPointer<QWidget> m_dockParent;
    QPointer<QDialog> m_floatingWindow;
    QPushButton *m_detachButton{},*m_sideButton{},*m_crossButton{};
    QWidget* m_headerWidget{};
    bool m_left=false;
    void updatePlacementButtons();
    void applyHandCursors();
    QVariantAnimation m_slide;QRect m_panelGeometry;float m_reveal{0};bool m_expanded{false};
    void updateSlidePosition();
    QComboBox* m_batchOrder{};
    QComboBox *m_batchDevice{}, *m_batchStatus{};
    QPushButton* m_clearBatch{};
    void refreshBatchJobs();
    void scheduleRefresh();
    void scanCheckpoints();
    bool m_checkpointScanPending{false}, m_checkpointScanDirty{true};
    QList<QPair<QString, QString>> m_checkpoints;
    bool m_history;QTabWidget* m_tabs{};QListWidget *m_gallery{},*m_queue{},*m_batch{},*m_models{};
    QLineEdit* m_search{};QComboBox *m_state{},*m_type{};QLabel *m_summary{};QSpinBox* m_limit{};QTimer m_refresh;
    void showTaskDetails(const QString& id);
    void galleryMenu(const QPoint& point);
};
}
