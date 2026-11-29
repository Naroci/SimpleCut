#include "mesh_selection.h"
#include <QVector2D>
#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <queue>
#include <limits>
#include <set>

namespace sc {
namespace {
float dot(QVector3D a,QVector3D b) { return QVector3D::dotProduct(a,b); }
float turn(QVector2D a,QVector2D b) { return a.x()*b.y()-a.y()*b.x(); }

// Limit a continuation to the silhouette of the supporting surface. Works in
// the surface's own frame, including for rotated models and oblique seams.
struct Footprint {
    QVector3D normal,origin,u,v;
    std::vector<QVector2D> hull;
    Footprint(QVector3D n,QVector3D p) : normal(n),origin(p) {
        u=QVector3D::crossProduct(n,std::abs(n.z())<.8f?QVector3D(0,0,1):QVector3D(1,0,0)).normalized();
        v=QVector3D::crossProduct(n,u);
    }
    QVector2D project(QVector3D p) const { return {dot(p-origin,u),dot(p-origin,v)}; }
    void build(std::vector<QVector2D> vertices) {
        std::sort(vertices.begin(),vertices.end(),[](auto a,auto b){
            return a.x()==b.x()?a.y()<b.y():a.x()<b.x();
        });
        vertices.erase(std::unique(vertices.begin(),vertices.end()),vertices.end());
        if(vertices.size()<3) return;
        auto add=[&](QVector2D p,size_t start) {
            while(hull.size()>=start+2 && turn(hull.back()-hull[hull.size()-2],p-hull.back())<=0)
                hull.pop_back();
            hull.push_back(p);
        };
        for(auto p:vertices) add(p,0);
        size_t start=hull.size();
        for(auto it=vertices.rbegin()+1;it!=vertices.rend();++it) add(*it,start-1);
        if(hull.size()>1) hull.pop_back();
    }
    bool contains(QVector3D p,float margin) const {
        auto q=project(p);
        for(size_t i=0;i<hull.size();++i) {
            auto a=hull[i],edge=hull[(i+1)%hull.size()]-a;
            if(turn(edge,q-a)<-margin*edge.length()) return false;
        }
        return hull.size()>=3;
    }
};
}
void MeshSelection::indexFeatures() {
    islandOf.assign(faces.size(),-1); plateOf.assign(faces.size(),-1);
    plateDepth.resize(faces.size());
    for(int seed=0;seed<int(faces.size());++seed) {
        if(islandOf[seed]>=0) continue;
        int id=int(islands.size());
        auto &island=islands.emplace_back();
        island.lo=island.hi=faces[seed].center;
        island.members.push_back(seed); islandOf[seed]=id;
        for(size_t k=0;k<island.members.size();++k) {
            const auto &f=faces[island.members[k]];
            for(int v:f.points) for(int a=0;a<3;++a) {
                island.lo[a]=std::min(island.lo[a],points[v][a]);
                island.hi[a]=std::max(island.hi[a],points[v][a]);
            }
            for(int j:f.neighbors) if(j>=0 && islandOf[j]<0) {
                islandOf[j]=id; island.members.push_back(j);
            }
        }
    }
    std::vector<bool> used(faces.size());
    std::vector<int> seen(faces.size(),-1);
    for(auto &island:islands) if(island.members.size()>=80) indexPlates(island,used,seen);
}

void MeshSelection::indexPlates(const Island &island,std::vector<bool> &used,std::vector<int> &seen) {
    auto seeds=island.members;
    std::sort(seeds.begin(),seeds.end(),[&](int a,int b){return faces[a].area>faces[b].area;});
    const float span=(island.hi-island.lo).length();
    struct Patch { std::vector<int> core; float area; QVector3D normal,center; };
    std::vector<Patch> patches;
    for(int seed:seeds) {
        if(used[seed]) continue;
        const auto &first=faces[seed];
        Patch patch{{seed},0,{},{}};
        used[seed]=true;
        for(size_t k=0;k<patch.core.size();++k) {
            const auto &f=faces[patch.core[k]];
            patch.area+=f.area; patch.normal+=f.normal*f.area; patch.center+=f.center*f.area;
            for(int j:f.neighbors) {
                if(j<0 || used[j]) continue;
                auto &g=faces[j];
                if(dot(first.normal,g.normal)<.78f || std::abs(dot(g.center-first.center,first.normal))>.013f*span) continue;
                used[j]=true; patch.core.push_back(j);
            }
        }
        if(patch.core.size()<6 || patch.area<span*span*.0015f || patch.normal.length()<.93f*patch.area) continue;
        // A smooth cylinder also has approximately planar strips. A plate
        // needs an actual rim, not merely the angle at which the flood stopped.
        double rim=0,hardRim=0;
        for(int i:patch.core) seen[i]=seed;
        for(int i:patch.core) for(int k=0;k<3;++k) {
            const auto &f=faces[i]; int j=f.neighbors[k];
            if(j>=0 && seen[j]==seed) continue;
            float length=(points[f.points[k]]-points[f.points[(k+1)%3]]).length();
            rim+=length;
            if(j<0 || dot(f.normal,faces[j].normal)<.84f) hardRim+=length;
        }
        if(rim==0 || hardRim<.38*rim) continue;
        patch.normal.normalize(); patch.center/=patch.area;
        patches.push_back(std::move(patch));
    }
    std::sort(patches.begin(),patches.end(),[](auto &a,auto &b){return a.area>b.area;});
    for(int i:island.members) seen[i]=-1;
    for(const auto &p:patches) {
        Footprint footprint(p.normal,p.center);
        std::vector<QVector2D> outline;
        for(int i:p.core) for(int vi:faces[i].points) outline.push_back(footprint.project(points[vi]));
        footprint.build(std::move(outline));
        const float radius=std::sqrt(p.area);
        auto members=p.core;
        int label=p.core.front();
        for(int i:members) seen[i]=label;
        // Include bevels, rivets, slots and the back of thin sheets. Crossing
        // an outline or going deeper into the support ends the proposal.
        for(size_t k=0;k<members.size();++k) {
            int i=members[k];

            for(int j:faces[i].neighbors) {
                if(j<0 || seen[j]==label) continue;
                seen[j]=label;
                auto c=faces[j].center;
                if(std::abs(dot(c-p.center,p.normal))>.26f*radius || !footprint.contains(c,.065f*radius)) continue;
                members.push_back(j);
            }
        }
        // When a matching rear sheet exists, fit its depth from opposing
        // face area. A loose slab alone also captures cloth behind armor.
        std::vector<std::pair<float,float>> rear;
        float rearArea=0,back=0;
        for(int i:members) {
            float z=dot(faces[i].center-p.center,p.normal)/radius;
            if(z<-.008f && dot(faces[i].normal,p.normal)<-.78f) {
                rear.emplace_back(z,faces[i].area); rearArea+=faces[i].area;
            }
        }
        if(rearArea>.2f*p.area) {
            std::sort(rear.begin(),rear.end());
            float cumulative=0;
            for(auto [z,area]:rear) {
                cumulative+=area;
                if(cumulative>=rearArea*.5f) { back=z; break; }
            }
        }
        for(int i:members) {
            if(plateOf[i]>=0) continue;
            float z=dot(faces[i].center-p.center,p.normal)/radius;
            plateOf[i]=label;
            plateDepth[i]=back<0 ? 3.6f*std::max({0.f,z,back-z}) : std::abs(z);
        }
    }
}

Region MeshSelection::region(int seed,const SelectionOptions &options) const {
    if(seed<0 || size_t(seed)>=faces.size()) return {};
    auto result=options.mode==DetectionMode::Concavities ? seamRegion(seed,options) : surfaceRegion(seed,options);
    if(options.mode==DetectionMode::Island) result.suggested=int(result.faces.size());
    int label=plateOf[seed];
    const bool usePlate=options.mode==DetectionMode::Plates ||
        (options.mode==DetectionMode::Automatic && result.faces.size()*2>=faces.size() && cuts[seed].score<.60f);
    const float depth=.26f-.10f*options.edgeProtection/100.f;
    if(label>=0 && usePlate && plateDepth[seed]<=depth) {
        std::vector<int> patch;
        float area=0;
        for(int i:result.faces) if(plateOf[i]==label && (plateDepth[i]<=depth || i==seed)) {
            patch.push_back(i); area+=faces[i].area;
        }
        if(patch.size()>=6) {
            auto refined=snapToCreases(patch,{seed},std::sqrt(area)*(.025f+.06f*options.edgeProtection/100.f));
            std::vector<bool> mask(faces.size());
            for(int i:refined) mask[i]=true;
            std::stable_partition(result.faces.begin(),result.faces.end(),[&](int i){return mask[i];});
            result.suggested=int(refined.size());
        }
    }
    result.buildStops();
    return result;
}

void Region::buildStops() {
    stops.clear();
    if(suggested<=0) return;
    // Fixed stops make a notch down the exact inverse of a notch up.
    for(int n=suggested;n>1;n=std::max(1,n-n/4-1)) stops.push_back(n);
    stops.push_back(1);
    std::reverse(stops.begin(),stops.end());
    int end=int(faces.size());
    for(int n=suggested;n<end;) {
        n=std::min(end,n+std::max(1,n/4));
        stops.push_back(n);
    }
}
int Region::step(int current,int direction) const {
    if(direction>0) {
        auto next=std::upper_bound(stops.begin(),stops.end(),current);
        return next==stops.end()?current:*next;
    }
    auto it=std::lower_bound(stops.begin(),stops.end(),current);
    return it==stops.begin()?current:*std::prev(it);
}
void MeshSelection::candidates(int node,QVector3D lo,QVector3D hi,std::vector<int> &result) const {
    const auto &b=tree[node];
    for(int a=0;a<3;++a) if(lo[a]>b.hi[a] || hi[a]<b.lo[a]) return;
    if(b.left<0) result.insert(result.end(),order.begin()+b.begin,order.begin()+b.end);
    else { candidates(b.left,lo,hi,result); candidates(b.right,lo,hi,result); }
}

bool MeshSelection::hasNearbyCenter(int node,int island,QVector3D center,float radiusSquared) const {
    const auto &box=tree[node];
    float distanceSquared=0;
    for(int axis=0;axis<3;++axis) {
        const float delta=std::max({box.lo[axis]-center[axis],center[axis]-box.hi[axis],0.f});
        distanceSquared+=delta*delta;
    }
    if(distanceSquared>radiusSquared) return false;
    if(box.left>=0)
        return hasNearbyCenter(box.left,island,center,radiusSquared) ||
               hasNearbyCenter(box.right,island,center,radiusSquared);
    for(int k=box.begin;k<box.end;++k) {
        const int face=order[k];
        if(islandOf[face]==island && (faces[face].center-center).lengthSquared()<=radiusSquared) return true;
    }
    return false;
}

void MeshSelection::extend(Region &region,int seed,const SelectionOptions &options) const {
    if(region.triedJoining || options.mode==DetectionMode::Island || !options.joinIslands || seed<0 || islands.size()<2) return;
    region.triedJoining=true;
    const int src=islandOf[seed];
    const auto &island=islands[src];
    const float span=(island.hi-island.lo).length();
    if(span<=0) return;
    const float gap=span*(.001f+.12f*options.gap/100.f);
    const QVector3D padding(gap,gap,gap);
    std::vector<int> nearby;
    candidates(0,island.lo-padding,island.hi+padding,nearby);
    std::erase_if(nearby,[&](int i){return islandOf[i]==src;});
    if(nearby.empty()) return;

    // Detect a real mating interface: opposed, overlapping planar surfaces.
    // Meshes joined only at export often have these "lids" on both pieces.
    struct Bin { float area=0; int anchor=-1; };
    std::map<std::array<int,3>,Bin> bins;
    for(int i:island.members) {
        auto &f=faces[i]; auto n=f.normal;
        auto &bin=bins[{qRound(n.x()*32),qRound(n.y()*32),qRound(n.z()*32)}];
        bin.area+=f.area;
        if(bin.anchor<0 || f.area>faces[bin.anchor].area) bin.anchor=i;
    }
    std::vector<Bin> planes;
    for(auto &[key,bin]:bins) if(bin.area>.015f*span*span) planes.push_back(bin);
    std::sort(planes.begin(),planes.end(),[](auto a,auto b){return a.area>b.area;});
    for(const auto &bin:planes) {
        const auto &anchor=faces[bin.anchor];
        Footprint footprint(anchor.normal,anchor.center);
        std::vector<QVector2D> outline;
        float area=0;
        for(int i:island.members) {
            auto &f=faces[i];
            if(dot(f.normal,anchor.normal)<.997f || std::abs(dot(f.center-anchor.center,anchor.normal))>.004f*span) continue;
            area+=f.area;
            for(int vi:f.points) outline.push_back(footprint.project(points[vi]));
        }
        if(area<.015f*span*span) continue;
        footprint.build(std::move(outline));
        const float radius=std::sqrt(area/std::numbers::pi_v<float>);
        std::vector<int> front;
        float matched=0;
        for(int i:nearby) {
            const auto &f=faces[i];
            if(dot(f.normal,anchor.normal)>-.96f || std::abs(dot(f.center-anchor.center,anchor.normal))>gap ||
               !footprint.contains(f.center,0)) continue;
            front.push_back(i); matched+=f.area;
        }
        if(matched<area*.15f) continue;
        // Nearby folds can sit inside the projected lid without being a
        // continuation of it. Seed only opposing faces on the actual mating
        // plane, then charge for travel around inward bends on the receiver.
        std::vector<std::pair<float,float>> offsets;
        for(int i:front) offsets.emplace_back(dot(faces[i].center-anchor.center,anchor.normal),faces[i].area);
        std::sort(offsets.begin(),offsets.end());
        float median=0,acc=0;
        for(auto [z,a]:offsets) { acc+=a; median=z; if(acc>=matched*.5f) break; }
        std::erase_if(front,[&](int i){
            return std::abs(dot(faces[i].center-anchor.center,anchor.normal)-median)>radius*.025f;
        });
        float alignedArea=0;
        for(int i:front) alignedArea+=faces[i].area;
        if(alignedArea<area*.15f) continue;
        std::vector<int> accepted;
        using Entry=std::pair<float,int>;
        for(float depth:{.66f,1.0f}) {
            std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> queue;
            std::vector<float> travel(faces.size(),std::numeric_limits<float>::infinity());
            for(int i:front) {travel[i]=0; queue.emplace(0,i);}
            std::vector<int> wave;
            while(!queue.empty()) {
                auto [d,i]=queue.top(); queue.pop();
                if(d!=travel[i]) continue;
                wave.push_back(i);
                for(int j:faces[i].neighbors) {
                    if(j<0) continue;
                    const auto &a=faces[i],&b=faces[j];
                    auto delta=b.center-a.center;
                    bool concave=dot(delta,a.normal-b.normal)>0;
                    float bend=1-std::clamp(dot(a.normal,b.normal),-1.f,1.f);
                    float next=d+delta.length()*(1+bend*(concave ? .08f*options.edgeProtection : .1f));
                    if(next>=travel[j]) continue;
                    const auto &piece=islands[islandOf[j]];
                    bool compact=(piece.hi-piece.lo).length()<1.35f*span;
                    float t=dot(b.center-anchor.center,anchor.normal)-median;
                    if(!compact && (t < -radius*.04f || t>depth*radius ||
                       next>1.28f*depth*radius || !footprint.contains(b.center,.02f*radius))) continue;
                    travel[j]=next; queue.emplace(next,j);
                }
            }
            auto refined=snapToCreases(wave,accepted.empty()?front:accepted,radius*(.1f+.24f*options.edgeProtection/100.f));
            if(refined.size()>accepted.size()) {
                std::vector<bool> previous(faces.size());
                for(int i:accepted) previous[i]=true;
                for(int i:refined) if(!previous[i]) region.faces.push_back(i);
                region.stops.push_back(int(region.faces.size()));
                accepted=std::move(refined);
            }

        }
        return;
    }
    // For separated pieces without a flat mating surface, require nearby
    // surface samples and comparable size before including a whole island.
    std::set<int> neighbors;
    for(int i:nearby) {
        int other=islandOf[i];
        if(neighbors.contains(other)) continue;
        const auto &piece=islands[other];
        if((piece.hi-piece.lo).length()>1.35f*span) continue;
        if(hasNearbyCenter(0,src,faces[i].center,gap*gap)) neighbors.insert(other);
    }
    for(int other:neighbors) {
        auto &members=islands[other].members;
        region.faces.insert(region.faces.end(),members.begin(),members.end());
        region.stops.push_back(int(region.faces.size()));
    }
}
}
