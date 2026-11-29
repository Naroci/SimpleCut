#include "move_gizmo.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <QtMath>

namespace sc {
MoveGizmo::MoveGizmo(const Camera &camera,QRect pane,QVector3D pivot,float modelScale,HandleShape shape,float sizeFactor) : shape(shape) {
    if(pane.isEmpty()) return;
    float aspect=float(pane.width())/pane.height();
    auto matrix=camera.projection(aspect)*camera.view();
    const float pivotWeight=(matrix*QVector4D(pivot,1)).w();
    if(pivotWeight<=0) return;
    auto screen=[&](QVector3D v) {
        auto p=matrix.map(v);
        return QPointF(pane.left()+(p.x()+1)*pane.width()*.5,pane.top()+(1-p.y())*pane.height()*.5);
    };
    origin=screen(pivot);
    float distance=camera.distance-QVector3D::dotProduct(pivot-camera.target,camera.backward());
    radiusPixels=std::clamp(std::min(pane.width(),pane.height())*.17f,34.f,82.f)*sizeFactor;
    float length=2*radiusPixels*Camera::tangent(aspect)*(camera.orthographic?camera.distance:distance)/pane.height();
    unit=length/modelScale;
    for(int a=0;a<3;++a) {
        auto v=pivot; v[a]+=length; tips[a]=screen(v);
        tipWeight[a]=(matrix*QVector4D(v,1)).w()/pivotWeight;
        if(shape==HandleShape::PlaneArrow && QLineF(origin,tips[a]).length()<7) {
            // Offset the depth handle so it does not occlude the view-plane grip.
            depthHandle=a;
            tips[a]=origin+QPointF(-17,17);
        }
        if(shape==HandleShape::Block && QLineF(origin,tips[a]).length()<8)
            tips[a]=origin+QPointF(-12,12); // Leave the uniform grip accessible in axis views.
        if(shape!=HandleShape::Ring) continue;
        constexpr int segments=96;
        rings[a].reserve(segments+1);
        for(int i=0;i<=segments;++i) {
            const float phi=float(i%segments)*(2*std::numbers::pi_v<float>/segments);
            auto point=pivot;
            point[(a+1)%3]+=length*std::cos(phi);
            point[(a+2)%3]+=length*std::sin(phi);
            rings[a].append(screen(point));
        }
    }
}
int MoveGizmo::nearestRingSegment(int axis,QPointF point,double &distance) const {
    const auto &ring=rings[axis];
    int segment=0;
    distance=std::numeric_limits<double>::max();
    for(int i=0;i+1<ring.size();++i) {
        const auto dir=ring[i+1]-ring[i];
        double t=std::clamp(QPointF::dotProduct(point-ring[i],dir)/std::max(.00001,QPointF::dotProduct(dir,dir)),0.,1.);
        double d=QLineF(point,ring[i]+t*dir).length();
        if(d<distance) {distance=d; segment=i;}
    }
    return segment;
}
int MoveGizmo::labelSegment(int axis) const {
    // A different compass direction keeps the three labels separate in axis views.
    const QPointF directions[]{QPointF(1,-.35),QPointF(-.8,-.65),QPointF(.3,1)};
    const auto &ring=rings[axis];
    return int(std::max_element(ring.begin(),ring.end(),[&](auto a,auto b){
        return QPointF::dotProduct(a-b,directions[axis])<0;
    })-ring.begin());
}
float MoveGizmo::rotationDegrees(int axis,QPointF start,QPointF end) const {
    const auto &ring=rings[axis];
    double ignored;
    int segment=nearestRingSegment(axis,start,ignored);
    auto u=ring[0]-origin,v=ring[(ring.size()-1)/4]-origin;
    auto cross=[](QPointF a,QPointF b){return a.x()*b.y()-a.y()*b.x();};
    if(std::abs(cross(u,v))>radiusPixels*radiusPixels*.12) {
        // Invert the projected plane at the pointer. Homogeneous weights keep
        // the grip under the cursor even on an oblique perspective ring.
        auto angle=[&](QPointF p){
            p-=origin;
            const auto i=p+(u-p)*tipWeight[(axis+1)%3];
            const auto j=p+(v-p)*tipWeight[(axis+2)%3];
            return std::atan2(cross(i,p),cross(p,j));
        };
        return float(qRadiansToDegrees(angle(end)-angle(start)));
    }
    // Edge-on rings project to lines. Use the signed tangent at the grab point.
    auto tangent=ring[segment+1]-ring[segment];
    double length=std::hypot(tangent.x(),tangent.y());
    if(length<.0001) return 0;
    return float(qRadiansToDegrees(QPointF::dotProduct(end-start,tangent/length)/radiusPixels));
}
float MoveGizmo::scaleFactor(int axis,QPointF drag) const {
    double travel;
    if(axis==3) travel=(drag.x()-drag.y())/(radiusPixels*1.41421356);
    else {
        auto dir=tips[axis]-origin;
        travel=QPointF::dotProduct(dir,drag)/(radiusPixels*std::max(1.,std::hypot(dir.x(),dir.y())));
    }
    return float(std::exp2(std::clamp(travel,-8.,8.)));
}
int MoveGizmo::hit(QPointF pos) const {
    if(unit<=0) return -1;
    if(shape==HandleShape::Block && QLineF(origin,pos).length()<7) return 3;
    int best=-1; double nearest=9;
    for(int a=0;unit>0 && a<3;++a) {
        if(shape==HandleShape::Ring) {
            double distance;
            nearestRingSegment(a,pos,distance);
            if(distance<nearest) {best=a; nearest=distance;}
            continue;
        }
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
    return float(a==depthHandle || sq<49 ? -drag.y()/70 : QPointF::dotProduct(v,drag)/sq)*unit;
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
        if(shape==HandleShape::Ring) {
            p.setBrush(Qt::NoBrush); p.drawPolyline(rings[a]);
            auto pt=rings[a][labelSegment(a)];
            auto outward=pt-origin; outward/=std::max(1.,std::hypot(outward.x(),outward.y()));
            p.drawText(QRectF(pt+outward*11-QPointF(8,9),QSizeF(16,18)),Qt::AlignCenter,names[a]);
            continue;
        }
        if(shape==HandleShape::Block) {
            p.drawLine(origin,tips[a]); p.setBrush(colors[a]); p.setPen(Qt::NoPen);
            p.drawRect(QRectF(tips[a]-QPointF(4.5,4.5),QSizeF(9,9)));
            p.setPen(colors[a]);
            p.drawText(QRectF(tips[a]+dir/std::max(1.,len)*12-QPointF(8,9),QSizeF(16,18)),Qt::AlignCenter,names[a]);
            continue;
        }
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
    p.setBrush(Qt::white); p.setPen(Qt::NoPen); if(shape==HandleShape::Block) p.drawRect(QRectF(origin-QPointF(4,4),QSizeF(8,8)));
    else p.drawEllipse(origin,3,3);
    p.restore();
}
}
