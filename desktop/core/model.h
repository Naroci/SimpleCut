#pragma once
#include <QVector3D>
#include <QUuid>
#include <QQuaternion>
#include <QMatrix4x4>
#include <QString>
#include <QColor>
#include <QVector4D>
#include <optional>
#include <cstdint>
#include <vector>

namespace sc {
struct Part {
    QString name;
    std::optional<QColor> materialColor;
    std::vector<QVector3D> positions, normals;
    std::vector<uint32_t> corners;
    std::vector<uint32_t> faceSizes;
    size_t triangleIndexCount = 0;  // This part’s contiguous range in Model::triangles.
    QQuaternion orientation;
    std::vector<QVector4D> colors; // Optional display RGB per mesh vertex.
    QUuid objectId; // Document identity, independent of names and row order.
};

// Cumulative affine transform from the immutable mesh revision. Rotation is
// tracked separately because successive world-axis scales can introduce shear.
struct PartTransform {
    QMatrix4x4 matrix;
    QQuaternion rotation;
    bool operator==(const PartTransform &) const = default;
};

QVector3D transformNormal(const QMatrix3x3 &matrix,QVector3D normal);

struct Vertex { QVector3D position, normal; QVector4D material; };
struct Model {
    std::vector<Part> parts;                 // Original polygons in file coordinates.
    std::vector<Vertex> vertices;            // Derived triangles for display and STL.
    std::vector<uint32_t> triangles, edges;
    QVector3D minimum, maximum;
};
// Append original polygons and their local triangulation to a document.
void appendPart(Model &doc,Part part,const std::vector<uint32_t> &triangles);
}
