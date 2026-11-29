#pragma once
#include "camera.h"
#include <QPainter>

namespace sc {
struct MoveGizmo {
    QPointF origin;
    std::array<QPointF,3> tips;
    float unit=0; // world distance represented by one full-length arrow
    MoveGizmo(const Camera &camera,QRect pane,QVector3D pivot,float modelScale);
    int hit(QPointF pos) const;
    float displacement(int axis,QPointF drag) const;
    void draw(QPainter &p) const;
};
}
