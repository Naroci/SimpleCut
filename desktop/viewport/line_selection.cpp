#include "viewport.h"
#include "move_gizmo.h"
#include <algorithm>
#include <cmath>

namespace sc {
namespace {
// Unproject onto a plane parallel to this camera through a known scene point.
QVector3D atDepth(const Camera &camera,QRect pane,QPointF pixel,QVector3D reference) {
    const auto eye=camera.target+camera.backward()*camera.distance;
    const float depth=QVector3D::dotProduct(eye-reference,camera.backward());
    const float aspect=float(pane.width())/pane.height();
    const float span=Camera::tangent(aspect)*(camera.orthographic ? camera.distance : depth);
    const float x=2*(pixel.x()-pane.x())/pane.width()-1;
    const float y=1-2*(pixel.y()-pane.y())/pane.height();
    return eye-camera.backward()*depth+span*(x*aspect*camera.right()+y*camera.up());
}

struct PlaneHandles {
    MoveGizmo arrows,rings;
    PlaneHandles(const Camera &c,QRect pane,QVector3D point)
        : arrows(c,pane,point,1,HandleShape::PlaneArrow),rings(c,pane,point,1,HandleShape::Ring,.62f) {}
    // Arrow tips remain accessible where their shafts cross a rotation ring.
    int hit(QPointF pos) const {
        if(arrows.unit<=0) return -1;
        if(QLineF(arrows.origin,pos).length()<=7) return 3;
        for(int axis=0;axis<3;++axis)
            if(QLineF(arrows.tips[axis],pos).length()<=8) return axis;
        int ring=rings.hit(pos);
        return ring>=0 ? 4+ring : arrows.hit(pos);
    }
    void draw(QPainter &p) const {
        rings.draw(p); arrows.draw(p);
        p.fillRect(QRectF(arrows.origin-QPointF(4,4),QSizeF(8,8)),Qt::white);
    }
};

// Clip before perspective division when the camera is close to the plane.
QPolygonF projectPlane(const Camera &camera,QRect pane,const std::array<QVector3D,4> &corners) {
    auto matrix=camera.projection(float(pane.width())/pane.height())*camera.view();
    QPolygonF polygon;
    auto append=[&](QVector4D clip) {
        auto point=clip.toVector3DAffine();
        polygon << QPointF(pane.x()+(1+point.x())*.5*pane.width(),
                           pane.y()+(1-point.y())*.5*pane.height());
    };
    auto previous=matrix*QVector4D(corners.back(),1);
    for(auto corner:corners) {
        auto current=matrix*QVector4D(corner,1);
        float a=previous.z()+previous.w(),b=current.z()+current.w();
        if((a>0)!=(b>0)) append(previous+(current-previous)*(a/(a-b)));
        if(b>0) append(current);
        previous=current;
    }
    return polygon;
}
}

void Viewport::setLineSelection(bool enabled) {
    clearPlane(); clearHover(); lineSelection=enabled; overlay->update();
}

void Viewport::clearPlane() {
    if(drag==Drag::DrawLine || drag==Drag::MovePlane || drag==Drag::RotatePlane) drag=Drag::None;
    plane.reset(); planeFaces.clear(); rotationAngle=0; selectionDirty=true;
    overlay->update(); update();
}

void Viewport::finishLine(QPointF end) {
    const QPointF middle=(dragStart+end)*.5;
    int part=object;
    if(part<0 && model->parts.size()==1) part=0;
    if(part<0) {
        for(auto pos:{middle,dragStart,end}) {
            part=partAtFace(hitAt(pos));
            if(part>=0) break;
        }
    }
    if(QLineF(dragStart,end).length()<5) {
        int hit=partAtFace(hitAt(end));
        if(hit>=0) selectObject(hit);
        return;
    }
    if(part<0) return;
    // Keep the existing confirmed selection and active object until the user accepts.
    const auto &camera=cameras[dragPane];
    const auto pane=paneRect(dragPane,size());
    const auto &pts=model->parts[part].positions;
    if(pts.empty()) return;
    auto low=pts.front(),high=low;
    for(auto point:pts) for(int i=0;i<3;++i) {
        low[i]=std::min(low[i],point[i]); high[i]=std::max(high[i],point[i]);
    }
    auto reference=((low+high)*.5f-center)*scale;
    auto origin=atDepth(camera,pane,middle,reference);
    auto along=(atDepth(camera,pane,end,reference)-atDepth(camera,pane,dragStart,reference)).normalized();
    auto sight=camera.orthographic ? -camera.backward() : (origin-camera.target-camera.backward()*camera.distance).normalized();
    auto normal=QVector3D::crossProduct(along,sight).normalized();
    if(normal.isNull()) return;
    plane=SelectionPlane{origin,along,normal,part};
    positiveHalf=true; classifyHalf();
}

void Viewport::classifyHalf() {
    planeFaces.clear();
    int first=0;
    for(int i=0;i<plane->part;++i) first+=int(model->parts[i].triangleIndexCount/3);
    const int end=first+int(model->parts[plane->part].triangleIndexCount/3);
    const float offset=QVector3D::dotProduct(plane->origin,plane->normal);
    for(int face=first;face<end;++face)
        if((QVector3D::dotProduct(topology->faceCenter(face),plane->normal)>=offset)==positiveHalf)
            planeFaces.push_back(face);
    selectionDirty=true; update(); overlay->update();
}

bool Viewport::beginPlaneEdit(QPointF pos) {
    PlaneHandles handles(cameras[dragPane],paneRect(dragPane,size()),plane->origin);
    int handle=handles.hit(pos);
    if(handle<0) return false;
    planeAtPress=*plane;
    drag=handle<4 ? Drag::MovePlane : Drag::RotatePlane;
    planeAxis=handle<4 ? handle : handle-4;
    rotationAngle=0;
    return true;
}

void Viewport::updatePlaneDrag(QPointF pos) {
    const auto pane=paneRect(dragPane,size());
    const auto &camera=cameras[dragPane];
    PlaneHandles handles(camera,pane,planeAtPress.origin);
    const SelectionPlane previousPlane=*plane;
    *plane=planeAtPress;
    if(drag==Drag::RotatePlane) {
        rotationAngle=handles.rings.rotationDegrees(planeAxis,dragStart,pos);
        if(angleSnap>0) rotationAngle=std::round(rotationAngle/angleSnap)*angleSnap;
        QVector3D axis; axis[planeAxis]=1;
        auto rotation=QQuaternion::fromAxisAndAngle(axis,rotationAngle);
        plane->normal=rotation.rotatedVector(planeAtPress.normal);
        plane->along=rotation.rotatedVector(planeAtPress.along);
    } else if(planeAxis==3) {
        plane->origin+=atDepth(camera,pane,pos,planeAtPress.origin)-atDepth(camera,pane,dragStart,planeAtPress.origin);
    } else plane->origin[planeAxis]+=handles.arrows.displacement(planeAxis,pos-dragStart);
    // Motion within the plane only moves its pivot. A snapped drag can also
    // receive many pointer events at the very same angle.
    if(plane->normal!=previousPlane.normal ||
       QVector3D::dotProduct(plane->origin,plane->normal)!=QVector3D::dotProduct(previousPlane.origin,previousPlane.normal))
        classifyHalf();
    else overlay->update();
}

void Viewport::updatePlaneSide(QPointF pos) {
    int index=paneAt(pos);
    auto pane=paneRect(index,size());
    const auto &camera=cameras[index];
    if(PlaneHandles(camera,pane,plane->origin).hit(pos)>=0) return;
    int face=hitAt(pos);
    auto point=partAtFace(face)==plane->part ? topology->faceCenter(face) : atDepth(camera,pane,pos,plane->origin);
    const float distance=QVector3D::dotProduct(point-plane->origin,plane->normal);
    if(std::abs(distance)<1e-6f || (distance>=0)==positiveHalf) return;
    positiveHalf=distance>=0; classifyHalf();
}

void Viewport::commitHalf() {
    int part=plane->part;
    edit={}; edit.faces=std::move(planeFaces); edit.region.faces=edit.faces;
    edit.count=edit.region.suggested=int(edit.faces.size()); edit.region.buildStops();
    committed=!edit.faces.empty(); wholeObjectSelection=false;
    if(committed) edit.seed=edit.faces.front();
    clearPlane(); clearHover(); activateObject(part,false); restorePreview();
    emit selectionCommitted();
}

void Viewport::paintPlane(QPainter &p) const {
    p.save(); p.setRenderHint(QPainter::Antialiasing);
    const QColor cyan("#36e3ee");
    if(drag==Drag::DrawLine) {
        p.setClipRect(paneRect(dragPane,size())); p.setPen(QPen(cyan,2));
        p.drawLine(dragStart,previous);
    } else if(plane) {
        const float radius=std::max(.01f,halfExtent.length())*1.18f;
        auto along=plane->along*radius;
        auto across=QVector3D::crossProduct(plane->normal,plane->along)*radius;
        const auto origin=plane->origin;
        for(int i=0;i<4;++i) if(quad || i==1) {
            QRect pane=paneRect(i,size());
            if(pane.isEmpty()) continue;
            p.save(); p.setClipRect(pane);
            auto polygon=projectPlane(cameras[i],pane,{origin-along-across,origin+along-across,origin+along+across,origin-along+across});
            p.setPen(QPen(cyan,1.5)); p.setBrush(QColor(25,201,215,40)); p.drawPolygon(polygon);
            PlaneHandles handles(cameras[i],pane,origin);
            if(handles.arrows.unit>0) {
                handles.draw(p);
                if(drag==Drag::RotatePlane) {
                    p.setPen(Qt::white);
                    p.drawText(handles.arrows.origin+QPointF(18,-17),QString::number(rotationAngle,'f',angleSnap ? 0 : 1)+QChar(0xb0));
                }
            }
            if(i==active || !quad) {
                QString hint=quad ? "Arrows: move · Rings: rotate · Click a side" :
                    "Drag arrows to move · Drag rings to rotate · Click a side to select";
                auto box=p.fontMetrics().boundingRect(hint).adjusted(-8,-4,8,4);
                box.moveCenter({pane.center().x(),pane.bottom()-18});
                p.setPen(Qt::NoPen); p.setBrush(QColor(25,26,29,220)); p.drawRoundedRect(box,4,4);
                p.setPen(Qt::white); p.drawText(box,Qt::AlignCenter,hint);
            }
            p.restore();
        }
    }
    p.restore();
}
}
