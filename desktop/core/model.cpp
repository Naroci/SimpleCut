#include "model.h"
#include <algorithm>

namespace sc {
QVector3D transformNormal(const QMatrix3x3 &matrix,QVector3D n) {
    QVector3D result;
    for(int a=0;a<3;++a) result[a]=matrix(a,0)*n.x()+matrix(a,1)*n.y()+matrix(a,2)*n.z();
    return result.normalized();
}

void appendPart(Model &doc,Part part,const std::vector<uint32_t> &triangles) {
    uint32_t base=uint32_t(doc.vertices.size());
    QVector4D color;
    if(auto c=part.materialColor) color={c->redF(),c->greenF(),c->blueF(),1};
    for(size_t i=0;i<part.positions.size();++i) {
        auto p=part.positions[i];
        if(doc.vertices.empty()) doc.minimum=doc.maximum=p;
        for(int a=0;a<3;++a) {
            doc.minimum[a]=std::min(doc.minimum[a],p[a]); doc.maximum[a]=std::max(doc.maximum[a],p[a]);
        }
        doc.vertices.push_back({p,part.normals.empty()?QVector3D(0,0,1):part.normals[i],part.colors.empty()?color:part.colors[i]});
    }
    for(auto v:triangles) doc.triangles.push_back(base+v);
    size_t offset=0;
    for(auto n:part.faceSizes) {
        for(uint32_t k=0;k<n;++k) {
            doc.edges.push_back(base+part.corners[offset+k]);
            doc.edges.push_back(base+part.corners[offset+(k+1)%n]);
        }
        offset+=n;
    }
    part.triangleIndexCount=triangles.size();
    doc.parts.push_back(std::move(part));
}

}
