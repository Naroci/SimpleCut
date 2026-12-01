#include "preview_tile.h"
#include <QHBoxLayout>
#include <QPainter>
#include <QtMath>
#include <QStyle>
#include <QPainterPath>

namespace sc {
PreviewPanel::PreviewPanel(QWidget *parent) : QScrollArea(parent) {
    setFrameShape(QFrame::NoFrame);
    setWidget(new QWidget);
}
void PreviewPanel::fitToViewport() {
    widget()->layout()->activate();
    widget()->resize(widget()->sizeHint());
    QSize available=parentWidget()->size()-QSize(x()+4,y()+4);
    QSize wanted=widget()->size()+QSize(2*frameWidth()+4,2*frameWidth()+4);
    const int bar=style()->pixelMetric(QStyle::PM_ScrollBarExtent);
    const bool horizontal=wanted.width()>available.width();
    if(horizontal) wanted.rheight()+=bar;
    if(wanted.height()>available.height()) {
        wanted.rwidth()+=bar;
        if(!horizontal && wanted.width()>available.width()) wanted.rheight()+=bar;
    }
    resize(wanted.boundedTo(available));
}

QPixmap optionImage(const QString &name) {
    return QPixmap(":/previews/"+name+".png");
}

QPixmap angleImage(int degrees) {
    QPixmap image(112,80);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#ebeef1"),2.5,Qt::SolidLine,Qt::RoundCap));
    const QPointF origin(26,65);
    constexpr int radius=48;
    p.drawLine(origin,origin+QPointF(0,-radius-3));
    p.drawLine(origin,origin+QPointF(radius+3,0));
    p.drawArc(QRectF(origin-QPointF(radius,radius),QSizeF(2*radius,2*radius)),0,90*16);
    if(degrees>0) for(int angle=0;angle<=90;angle+=degrees) {
        const double rad=qDegreesToRadians(double(angle));
        QPointF axis(std::cos(rad),-std::sin(rad));
        p.drawLine(origin+axis*(radius-4),origin+axis*(radius+4));
    }
    return image;
}

PreviewTile::PreviewTile(const QString &title,QPixmap preview,const QString &help,QSize size,int caption,QWidget *parent)
    : QRadioButton(title,parent),image(std::move(preview)),captionHeight(caption) {
    setFixedSize(size); setCursor(Qt::PointingHandCursor);
    setAccessibleName(title); setAccessibleDescription(help); setToolTip(help);
}

void PreviewTile::setFileBadges(int count,const QString &suffix) {
    fileCount=count; extension=suffix.toUpper(); update();
}

void PreviewTile::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing); p.setRenderHint(QPainter::SmoothPixmapTransform);
    if(!isEnabled()) p.setOpacity(.42);
    QColor border=isChecked() ? QColor("#339bff") : QColor("#53565b");
    if(hasFocus() || underMouse()) border=isChecked() ? QColor("#8bc5ff") : QColor("#97a8bb");
    p.setPen(QPen(border,isChecked() ? 2 : 1));
    p.setBrush(isChecked() ? QColor("#203548") : QColor("#292b2e"));
    p.drawRoundedRect(QRectF(rect()).adjusted(1,1,-1,-1),4,4);
    QRect area(4,4,width()-8,height()-captionHeight-8);
    if(inlineLayout) area=QRect(7,(height()-24)/2,24,24);
    auto scaled=image.size().scaled(area.size(),Qt::KeepAspectRatio);
    QRect preview(QPoint(),scaled); preview.moveCenter(area.center());
    p.drawPixmap(cutLayout ? QRect(4,4,width()-8,74) : preview,image);
    auto f=font(); f.setPixelSize(12); p.setFont(f); p.setPen(Qt::white);
    if(inlineLayout) p.drawText(rect().adjusted(37,0,-16,0),Qt::AlignLeft|Qt::AlignVCenter,text());
    else if(cutLayout) p.drawText(QRect(7,78,width()-14,19),Qt::AlignLeft|Qt::AlignVCenter,text());
    else p.drawText(QRect(4,height()-captionHeight-2,width()-8,captionHeight),Qt::AlignCenter|Qt::TextWordWrap,text());
    if(fileCount) {
        f.setPixelSize(9); f.setBold(true); p.setFont(f);
        int w=p.fontMetrics().horizontalAdvance(extension)+8;
        for(int i=0;i<fileCount;++i) {
            QRectF badge(fileCount==1 ? area.right()-w : area.x()+(i+.5)*area.width()/fileCount-w*.5,
                         area.bottom()-21,w,22);
            p.setPen(QColor("#d5d9dd")); p.setBrush(QColor("#202226")); const auto fold=badge.topRight()+QPointF(-5,0),corner=badge.topRight()+QPointF(0,5);
            p.drawPolygon(QPolygonF{badge.topLeft(),fold,corner,badge.bottomRight(),badge.bottomLeft()});
            p.drawPolyline(QPolygonF{fold,fold+QPointF(0,5),corner});
            p.drawText(badge.adjusted(0,5,0,0),Qt::AlignCenter,extension);
        }
    }
    if(isChecked()) {
        QPointF badge(width()-13,13);
        p.setPen(Qt::NoPen); p.setBrush(QColor("#167cf4")); p.drawEllipse(badge,8,8);
        p.translate(badge); p.setPen(QPen(Qt::white,1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.drawPolyline(QPolygonF{{-4,0},{-1,3},{4,-3}});
    }
}

PreviewChoices::PreviewChoices(QString name,QWidget *parent)
    : QWidget(parent),group(new QButtonGroup(this)),row(new QHBoxLayout(this)) {
    setAccessibleName(name); row->setContentsMargins(0,0,0,0); row->setSpacing(4);
    row->setAlignment(Qt::AlignLeft);
}
PreviewTile *PreviewChoices::add(int id,QString title,QPixmap image,QString help,QSize size,int caption) {
    auto *tile=new PreviewTile(title,std::move(image),help,size,caption,this);
    group->addButton(tile,id); row->addWidget(tile);
    return tile;
}
}
