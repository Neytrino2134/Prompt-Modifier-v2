#pragma once

#include <QWidget>
#include <QHBoxLayout>
#include <QPushButton>

namespace QuickCanvas {

class FloatingQuickToolbar : public QWidget {
    Q_OBJECT

public:
    explicit FloatingQuickToolbar(QWidget* parent = nullptr);
    ~FloatingQuickToolbar() override = default;

signals:
    void extractLayerRequested();
    void copyRequested();
    void cutRequested();
    void deleteRequested();
    void moreRequested();

private:
    void setupUI();
};

} // namespace QuickCanvas
