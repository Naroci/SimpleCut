#pragma once
#include "core/model.h"
#include <QMatrix4x4>
#include <QPointF>

namespace sc {
struct Camera {
    QVector3D target;
    float yaw = -27, pitch = 11, roll = 0, distance = 3.3f, fittedDistance = 3.3f;
    bool orthographic = false;
    QVector3D backward() const;
    QVector3D right() const;
    QVector3D up() const;
    QMatrix4x4 view() const;
    QMatrix4x4 projection(float aspect) const;
    void frame(const Model &model, QVector3D center, float scale, float aspect);
    void zoom(float steps);
    void pan(QPointF pixels, QSize pane);
    void orbit(QPointF pixels,float degreesPerPixel);
    void dolly(float initialDistance,float initialEdge,float currentEdge,bool invert);
    static float tangent(float aspect) { return 0.72f / std::max(1.f,aspect); } // Blender 50 mm viewport lens
};
}
