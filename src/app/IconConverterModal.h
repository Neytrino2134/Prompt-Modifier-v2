#pragma once
#include "canvas/NodeEntity.h"
#include <QDialog>
#include <QMap>
#include <memory>

class QCheckBox;
class QLabel;
class QPushButton;

namespace UI {
// Per-size editor for the Icon Converter node: every icon size can take its own
// image; the rest is generated from the best available source.
class IconConverterModal final : public QDialog {
public:
    IconConverterModal(std::shared_ptr<Canvas::NodeEntity> node, QWidget* parent);
protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
private:
    struct Row {
        int size = 0;
        QLabel* preview = nullptr;
        QLabel* badge = nullptr;
        QPushButton* clear = nullptr;
    };
    void refresh();
    void loadSlot(int size);
    void loadSource();
    void assign(int size, const QString& path);
    void save();
    std::shared_ptr<Canvas::NodeEntity> m_node;
    QLabel* m_sourceLabel = nullptr;
    QPushButton* m_clearSource = nullptr;
    QCheckBox* m_sharpen = nullptr;
    QMap<int, Row> m_rows;
};
}
