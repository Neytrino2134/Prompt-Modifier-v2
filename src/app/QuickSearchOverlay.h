#pragma once

#include <QWidget>
#include <QLineEdit>
#include <QListWidget>
#include <QVBoxLayout>
#include <QLabel>
#include "../canvas/NodeEntity.h"

namespace UI {

// Pseudo node kind of the "text frame without a node" choice.
inline constexpr int kNodelessTextKind=10001;

struct NodeSearchEntry {
    Canvas::NodeKind kind;
    QString title;
    QString category;
    QString description;
    QString icon;
};

class QuickSearchOverlay : public QWidget {
    Q_OBJECT
public:
    explicit QuickSearchOverlay(QWidget* parent = nullptr);

    void showAt(const QPoint& screenPos, const Canvas::Point2D& worldPos);

signals:
    void nodeSelected(Canvas::NodeKind kind, const Canvas::Point2D& worldPos);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onFilterChanged(const QString& text);
    void onItemActivated(QListWidgetItem* item);

private:
    void populateEntries();
    void renderFilteredList();
    void fitResultsToScreen();

    QLabel* m_dragHeader{nullptr};
    QPoint m_dragOffset;
    QRect m_availableGeometry;
    bool m_dragging{false};
    QLineEdit* m_searchEdit{nullptr};
    QListWidget* m_listWidget{nullptr};
    Canvas::Point2D m_targetWorldPos{0.0f, 0.0f};

    std::vector<NodeSearchEntry> m_entries;
};

} // namespace UI
