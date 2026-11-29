#include "camera.h"
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace sc {
QVector3D Camera::backward() const {
    const float y = qDegreesToRadians(yaw), p = qDegreesToRadians(pitch);
    return {std::sin(y)*std::cos(p), -std::cos(y)*std::cos(p), std::sin(p)};
}
QVector3D Camera::right() const {
    const float y = qDegreesToRadians(yaw);
    QVector3D axis(std::cos(y),std::sin(y),0);
    const float r=qDegreesToRadians(roll);
    return axis*std::cos(r)+QVector3D::crossProduct(backward(),axis)*std::sin(r);
}
QVector3D Camera::up() const { return QVector3D::crossProduct(backward(),right()); }
QMatrix4x4 Camera::view() const {
    QMatrix4x4 v;
    v.lookAt(target + backward()*distance,target,up());
    return v;
}
QMatrix4x4 Camera::projection(float aspect) const {
    QMatrix4x4 p;
    const float h = distance*tangent(aspect);
    if (orthographic) p.ortho(-h*aspect,h*aspect,-h,h,-10000.f,10000.f);
    else p.perspective(qRadiansToDegrees(2*std::atan(tangent(aspect))),aspect,std::max(0.00005f,distance*0.001f),distance+100.f);
    return p;
}
void Camera::frame(const Model &model, QVector3D center, float scale, float aspect) {
    target = {};
    const auto horizontal = right() / (aspect*tangent(aspect));
    const auto vertical = up() / tangent(aspect);
    const auto depthAxis = orthographic ? QVector3D{} : backward();
    float needed = 0;
    for (const auto &vertex : model.vertices) {
        const auto point = (vertex.position-center)*scale;
        const float w = std::abs(QVector3D::dotProduct(point,horizontal));
        const float h = std::abs(QVector3D::dotProduct(point,vertical));
        needed = std::max(needed,std::max(w,h)+QVector3D::dotProduct(point,depthAxis));
    }
    distance = fittedDistance = std::max(0.01f,needed*1.12f);
}
void Camera::zoom(float steps) {
    distance = std::clamp(distance * std::pow(1.2f,-steps),fittedDistance/1000,fittedDistance*1000);
}
void Camera::pan(QPointF pixels,QSize pane) {
    target += (-right()*pixels.x() + up()*pixels.y()) * (1.44f*distance/std::max({1,pane.width(),pane.height()}));
}
void Camera::orbit(QPointF pixels,float degreesPerPixel) {
    yaw -= float(pixels.x())*degreesPerPixel*(std::cos(qDegreesToRadians(pitch))<0?-1:1);
    pitch = std::remainder(pitch + float(pixels.y())*degreesPerPixel,360.f);
}
void Camera::dolly(float initialDistance,float initialEdge,float currentEdge,bool invert) {
    float a=5+initialEdge,b=5+currentEdge;
    if(invert) std::swap(a,b);
    distance=std::clamp(initialDistance*(2*b/std::max(a,1.f)-1),fittedDistance/1000,fittedDistance*1000);
}
}
