#include "BarChart.h"
#include "MeshFlowTheme.h"
#include <QPainter>

namespace MeshFlow::Ui {
namespace {constexpr int kRow=26;}
BarChart::BarChart(QWidget* parent):QWidget(parent) {setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);}
void BarChart::setBars(const QList<Bar>& bars,const QString& emptyText) {
    m_bars=bars;
    m_empty=emptyText;
    setFixedHeight(sizeHint().height());
    update();
}
QSize BarChart::sizeHint() const {return {320,qMax(1,int(m_bars.size()))*kRow};}
QSize BarChart::minimumSizeHint() const {return {200,sizeHint().height()};}
void BarChart::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if(m_bars.isEmpty()) {
        p.setPen(Theme::muted);
        p.drawText(rect(),Qt::AlignLeft|Qt::AlignVCenter,m_empty);
        return;
    }
    double max=0;
    int labelWidth=0,textWidth=0;
    for(const auto& bar:std::as_const(m_bars)) {
        max=qMax(max,bar.value);
        labelWidth=qMax(labelWidth,fontMetrics().horizontalAdvance(bar.label));
        textWidth=qMax(textWidth,fontMetrics().horizontalAdvance(bar.text));
    }
    labelWidth=qMin(labelWidth+12,width()/3);
    textWidth+=12;
    const int track=qMax(20,width()-labelWidth-textWidth);
    for(int i=0;i<m_bars.size();++i) {
        const auto& bar=m_bars.at(i);
        const int top=i*kRow;
        p.setPen(Theme::text);
        p.drawText(QRect(0,top,labelWidth-8,kRow),Qt::AlignLeft|Qt::AlignVCenter,fontMetrics().elidedText(bar.label,Qt::ElideRight,labelWidth-8));
        const QRectF back(labelWidth,top+kRow/2.0-5,track,10);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#0c1622"));
        p.drawRoundedRect(back,5,5);
        if(max>0 && bar.value>0) {
            QLinearGradient fill(back.left(),0,back.right(),0);
            fill.setColorAt(0,Theme::accentStrong);
            fill.setColorAt(1,Theme::accent);
            p.setBrush(fill);
            p.drawRoundedRect(QRectF(back.left(),back.top(),qMax(10.0,back.width()*bar.value/max),back.height()),5,5);
        }
        p.setPen(Theme::muted);
        p.drawText(QRect(labelWidth+track,top,textWidth,kRow),Qt::AlignRight|Qt::AlignVCenter,bar.text);
    }
}
}
