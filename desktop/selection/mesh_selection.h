#pragma once
#include "core/model.h"
#include <array>
#include <QBitArray>
#include <span>

namespace sc {
enum class DetectionMode { Automatic, Island, Plates, Bottlenecks, Concavities };
struct SelectionOptions {
    bool joinIslands=true;
    int gap=45, edgeProtection=70; // Slider values, 0–100.
    DetectionMode mode=DetectionMode::Automatic;
};

// Face IDs refer to triangles in the original document, shared by every camera.
struct Region {
    std::vector<int> faces; // Nested proposals, ordered outward from the hit.
    int suggested = 0;
    std::vector<int> stops;
    bool triedJoining=false;
    void buildStops();
    int step(int current,int direction) const;
};

// Normalized positions. Normal pairs mark possible silhouettes of the
// selected surface; zero normals mark actual selection boundary edges.
struct OutlineEdge {
    QVector3D start, end, normalA, normalB;
};

struct SelectionOutline {
    std::vector<OutlineEdge> edges;
    int boundaryCount=0;
};

struct PartMetrics {
    QVector3D minimum,maximum;
    size_t pointCount=0;
};

class MeshSelection {
public:
    explicit MeshSelection(const Model &model);
    const PartMetrics &partMetrics(int id) const { return metrics.at(id); }
    // Ray in normalized viewport coordinates, independent of the render backend.
    int pick(QVector3D origin, QVector3D direction,const QBitArray &hiddenFaces={}) const;
    // Triangle centroids and viewport planes share normalized document coordinates.
    QVector3D faceCenter(int face) const { return faces.at(face).center; }
    Region region(int seed,const SelectionOptions &options={}) const;
    std::vector<int> checkedFaces(const Region &region,int count) const;
    Region removalRegion(const std::vector<int> &selected,int hit,int origin,
                                    const Region &proposal) const;
    // Homogeneous camera vectors in normalized mesh coordinates: w=1 for
    // an eye position, w=0 for the direction toward an orthographic camera.
    SelectionOutline outline(std::span<const int> selected,std::span<const QVector4D> views={}) const;
    void extend(Region &region,int seed,const SelectionOptions &options={}) const;

private:
    std::vector<PartMetrics> metrics;
    struct Face {
        std::array<int,3> points, neighbors{-1,-1,-1};
        QVector3D center, normal;
        float area = 0;
    };
    struct Bounds {
        QVector3D lo, hi;
        int begin, end, left = -1, right = -1;
    };
    struct Cut {
        int axis=0, sign=1;
        float limit=0, score=0;
    };
    struct Island { std::vector<int> members; QVector3D lo,hi; };
    std::vector<Island> islands;
    std::vector<int> islandOf, plateOf;
    std::vector<float> plateDepth;
    void indexFeatures();
    void indexPlates(const Island &island,std::vector<bool> &used,std::vector<int> &seen);
    std::vector<int> snapToCreases(const std::vector<int> &members,const std::vector<int> &anchors,float width) const;
    Region seamRegion(int seed,const SelectionOptions &options) const;
    Region surfaceRegion(int seed,const SelectionOptions &options) const;
    bool hasNearbyCenter(int node,int island,QVector3D center,float radiusSquared) const;
    void candidates(int node,QVector3D lo,QVector3D hi,std::vector<int> &result) const;
    void findNarrowCuts(int axis,int sign);
    std::vector<Cut> cuts;
    std::vector<QVector3D> points;
    std::vector<Face> faces;
    std::vector<int> order;
    std::vector<Bounds> tree;
    int build(int begin, int end);
    void intersect(int node, QVector3D origin, QVector3D direction, float &nearest, int &hit,const QBitArray &hiddenFaces) const;
};
}
