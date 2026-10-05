#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QDialog>
#include <QListWidget>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QMouseEvent>
#include <QPoint>
#include <vector>
#include <QStringList>
#include <QJsonObject>

namespace UI {

struct GenerationHistoryItem {
    QString id;
    QString prompt;
    QString model;
    QString timestamp;
    QString imagePath;
    double executionTimeSeconds;
    QStringList imagePaths;
    QString provider,owner;
    int frame{0};
    QJsonObject requestSnapshot;
};

class HistoryModal : public QDialog {
    Q_OBJECT

public:
    explicit HistoryModal(QWidget* parent = nullptr);
    ~HistoryModal() override = default;

    void addHistoryItem(const GenerationHistoryItem& item);

signals:
    void restoreToCanvasRequested(const QString& imagePath, const QString& prompt, const QJsonObject& recipe = {});

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private slots:
    void onSearchChanged(const QString& query);
    void onClearHistory();

private:
    void setupUi();
    void refreshList();

    std::vector<GenerationHistoryItem> m_items;
    std::vector<GenerationHistoryItem> m_filteredItems;

    QLineEdit* m_searchEdit{nullptr};
    QListWidget* m_listWidget{nullptr};
    QLabel* m_statsLabel{nullptr};
    QPushButton* m_clearBtn{nullptr};
    QPushButton* m_closeBtn{nullptr};

    QPoint m_dragPos;
    bool m_isDragging{false};
};

} // namespace UI
