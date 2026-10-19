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
    QTabWidget* tabs()const{return m_tabs;}
protected:
    void wheelEvent(QWheelEvent* event) override;
signals:
    void switchPanelRequested();
    void closed();
    void restoreRequested(const QString& path,const QString& prompt,const QJsonObject& recipe);
    void batchModeRequested(bool enabled);
private:
    QVariantAnimation m_slide;QRect m_panelGeometry;float m_reveal{0};bool m_expanded{false};
    void updateSlidePosition();
    QComboBox* m_batchOrder{};
    bool m_history;QTabWidget* m_tabs{};QListWidget *m_gallery{},*m_queue{},*m_batch{},*m_models{};
    QLineEdit* m_search{};QComboBox *m_state{},*m_type{};QLabel *m_summary{},*m_stats{};QSpinBox* m_limit{};QTimer m_refresh;
    void showTaskDetails(const QString& id);
    void galleryMenu(const QPoint& point);
};
}
