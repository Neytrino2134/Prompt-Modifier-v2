#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include "../canvas/CanvasScene.h"
#include "../canvas/CanvasCamera.h"

namespace UI {

class StatisticsModal : public QDialog {
    Q_OBJECT

public:
    explicit StatisticsModal(const Canvas::CanvasScene& scene, const Canvas::CanvasCamera& camera, float fps, float frameTimeMs, QWidget* parent = nullptr);
    ~StatisticsModal() override = default;

private:
    void setupUi(const Canvas::CanvasScene& scene, const Canvas::CanvasCamera& camera, float fps, float frameTimeMs);
    QGroupBox* createMetricBox(const QString& title, const QList<QPair<QString, QString>>& metrics);
};

} // namespace UI
