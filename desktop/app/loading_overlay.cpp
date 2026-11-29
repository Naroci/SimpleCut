#include "loading_overlay.h"
#include <QPainter>
#include <algorithm>

namespace sc {
LoadingOverlay::LoadingOverlay(QWidget *viewport):QWidget(viewport) {
    setObjectName("loadingOverlay");
    setAccessibleName("Modell wird geladen");
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    hide();
    delay.setSingleShot(true);
    connect(&delay,&QTimer::timeout,this,[this]{
        setGeometry(parentWidget()->rect());
        elapsed.start(); show(); raise(); animation.start(40);
    });
    connect(&animation,&QTimer::timeout,this,qOverload<>(&LoadingOverlay::update));
}
void LoadingOverlay::begin(const QString &filename) {
    finish(); file=filename; setStage("Geometrie einlesen …"); delay.start(350);
}
void LoadingOverlay::setStage(const QString &text) {
    stage=text; setAccessibleDescription(file+" · "+stage); update();
}
void LoadingOverlay::awaitFrame() {
    waitingForFrame=true; setStage("Ansicht aufbauen …");
}
void LoadingOverlay::frameReady() {
    if(waitingForFrame) finish();
}
void LoadingOverlay::finish() {
    waitingForFrame=false; delay.stop(); animation.stop(); hide();
}
void LoadingOverlay::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(),QColor(0,0,0,52));
    const int w=std::max(1,std::min(346,width()-18));
    QRect card((width()-w)/2,(height()-100)/2,w,100);
    p.setBrush(QColor("#252629")); p.setPen(QColor("#67696d")); p.drawRoundedRect(card,10,10);
    QRectF ring(card.x()+22,card.center().y()-15,30,30);
    p.setBrush(Qt::NoBrush); p.setPen(QPen(QColor("#168cff"),3,Qt::SolidLine,Qt::RoundCap));
    p.drawArc(ring,-int(elapsed.elapsed()%950)*5760/950,255*16);
    auto line=[&](int y,const QString &text,int size,bool bold,QColor color){
        QFont f=font(); f.setPixelSize(size); f.setBold(bold); p.setFont(f); p.setPen(color);
        QRect area(card.left()+67,card.top()+y,std::max(0,w-81),24);
        p.drawText(area,Qt::AlignLeft|Qt::AlignVCenter,p.fontMetrics().elidedText(text,Qt::ElideMiddle,area.width()));
    };
    line(11,"Modell wird geladen",17,true,Qt::white);
    line(38,file,15,false,Qt::white);
    line(62,stage,13,false,QColor("#c1c3c7"));
}
}
