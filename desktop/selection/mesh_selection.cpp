#include "mesh_selection.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <queue>
#include <set>
#include <tuple>
#include <unordered_map>

namespace sc {
namespace {
float dot(QVector3D a, QVector3D b) { return QVector3D::dotProduct(a,b); }
QVector3D cross(QVector3D a, QVector3D b) { return QVector3D::crossProduct(a,b); }
}

MeshSelection::MeshSelection(const Model &model) {
    auto center = model.minimum*.5f + model.maximum*.5f;
    auto half = model.maximum*.5f - model.minimum*.5f;
    float scale = 1.f / std::max({half.x(),half.y(),half.z(),1e-15f});
    for (auto &v : model.vertices) points.push_back((v.position-center)*scale);

    // STL and OBJ normal seams can duplicate a vertex; weld for topology only.
    std::vector<int> welded;
    welded.reserve(model.vertices.size());
    size_t uniqueCount;
    {
        std::map<std::array<float,3>,int> unique;
        for (const auto &v : model.vertices) {
            const auto p=v.position;
            auto it=unique.try_emplace({p.x(),p.y(),p.z()},int(unique.size())).first;
            welded.push_back(it->second);
        }
        uniqueCount=unique.size();
    }
    // The renderer concatenates each part's positions. Reuse their welded IDs
    // for exact property counts instead of sorting millions of points on click.
    {
        std::vector<int> lastPart(uniqueCount,-1);
        size_t vertex=0;
        for(int id=0;id<int(model.parts.size());++id) {
            const auto &positions=model.parts[id].positions;
            auto &part=metrics.emplace_back();
            if(positions.empty()) continue;
            part.minimum=part.maximum=positions.front();
            for(const auto &position:positions) {
                int &last=lastPart[welded[vertex++]];
                if(last==id) continue;
                last=id; ++part.pointCount;
                for(int axis=0;axis<3;++axis) {
                    part.minimum[axis]=std::min(part.minimum[axis],position[axis]);
                    part.maximum[axis]=std::max(part.maximum[axis],position[axis]);
                }
            }
        }
    }
    size_t corner=0;
    for (size_t p=0; p<model.parts.size(); ++p) {
        // Never connect coincident faces from different source parts.
        std::unordered_map<uint64_t, std::pair<int,int>> edges;
        const auto end=corner+model.parts[p].triangleIndexCount;
        for (; corner<end; corner+=3) {
            const int id=int(faces.size());
            auto &f=faces.emplace_back();
            for (int j=0;j<3;++j) f.points[j]=int(model.triangles[corner+j]);
            auto a=points[f.points[0]], b=points[f.points[1]], c=points[f.points[2]];
            f.center=(a+b+c)/3;
            auto n=cross(b-a,c-a);
            auto len=n.length();
            f.area=len*.5f;
            if (len>0) f.normal=n/len;
            for(int j=0;j<3;++j) {
                const auto [lo,hi]=std::minmax(welded[f.points[j]],welded[f.points[(j+1)%3]]);
                if(lo==hi) continue;
                uint64_t key=(uint64_t(lo)<<32)|uint32_t(hi);
                auto [it,inserted]=edges.try_emplace(key,id,j);
                if(inserted) continue;
                const auto [other,slot]=it->second;
                if(other<0 || other==id) continue;
                auto &neighbor=faces[other].neighbors[slot];
                if(neighbor>=0) { // More than two faces: ambiguous/non-manifold boundary.
                    for(auto &back:faces[neighbor].neighbors) if(back==other) back=-1;
                    neighbor=-1;
                    it->second.first=-1;
                } else {
                    neighbor=id;
                    f.neighbors[j]=other;
                }
            }
        }
    }
    order.resize(faces.size());
    std::iota(order.begin(),order.end(),0);
    if(!order.empty()) build(0,int(order.size()));
    indexFeatures();
    cuts.resize(faces.size());
    if(faces.size()>=80)
        for(int axis=0;axis<3;++axis) for(int sign:{-1,1}) findNarrowCuts(axis,sign);
}

// Sweep planes through the mesh in both directions. Each connected cap has
// its own perimeter, so nearby limbs at the same height stay independent.
// The merge tree records membership at each cut without copying face lists.
void MeshSelection::findNarrowCuts(int axis,int sign) {
    const int count=int(faces.size());
    std::vector<int> sorted(count);
    std::iota(sorted.begin(),sorted.end(),0);
    auto height=[&](int id){return sign*faces[id].center[axis];};
    std::sort(sorted.begin(),sorted.end(),[&](int a,int b){return height(a)<height(b);});
    float start=height(sorted.front()), span=height(sorted.back())-start;
    if(span<1e-7f) return;
    struct Cap {
        int parent=-1, node=-1, size=1;
        double area=0, boundary=0;
        QVector3D lo,hi;
    };
    struct Branch { int a=-1,b=-1; Cut cut; };
    std::vector<Cap> caps(count);
    std::vector<Branch> branches(count);
    branches.reserve(2*size_t(count));
    auto root=[&](int i) {
        while(i!=caps[i].parent) {
            caps[i].parent=caps[caps[i].parent].parent;
            i=caps[i].parent;
        }
        return i;
    };
    std::set<int> active;
    int cursor=0;
    const int u=(axis+1)%3, v=(axis+2)%3;
    for(int step=1;step<64;++step) {
        const float limit=start+span*(step/64.f);
        while(cursor<count && height(sorted[cursor])<=limit) {
            int id=sorted[cursor++], owner=id;
            const auto &f=faces[id];
            auto &cap=caps[id];
            cap.parent=cap.node=id; cap.lo=cap.hi=f.center; cap.area=f.area;
            for(int k=0;k<3;++k) if(f.neighbors[k]>=0)
                cap.boundary+=(points[f.points[k]]-points[f.points[(k+1)%3]]).length();
            active.insert(id);
            for(int k=0;k<3;++k) {
                int j=f.neighbors[k];
                if(j<0 || caps[j].parent<0) continue;
                int other=root(j);
                caps[owner].boundary-=2*(points[f.points[k]]-points[f.points[(k+1)%3]]).length();
                if(owner==other) continue;
                if(caps[owner].size<caps[other].size) std::swap(owner,other);
                auto &a=caps[owner], &b=caps[other];
                branches.push_back({a.node,b.node,{}});
                a.node=int(branches.size())-1;
                a.size+=b.size; a.area+=b.area; a.boundary+=b.boundary;
                for(int d=0;d<3;++d) {
                    a.lo[d]=std::min(a.lo[d],b.lo[d]); a.hi[d]=std::max(a.hi[d],b.hi[d]);
                }
                b.parent=owner;
                active.erase(other);
            }
        }
        for(int id:active) {
            const auto &cap=caps[id];
            if(cap.size<24 || cap.size>count*.55 || cap.boundary<1e-7 || cap.area<=0) continue;
            auto dims=cap.hi-cap.lo;
            const double girth=1.57*(dims[u]+dims[v]);
            if(girth<=0 || std::min(dims[u],dims[v])<.08*std::max(dims[u],dims[v])) continue;
            // A plausible attachment is narrower than the body of the cap.
            // Discourage grazing caps and near-total cuts through a large body.
            double ratio=cap.boundary/girth;
            if(ratio>=.86 || dims[axis]<.2*std::min(dims[u],dims[v])) continue;
            float score=float((1-ratio)/(1+.6*cap.size/count));
            auto &best=branches[cap.node].cut;
            if(score>best.score) best={axis,sign,limit,score};
        }
    }
    for(int i=int(branches.size())-1;i>=count;--i) {
        const auto &branch=branches[i];
        for(int child:{branch.a,branch.b})
            if(branch.cut.score>branches[child].cut.score) branches[child].cut=branch.cut;
    }
    for(int i=0;i<count;++i)
        if(branches[i].cut.score>cuts[i].score) cuts[i]=branches[i].cut;
}

int MeshSelection::build(int begin,int end) {
    auto first=faces[order[begin]];
    Bounds box{points[first.points[0]],points[first.points[0]],begin,end};
    for(int i=begin;i<end;++i) for(int v:faces[order[i]].points) for(int axis=0;axis<3;++axis) {
        box.lo[axis]=std::min(box.lo[axis],points[v][axis]);
        box.hi[axis]=std::max(box.hi[axis],points[v][axis]);
    }
    int node=int(tree.size());
    tree.push_back(box);
    if(end-begin>12) {
        auto span=box.hi-box.lo;
        int axis=span.y()>span.x()?1:0;
        if(span.z()>span[axis]) axis=2;
        int mid=begin+(end-begin)/2;
        std::nth_element(order.begin()+begin,order.begin()+mid,order.begin()+end,
            [&](int a,int b){return faces[a].center[axis]<faces[b].center[axis];});
        tree[node].left=build(begin,mid);
        tree[node].right=build(mid,end);
    }
    return node;
}
void MeshSelection::intersect(int node,QVector3D origin,QVector3D dir,float &nearest,int &hit,const QBitArray &hiddenFaces) const {
    const auto &box=tree[node];
    float low=0,high=nearest;
    for(int a=0;a<3;++a) {
        if(std::abs(dir[a])<1e-12f) {
            if(origin[a]<box.lo[a] || origin[a]>box.hi[a]) return;
        } else {
            float t0=(box.lo[a]-origin[a])/dir[a],t1=(box.hi[a]-origin[a])/dir[a];
            if(t0>t1) std::swap(t0,t1);
            low=std::max(low,t0); high=std::min(high,t1);
            if(low>high) return;
        }
    }
    if(box.left>=0) {
        intersect(box.left,origin,dir,nearest,hit,hiddenFaces);
        intersect(box.right,origin,dir,nearest,hit,hiddenFaces);
        return;
    }
    for(int i=box.begin;i<box.end;++i) {
        if(!hiddenFaces.isEmpty() && hiddenFaces.testBit(order[i])) continue;
        auto idx=faces[order[i]].points;
        auto a=points[idx[0]], ab=points[idx[1]]-a, ac=points[idx[2]]-a;
        auto p=cross(dir,ac);
        float det=dot(ab,p);
        if(std::abs(det)<1e-18f) continue;
        auto offset=origin-a;
        float u=dot(offset,p)/det;
        if(u<0 || u>1) continue;
        auto q=cross(offset,ab);
        float v=dot(dir,q)/det;
        if(v<0 || u+v>1) continue;
        float t=dot(ac,q)/det;
        if(t>=0 && t<nearest) { nearest=t; hit=order[i]; }
    }
}
int MeshSelection::pick(QVector3D origin,QVector3D direction,const QBitArray &hiddenFaces) const {
    float nearest=std::numeric_limits<float>::infinity();
    int hit=-1;
    if(!tree.empty()) intersect(0,origin,direction,nearest,hit,hiddenFaces);
    return hit;
}

Region MeshSelection::surfaceRegion(int seed,const SelectionOptions &options) const {
    Region result;
    if(seed<0 || size_t(seed)>=faces.size()) return result;
    const auto cut=cuts[seed];
    using Entry=std::tuple<bool,float,int>;
    std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> queue;
    std::vector<float> distance(faces.size(),std::numeric_limits<float>::infinity());
    std::vector<bool> outside(faces.size(),true);
    int capSize=0;
    queue.emplace(false,0,seed); distance[seed]=0; outside[seed]=false;
    while(!queue.empty()) {
        auto [crossed,d,i]=queue.top(); queue.pop();
        if(d!=distance[i] || crossed!=outside[i]) continue;
        if(!crossed) ++capSize;
        result.faces.push_back(i);
        for(int j:faces[i].neighbors) {
            if(j<0) continue;
            float bend=1-std::clamp(dot(faces[i].normal,faces[j].normal),-1.f,1.f);
            float cost=(faces[j].center-faces[i].center).length()*(1+bend*options.edgeProtection/70.f);
            bool nextOutside=crossed || (cut.score>0 && cut.sign*faces[j].center[cut.axis]>cut.limit);
            if(nextOutside>outside[j] || (nextOutside==outside[j] && d+cost>=distance[j])) continue;
            outside[j]=nextOutside;
            distance[j]=d+cost;
            queue.emplace(nextOutside,d+cost,j);
        }
    }
    result.suggested=int(result.faces.size());
    // Prefer the complete island when it is already a distinct, smaller part.
    if(result.suggested<80 || (result.faces.size()*2<faces.size() && options.mode!=DetectionMode::Bottlenecks))
        return result;

    if(cut.score>0 && capSize<result.suggested) {
        result.suggested=capSize;
        return result;
    }

    // Estimate the length of the advancing geodesic front from the surface area
    // in each ring. A sustained dip between wider rings suggests a neck or wrist.
    constexpr int bins=48;
    std::array<double,bins> area{},width{};
    float radius=distance[result.faces.back()];
    if(radius<=0) return result;
    auto ring=[&](int i){return std::min(bins-1,int((distance[i]/radius)*bins));};
    for(int i:result.faces) area[ring(i)]+=faces[i].area;
    for(int i=1;i<bins-1;++i) width[i]=(area[i-1]+2*area[i]+area[i+1])/4;
    double peak=0,best=.42;
    for(int i=2;i<bins-6;++i) {
        peak=std::max(peak,width[i-1]);
        auto rebound=*std::max_element(width.begin()+i+1,width.begin()+std::min(bins-1,i+11));
        double shoulders=std::min(peak,rebound);
        if(shoulders<=0 || width[i]>width[i-1] || width[i]>width[i+1]) continue;
        double score=(1-width[i]/shoulders)/(1+.018*i);
        if(score<=best) continue;
        best=score;
        auto end=std::partition_point(result.faces.begin(),result.faces.end(),[&](int face){return ring(face)<=i;});
        result.suggested=int(end-result.faces.begin());
    }
    return result;
}
}
