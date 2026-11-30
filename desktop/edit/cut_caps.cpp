#include "cut_caps.h"
#include "third_party/earcut/earcut.hpp"
#include <QPolygonF>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <stdexcept>

namespace sc {
namespace {
using Id=uint32_t;
struct Loop {
    Ring ids;
    QVector3D center,normal;
    float radius=0;
    int parent=-1,depth=0;
};
struct Frame {
    QVector3D center,n,u,v;
    Frame(const Loop &l,QVector3D normal):center(l.center),n(normal.normalized()) {
        u=QVector3D::crossProduct(n,std::abs(n.z())<.8f?QVector3D(0,0,1):QVector3D(1,0,0)).normalized();
        v=QVector3D::crossProduct(n,u);
    }
    std::array<double,2> project(QVector3D p) const {
        p-=center; return {QVector3D::dotProduct(p,u),QVector3D::dotProduct(p,v)};
    }
};
Loop measure(Ring ring,const std::vector<QVector3D> &p) {
    Loop l; l.ids=std::move(ring);
    for(auto i:l.ids) l.center+=p[i];
    l.center/=float(l.ids.size());
    for(size_t k=0;k<l.ids.size();++k) {
        auto a=p[l.ids[k]]-l.center,b=p[l.ids[(k+1)%l.ids.size()]]-l.center;
        l.radius=std::max(l.radius,a.length());
        l.normal+=QVector3D::crossProduct(a,b);
    }
    // Scale before normalizing to support small features in model units.
    if(l.normal.lengthSquared()==0) throw std::runtime_error("The cut outline encloses no faces.");
    l.normal/=l.normal.length();
    return l;
}
bool contains(const Loop &outer,const Loop &inner,const std::vector<QVector3D> &points) {
    if(inner.radius>=outer.radius || std::abs(QVector3D::dotProduct(outer.normal,inner.normal))<.96f) return false;
    Frame f(outer,outer.normal);
    QPolygonF polygon;
    for(auto id:outer.ids) {auto xy=f.project(points[id]); polygon<<QPointF(xy[0],xy[1]);}
    for(auto id:inner.ids) {
        if(std::abs(QVector3D::dotProduct(points[id]-outer.center,outer.normal))>.015f*outer.radius) return false;
        auto xy=f.project(points[id]);
        if(!polygon.containsPoint({xy[0],xy[1]},Qt::OddEvenFill)) return false;
    }
    return true;
}

bool nondegenerate(const Triangle &triangle,const std::vector<QVector3D> &points) {
    const auto a=points[triangle[0]],b=points[triangle[1]],c=points[triangle[2]];
    const auto n=QVector3D::crossProduct(b-a,c-a);
    return std::isfinite(n.x()) && std::isfinite(n.y()) && std::isfinite(n.z()) &&
           (n.x()!=0 || n.y()!=0 || n.z()!=0);
}

// Validate the final 3D patch, including fallback disks and flat connecting
// strips. Opposite winding alone can hide a four-face non-manifold edge.
bool closesRim(const std::vector<const Loop*> &group,const std::vector<QVector3D> &points,
               const std::vector<Triangle> &patch) {
    struct Incidence { int count=0,balance=0; };
    std::map<std::pair<Id,Id>,Incidence> edges;
    auto visit=[&](Id a,Id b,int sign) {
        auto &edge=edges[std::minmax(a,b)];
        ++edge.count; edge.balance+=a<b ? sign : -sign;
    };
    for(const auto *loop:group) for(size_t i=0;i<loop->ids.size();++i)
        visit(loop->ids[i],loop->ids[(i+1)%loop->ids.size()],-1);
    for(const auto &triangle:patch) {
        if(!nondegenerate(triangle,points)) return false;
        for(int k=0;k<3;++k) visit(triangle[k],triangle[(k+1)%3],1);
    }
    return std::ranges::all_of(edges,[](const auto &entry) {
        return entry.second.count==2 && entry.second.balance==0;
    });
}

// Verify that every input edge survives exactly once, with matching winding,
// and every new interior edge has an opposite. Ear clipping may otherwise
// silently return a partial patch for an overlapping 2-D projection.
bool triangulate(const std::vector<const Loop*> &group,const Frame &frame,
                 const std::vector<QVector3D> &points,std::vector<Triangle> &tris) {
    using Coord=std::array<double,2>;
    std::vector<std::vector<Coord>> poly;
    std::vector<Id> ids;
    std::map<std::pair<Id,Id>,int> rim;
    for(auto l:group) {
        auto &ring=poly.emplace_back();
        for(size_t i=0;i<l->ids.size();++i) {
            auto id=l->ids[i],j=l->ids[(i+1)%l->ids.size()];
            ids.push_back(id); ring.push_back(frame.project(points[id]));
            rim[std::minmax(id,j)]+=id<j?1:-1;
        }
    }
    auto indices=mapbox::earcut<Id>(poly);
    if(indices.size()!=3*(ids.size()+2*(group.size()-1)-2)) return false;
    tris.clear();
    std::map<std::pair<Id,Id>,int> balance;
    for(size_t k=0;k<indices.size();k+=3) {
        Triangle t{ids[indices[k]],ids[indices[k+1]],ids[indices[k+2]]};
        if(!nondegenerate(t,points)) return false;
        tris.push_back(t);
        for(int i=0;i<3;++i) {
            auto a=t[i],b=t[(i+1)%3]; balance[std::minmax(a,b)]+=a<b?1:-1;
        }
    }
    std::erase_if(balance,[](auto &v){return !v.second;});
    if(balance==rim) return true;
    for(auto &[edge,n]:balance) n=-n;
    if(balance!=rim) return false;
    for(auto &t:tris) std::swap(t[1],t[2]);
    return true;
}

// Close against a plane at one extreme of the rim. This keeps every bridge
// on the same side of the plane, even when the original rim is saddle-shaped.
// Only the new cap uses projected points. The outer shell keeps its vertices.
void flatPatch(const std::vector<const Loop*> &group,const Frame &frame,
               std::vector<QVector3D> &points,std::vector<Triangle> &patch) {
    float low=0,high=0;
    for(const auto *loop:group) for(auto id:loop->ids) {
        float height=QVector3D::dotProduct(points[id]-frame.center,frame.n);
        low=std::min(low,height); high=std::max(high,height);
    }
    const float tolerance=group.front()->radius*8*std::numeric_limits<float>::epsilon();
    if(high-low<=tolerance) return;
    const float level=std::abs(low)<high ? low : high;
    std::map<Id,Id> projected;
    for(const auto *loop:group) for(auto id:loop->ids) {
        if(projected.contains(id)) continue;
        const auto original=points[id];
        const float offset=level-QVector3D::dotProduct(original-frame.center,frame.n);
        const auto foot=original+offset*frame.n;
        if(std::abs(offset)<=tolerance || foot==original) projected[id]=id;
        else { projected[id]=Id(points.size()); points.push_back(foot); }
    }
    for(auto &triangle:patch) for(auto &id:triangle) id=projected.at(id);
    for(const auto *loop:group) for(size_t i=0;i<loop->ids.size();++i) {
        const Id a=loop->ids[i],b=loop->ids[(i+1)%loop->ids.size()];
        const Id pa=projected.at(a),pb=projected.at(b);
        if(b!=pb) patch.push_back({a,b,pb});
        if(a!=pa) patch.push_back({a,pb,pa});
    }
}

// A space curve can fold over itself in every useful projection. Span it
// with a progressively smoothed inner ring; the original rim stays fixed.
std::vector<Triangle> curvedDisk(const Loop &l,std::vector<QVector3D> &p) {
    Ring inner;
    for(size_t k=0;k<l.ids.size();++k) {
        auto a=p[l.ids[(k+l.ids.size()-1)%l.ids.size()]],b=p[l.ids[k]],c=p[l.ids[(k+1)%l.ids.size()]];
        inner.push_back(Id(p.size())); p.push_back((a+2*b+c)*.175f+l.center*.3f);
    }
    Id center=Id(p.size()); p.push_back(l.center);
    std::vector<Triangle> result;
    for(size_t i=0;i<inner.size();++i) {
        auto j=(i+1)%inner.size();
        result.push_back({l.ids[i],l.ids[j],inner[j]});
        result.push_back({l.ids[i],inner[j],inner[i]});
        result.push_back({inner[i],inner[j],center});
    }
    return result;
}
}

std::vector<Triangle> capRings(std::vector<QVector3D> &p,std::vector<Ring> rings,CutFill fill) {
    std::vector<Loop> loops;
    for(auto &r:rings) loops.push_back(measure(std::move(r),p));
    std::sort(loops.begin(),loops.end(),[](auto &a,auto &b){return a.radius>b.radius;});
    for(int i=0;i<int(loops.size());++i) for(int j=i-1;j>=0;--j) {
        if(!contains(loops[j],loops[i],p) || QVector3D::dotProduct(loops[j].normal,loops[i].normal)>0) continue;
        loops[i].parent=j; loops[i].depth=loops[j].depth+1; break;
    }
    std::vector<Triangle> result;
    for(int i=0;i<int(loops.size());++i) {
        auto &l=loops[i]; if(l.depth%2) continue;
        std::vector<const Loop*> group{&l};
        for(auto &other:loops) if(other.parent==i) group.push_back(&other);
        std::vector<Triangle> patch;
        Frame f(l,l.normal);
        bool valid=triangulate(group,f,p,patch);
        // Retry oblique views for warped rims whose fitted plane folds.
        for(auto tilt:{.35f,-.35f,.8f,-.8f}) {
            if(valid) break;
            for(auto axis:{f.u,f.v}) {
                Frame trial(l,l.normal+axis*tilt);
                if(triangulate(group,trial,p,patch)) { f=trial; valid=true; break; }
            }
        }
        if(!valid) {
            if(group.size()!=1) throw std::runtime_error("Cannot determine how to fill this cut surface around its inner boundary.");
            if(fill==CutFill::Follow) patch=curvedDisk(l,p);
            else {
                // A folded spatial rim has no simple planar projection. Keep
                // the seam and bridge to a planar disk ordered by arc length.
                Ring disk;
                float length=0,arc=0;
                for(size_t k=0;k<l.ids.size();++k) length+=(p[l.ids[k]]-p[l.ids[(k+1)%l.ids.size()]]).length();
                for(size_t k=0;k<l.ids.size();++k) {
                    float angle=2*std::numbers::pi_v<float>*arc/length;
                    disk.push_back(Id(p.size())); p.push_back(l.center+.55f*l.radius*(f.u*std::cos(angle)+f.v*std::sin(angle)));
                    arc+=(p[l.ids[k]]-p[l.ids[(k+1)%l.ids.size()]]).length();
                }
                auto c=Id(p.size()); p.push_back(l.center); patch.clear();
                for(size_t k=0;k<disk.size();++k) {
                    auto j=(k+1)%disk.size();
                    patch.push_back({l.ids[k],l.ids[j],disk[j]});
                    patch.push_back({l.ids[k],disk[j],disk[k]});
                    patch.push_back({disk[k],disk[j],c});
                }
            }
        } else if(fill==CutFill::Flat) {
            flatPatch(group,f,p,patch);
        }
        if(!closesRim(group,p,patch))
            throw std::runtime_error("Cannot safely close this cut boundary. Adjust the selection or choose Open.");
        result.insert(result.end(),patch.begin(),patch.end());
    }
    return result;
}
}
