#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QWidget>
#include <QPushButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QFrame>
#include "../canvas/NodeEntity.h"

namespace UI {

class BottomNodeDock : public QWidget {
    Q_OBJECT

public:
    explicit BottomNodeDock(QWidget* parent = nullptr);
    ~BottomNodeDock() override = default;

signals:
    void spawnNodeRequested(Canvas::NodeKind kind);
    void openSearchRequested();
    void openCatalogRequested();
    void openHistoryRequested();
    void openQueueRequested();
    void runPipelineRequested();

private:
    void setupUi();
    QWidget* createGroup(const QString& title, const QList<QWidget*>& buttons);
    QPushButton* createNodeBtn(const QString& icon, const QString& title, Canvas::NodeKind kind, const QString& tooltip = "");
    QPushButton* createActionBtn(const QString& icon, const QString& title, const QString& tooltip = "");
};

} // namespace UI
