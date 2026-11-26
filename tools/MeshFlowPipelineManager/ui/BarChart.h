#pragma once
#include <QList>
#include <QString>
#include <QWidget>

namespace MeshFlow::Ui {
// Horizontal bars with a label on the left and the value text on the right.
class BarChart final : public QWidget {
    Q_OBJECT
public:
    struct Bar {
        QString label;
        double value=0;
        QString text;
    };
    explicit BarChart(QWidget* parent=nullptr);
    void setBars(const QList<Bar>& bars,const QString& emptyText);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
protected:
    void paintEvent(QPaintEvent* event) override;
private:
    QList<Bar> m_bars;
    QString m_empty;
};
}
