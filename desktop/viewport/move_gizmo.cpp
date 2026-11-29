#include "move_gizmo.h"
#include <algorithm>
#include <cmath>

namespace sc {
MoveGizmo::MoveGizmo(const Camera &camera,QRect pane,QVector3D pivot,float modelScale) {
    if(pane.isEmpty()) return;
    float aspect=float(pane.width())/pane.height();
    auto matrix=camera.projection(aspect)*camera.view();
    if((matrix*QVector4D(pivot,1)).w()<=0) return;
    auto screen=[&](QVector3D v) {
        auto p=matrix.map(v);
        return QPointF(pane.left()+(p.x()+1)*pane.width()*.5,pane.top()+(1-p.y())*pane.height()*.5);
    };
    origin=screen(pivot);
    float distance=camera.distance-QVector3D::dotProduct(pivot-camera.target,camera.backward());
    float pixels=std::clamp(std::min(pane.width(),pane.height())*.17f,34.f,82.f);
    float length=2*pixels*Camera::tangent(aspect)*(camera.orthographic?camera.distance:distance)/pane.height();
    unit=length/modelScale;
    for(int a=0;a<3;++a) {auto v=pivot; v[a]+=length; tips[a]=screen(v);}
}
int MoveGizmo::hit(QPointF pos) const {
    int best=-1; double nearest=9;
    for(int a=0;unit>0 && a<3;++a) {
        QPointF delta=tips[a]-origin; double sq=QPointF::dotProduct(delta,delta);
        if(sq<49) { if(QLineF(pos,origin).length()<7) return a; continue; }
        double t=std::clamp(QPointF::dotProduct(pos-origin,delta)/sq,.16,1.);
        double d=QLineF(pos,origin+t*delta).length();
        if(d<nearest) {best=a; nearest=d;}
    }
    return best;
}
float MoveGizmo::displacement(int a,QPointF drag) const {
    auto v=tips[a]-origin; double sq=QPointF::dotProduct(v,v);
    return float(sq<49 ? -drag.y()/70 : QPointF::dotProduct(v,drag)/sq)*unit;
}
void MoveGizmo::draw(QPainter &p) const {
    if(unit<=0) return;
    const QColor colors[]{QColor("#ff4039"),QColor("#37d451"),QColor("#268aff")};
    const QString names[]{"X","Y","Z"};
    p.save(); p.setRenderHint(QPainter::Antialiasing);
    auto f=p.font(); f.setBold(true); f.setPixelSize(13); p.setFont(f);
    for(int a=0;a<3;++a) {
        auto dir=tips[a]-origin; double len=QLineF(origin,tips[a]).length();
        p.setPen(QPen(colors[a],3,Qt::SolidLine,Qt::RoundCap));
        if(len<7) {
            p.setBrush(colors[a]); p.drawEllipse(origin,5,5);
            p.drawText(origin+QPointF(-15,15),names[a]); continue;
        }
        dir/=len; QPointF side(-dir.y(),dir.x());
        auto base=tips[a]-dir*12;
        p.drawLine(origin,base);
        QLinearGradient shine(base-side*5,base+side*5);
        shine.setColorAt(0,colors[a].darker()); shine.setColorAt(.45,colors[a].lighter()); shine.setColorAt(1,colors[a]);
        p.setPen(Qt::NoPen); p.setBrush(shine); p.drawPolygon(QPolygonF{tips[a],base+side*5,base-side*5});
        p.setPen(colors[a]); p.drawText(QRectF(tips[a]+dir*9-QPointF(8,9),QSizeF(16,18)),Qt::AlignCenter,names[a]);
    }
    p.setBrush(Qt::white); p.setPen(Qt::NoPen); p.drawEllipse(origin,3,3); p.restore();
}
}
