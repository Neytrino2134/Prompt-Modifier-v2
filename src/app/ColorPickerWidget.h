#pragma once
#include <QWidget>
#include <QColor>
#include <QVector>

class QFrame;
class QLineEdit;
class QLabel;
class QPushButton;

namespace UI {
class ColorPickerWidget : public QWidget {
    Q_OBJECT

public:
    explicit ColorPickerWidget(QWidget* parent = nullptr);
    ~ColorPickerWidget() override = default;

    QColor color() const { return m_color; }
    void setColor(const QColor& c);

signals:
    void colorChanged(const QColor& c);

private slots:
    void onHexEdited();
    void onPickCustom();

private:
    void updateUiFromColor();

    QColor m_color{QColor("#ef4444")};
    QFrame* m_previewSwatch{nullptr};
    QLineEdit* m_hexInput{nullptr};
    QLabel* m_rgbLabel{nullptr};
    QVector<QPushButton*> m_presetBtns;
};

} // namespace UI
