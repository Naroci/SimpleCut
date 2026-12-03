#include "model_edit.h"
#include "cut_caps.h"
#include <algorithm>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>

namespace sc {
namespace {
using Id=uint32_t;
using Edge=std::pair<Id,Id>;
struct Incidence { int counts[2]{}; Edge selected{},rest{}; };

std::vector<Ring> seamLoops(const std::map<Edge,Incidence> &edges) {
    std::multimap<Id,Id> next;
    for(auto &[key,e]:edges) {
        if(!e.counts[0] || !e.counts[1]) continue;
        if(e.counts[0]!=1 || e.counts[1]!=1 || e.selected.first!=e.rest.second)
            throw std::runtime_error("Ambiguous cut edge. Adjust the selection or choose Open.");
        next.emplace(e.selected.second,e.selected.first);
    }
    std::vector<Ring> loops;
    while(!next.empty()) {
        Ring path;
        std::map<Id,size_t> active;
        Id v=next.begin()->first;
        for(;;) {
            if(auto it=active.find(v);it!=active.end()) {
                auto start=it->second;
                if(path.size()-start<3) throw std::runtime_error("Degenerate cut boundary.");
                loops.emplace_back(path.begin()+start,path.end());
                for(auto w:loops.back()) active.erase(w);
                path.resize(start);
                if(path.empty()) break;
            }
            auto edge=next.find(v);
            if(edge==next.end()) throw std::runtime_error("The cut boundary is open. Select a closed region to fill it.");
            active[v]=path.size(); path.push_back(v);
            v=edge->second; next.erase(edge);
        }
    }
    return loops;
}

// Keep the original render vertex identity (including split normals). Position
// welding is only for tracing cut loops and must never smooth the outer shell.
struct SurfaceSide {
    Part part;
    std::vector<Id> triangles;
    std::vector<int> local;

    SurfaceSide(const Part &source, QString name) : local(source.positions.size(),-1) {
        part.materialColor=source.materialColor;
        part.orientation=source.orientation;
        part.name=std::move(name);
    }

    void triangle(const Part &source,const Triangle &ids) {
        for(Id id:ids) {
            auto &mapped=local.at(id);
            if(mapped<0) {
                mapped=int(part.positions.size());
                part.positions.push_back(source.positions[id]);
                if(!source.colors.empty()) part.colors.push_back(source.colors[id]);
                if(!source.normals.empty()) part.normals.push_back(source.normals[id]);
            }
            triangles.push_back(Id(mapped));
        }
    }

    void appendCap(const std::vector<QVector3D> &points,const std::vector<Triangle> &patch,bool reverse,CutFill fill) {
        if(patch.empty()) return;
        if(part.normals.empty()) part.normals.resize(part.positions.size(),QVector3D(0,0,1));
        const size_t firstCap=part.positions.size();
        std::map<Id,Id> capVertices;
        for(auto tri:patch) {
            if(reverse) std::swap(tri[1],tri[2]);
            auto n=QVector3D::crossProduct(points[tri[1]]-points[tri[0]],points[tri[2]]-points[tri[0]]);
            // A planar lid has a hard edge against its connecting strip.
            // A form-following patch shares normals only within the new cap.
            const auto faceNormal=fill==CutFill::Flat ? n.normalized() : QVector3D{};
            for(auto id:tri) {
                Id index=Id(part.positions.size());
                if(fill==CutFill::Flat) {
                    part.positions.push_back(points[id]);
                    part.normals.push_back(faceNormal);
                } else {
                    auto [it,added]=capVertices.try_emplace(id,index);
                    index=it->second;
                    if(added) {
                        part.positions.push_back(points[id]);
                        part.normals.emplace_back();
                    }
                    part.normals[index]+=n;
                }
                part.corners.push_back(index);
                triangles.push_back(index);
            }
            part.faceSizes.push_back(3);
        }
        if(!part.colors.empty()) part.colors.resize(part.positions.size(),part.colors.front());
        if(fill!=CutFill::Flat) for(size_t i=firstCap;i<part.normals.size();++i) part.normals[i].normalize();
    }
};

// Only edges whose two endpoints occur on both sides can be part of a cut.
// Weld by position here because STL/OBJ normal seams can have separate IDs.
// Keep all incidences of candidate edges so non-manifold cuts are detected.
std::vector<Ring> cutRims(const Part &source,std::span<const Id> indices,size_t base,
                          const std::vector<bool> &selected,size_t first,const SurfaceSide (&sides)[2],
                          std::vector<QVector3D> &points) {
    constexpr Id missing=std::numeric_limits<Id>::max();
    auto key=[](QVector3D p){return std::array{p.x(),p.y(),p.z()};};
    const int small=sides[1].part.positions.size()<sides[0].part.positions.size() ? 1 : 0;
    std::map<std::array<float,3>,Id> candidates;
    for(const auto p:sides[small].part.positions) candidates.try_emplace(key(p),missing);

    std::vector<Id> rimId(source.positions.size(),missing);
    for(size_t i=0;i<source.positions.size();++i) {
        if(sides[1-small].local[i]<0) continue;
        auto it=candidates.find(key(source.positions[i]));
        if(it==candidates.end()) continue;
        if(it->second==missing) {
            it->second=Id(points.size());
            points.push_back(source.positions[i]);
        }
        rimId[i]=it->second;
    }
    if(points.empty()) return {};
    for(size_t i=0;i<source.positions.size();++i)
        if(sides[small].local[i]>=0 && sides[1-small].local[i]<0)
            rimId[i]=candidates.at(key(source.positions[i]));

    std::map<Edge,Incidence> edges;
    for(size_t i=0;i<indices.size();i+=3) {
        const Triangle ids{rimId[indices[i]-base],rimId[indices[i+1]-base],rimId[indices[i+2]-base]};
        const int side=selected[first+i/3];
        for(int k=0;k<3;++k) {
            const Id a=ids[k],b=ids[(k+1)%3];
            if(a==missing || b==missing || a==b) continue;
            auto &edge=edges[std::minmax(a,b)];
            ++edge.counts[side]; (side?edge.selected:edge.rest)={a,b};
        }
    }
    return seamLoops(edges);
}

// Copy complete original polygons for OBJ and wireframe. Only a polygon
// crossed by the selection needs the renderer's triangulation.
void copyPolygons(const Part &src,std::span<const Id> indices,size_t base,
                  const std::vector<bool> &selected,size_t first,SurfaceSide (&sides)[2],bool keepSelected) {
    size_t f=0,corner=0;
    // Stamp polygon membership once, including for large imported n-gons.
    std::vector<size_t> polygon(src.positions.size());
    auto copyTriangle=[&](size_t face) {
        if(selected[first+face] && !keepSelected) return;
        auto &out=sides[selected[first+face]];
        out.part.faceSizes.push_back(3);
        for(int k=0;k<3;++k)
            out.part.corners.push_back(Id(out.local[indices[3*face+k]-base]));
    };
    for(auto count:src.faceSizes) {
        if(count<3) break;
        const size_t stop=f+(count-2);
        if(stop>indices.size()/3) break;
        const auto corners=std::span(src.corners).subspan(corner,count);
        const size_t stamp=corner+1;
        const bool side=selected[first+f];
        bool intact=true;
        for(auto id:corners) {
            polygon[id]=stamp;
            if(sides[side].local[id]<0) intact=false;
        }
        bool matches=true;
        for(size_t j=f;j<stop;++j) {
            if(selected[first+j]!=side) intact=false;
            for(int k=0;k<3;++k) {
                if(polygon[indices[3*j+k]-base]!=stamp) matches=false;
            }
        }
        if(!matches) break;
        if(intact && (keepSelected || !side)) {
            auto &out=sides[side];
            out.part.faceSizes.push_back(count);
            for(auto id:corners) out.part.corners.push_back(Id(out.local[id]));
        } else {
            for(size_t j=f;j<stop;++j) copyTriangle(j);
        }
        f=stop;
        corner+=count;
    }
    // Importers can drop degenerate polygon corners during tessellation.
    for(;f<indices.size()/3;++f) copyTriangle(f);
}

void appendOriginal(Model &result,const Model &source,const Part &part,size_t first,size_t base) {
    auto indices=std::span(source.triangles).subspan(first,part.triangleIndexCount);
    std::vector<Id> local;
    local.reserve(indices.size());
    for(Id index:indices) local.push_back(Id(index-base));
    appendPart(result,part,local);
}

CutResult partitionSelection(const Model &source,std::span<const int> selection,CutFill fill,bool keepSelected) {
    std::vector<bool> selected(source.triangles.size()/3);
    size_t marked=0;
    for(int id:selection) {
        if(id<0 || size_t(id)>=selected.size()) throw std::runtime_error("This selection belongs to a different model.");
        if(!selected[id]) {selected[id]=true; ++marked;}
    }
    if(!marked) throw std::runtime_error("Select faces first.");
    if(keepSelected && marked==selected.size()) throw std::runtime_error("Select part of the model to separate it.");
    CutResult result{std::make_shared<Model>(),-1};
    std::set<QString> names;
    for(auto &p:source.parts) names.insert(p.name);
    size_t first=0,base=0;
    for(auto &part:source.parts) {
        size_t end=first+part.triangleIndexCount/3;
        size_t count=std::count(selected.begin()+first,selected.begin()+end,true);
        if(count==0 || count==end-first) {
            if(keepSelected && count && result.detached<0) result.detached=int(result.model->parts.size());
            if(!count || keepSelected) appendOriginal(*result.model,source,part,first*3,base);
        } else {
            auto stem=(part.name.isEmpty()?QString("Mesh"):part.name)+"_Selection";
            auto name=stem;
            for(int n=2;names.contains(name);++n) name=stem+QString("_%1").arg(n);
            names.insert(name);
            SurfaceSide sides[]{SurfaceSide(part,part.name),SurfaceSide(part,name)};
            for(size_t i=first;i<end;++i) {
                // A capped deletion needs both sets of rim vertices. An open deletion only needs the survivor.
                if(selected[i] && !keepSelected && fill==CutFill::Open) continue;
                Triangle original;
                for(int k=0;k<3;++k) original[k]=Id(source.triangles[3*i+k]-base);
                int side=selected[i];
                sides[side].triangle(part,original);
            }
            auto indices=std::span(source.triangles).subspan(first*3,(end-first)*3);
            copyPolygons(part,indices,base,selected,first,sides,keepSelected);
            if(fill!=CutFill::Open) {
                std::vector<QVector3D> points;
                auto rings=cutRims(part,indices,base,selected,first,sides,points);
                const auto patch=capRings(points,std::move(rings),fill);
                sides[0].appendCap(points,patch,true,fill);
                if(keepSelected) sides[1].appendCap(points,patch,false,fill);
            }
            sides[0].part.objectId=part.objectId;
            sides[1].part.objectId=QUuid::createUuid();
            appendPart(*result.model,std::move(sides[0].part),sides[0].triangles);
            if(keepSelected) {
                if(result.detached<0) result.detached=int(result.model->parts.size());
                appendPart(*result.model,std::move(sides[1].part),sides[1].triangles);
            }
        }
        first=end; base+=part.positions.size();
    }
    return result;
}

} // namespace

CutResult cutSelection(const Model &source,std::span<const int> selection,CutFill fill) {
    return partitionSelection(source,selection,fill,true);
}

std::shared_ptr<Model> deleteSelection(const Model &source,std::span<const int> selection,CutFill fill) {
    return partitionSelection(source,selection,fill,false).model;
}

std::shared_ptr<Model> deleteObject(const Model &source,int object) {
    if(object<0 || size_t(object)>=source.parts.size()) throw std::runtime_error("Select an object first.");
    auto result=std::make_shared<Model>();
    size_t first=0,base=0;
    for(size_t i=0;i<source.parts.size();++i) {
        const auto &part=source.parts[i];
        if(i!=size_t(object)) appendOriginal(*result,source,part,first,base);
        first+=part.triangleIndexCount;
        base+=part.positions.size();
    }
    return result;
}

std::shared_ptr<Model> movePart(const Model &source,int id,QVector3D delta) {
    PartTransform transform;
    transform.matrix.translate(delta);
    return transformedModel(source,{{id,transform}});
}

std::shared_ptr<Model> transformedModel(const Model &source,const QMap<int,PartTransform> &transforms) {
    if(!transforms.isEmpty() && (transforms.firstKey()<0 || size_t(transforms.lastKey())>=source.parts.size()))
        throw std::runtime_error("No object selected.");
    auto result=std::make_shared<Model>(source);
    size_t base=0;
    for(int id=0;id<int(result->parts.size());++id) {
        auto &part=result->parts[id];
        auto it=transforms.constFind(id);
        if(it!=transforms.cend()) {
            const auto &matrix=it->matrix;
            const auto normalMatrix=matrix.normalMatrix();
            part.orientation=(it->rotation*part.orientation).normalized();
            for(size_t i=0;i<part.positions.size();++i) {
                auto &vertex=result->vertices[base+i];
                vertex.position=part.positions[i]=matrix.map(part.positions[i]);
                if(matrix.flags()>QMatrix4x4::Translation) {
                    vertex.normal=transformNormal(normalMatrix,vertex.normal);
                    if(!part.normals.empty()) part.normals[i]=vertex.normal;
                }
            }
        }
        base+=part.positions.size();
    }
    if(result->vertices.empty()) return result;
    result->minimum=result->maximum=result->vertices.front().position;
    for(auto &v:result->vertices) for(int a=0;a<3;++a) {
        result->minimum[a]=std::min(result->minimum[a],v.position[a]);
        result->maximum[a]=std::max(result->maximum[a],v.position[a]);
    }
    return result;
}
}
