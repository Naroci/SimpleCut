#pragma once
#include <QCheckBox>
#include <QPainter>
#include <QStyleOptionButton>

namespace sc {
class IndicatorCheckBox final : public QCheckBox {
public:
    using QCheckBox::QCheckBox;
    void paintEvent(QPaintEvent *event) override {
        QCheckBox::paintEvent(event);
        if(!isChecked()) return;
        QStyleOptionButton option;
        initStyleOption(&option);
        QRect r=style()->subElementRect(QStyle::SE_CheckBoxIndicator,&option,this);
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
        p.translate(r.topLeft()); p.scale(r.width()/16.,r.height()/16.);
        p.setPen(QPen(Qt::white,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.drawPolyline(QPolygonF{{3,8},{6.5,11.5},{13,4.5}});
    }
};
}
