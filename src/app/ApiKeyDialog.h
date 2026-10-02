#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QDialog>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>

#include <QMouseEvent>
#include <QPoint>

namespace UI {

class ApiKeyDialog : public QDialog {
    Q_OBJECT

public:
    explicit ApiKeyDialog(QWidget* parent = nullptr);
    ~ApiKeyDialog() override = default;

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private slots:
    void onTestConnection();
    void onSaveAndClose();

private:
    void setupUi();

    QLineEdit* m_apiKeyEdit{nullptr};
    QLabel* m_statusLabel{nullptr};
    QPushButton* m_testBtn{nullptr};
    QPushButton* m_saveBtn{nullptr};
    QPushButton* m_cancelBtn{nullptr};

    QPoint m_dragPos;
    bool m_isDragging{false};
};

} // namespace UI
