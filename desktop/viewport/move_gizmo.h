#pragma once
#include "camera.h"
#include <QPainter>

namespace sc {
enum class HandleShape { Arrow, Ring, Block };

struct MoveGizmo {
    QPointF origin;
    std::array<QPointF,3> tips;
    float unit=0; // world distance represented by one full-length handle
    MoveGizmo(const Camera &camera,QRect pane,QVector3D pivot,float modelScale,HandleShape shape=HandleShape::Arrow);
    int hit(QPointF pos) const;
    float displacement(int axis,QPointF drag) const;
    float scaleFactor(int axis,QPointF drag) const;
    float rotationDegrees(int axis,QPointF start,QPointF end) const;
    void draw(QPainter &p) const;
private:
    HandleShape shape;
    std::array<QPolygonF,3> rings;
    std::array<float,3> tipWeight{};
    int nearestRingSegment(int axis,QPointF point,double &distance) const;
    int labelSegment(int axis) const;
    float radiusPixels=0;
};
}
