#include "mesh_selection.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace sc {
namespace {
// Local push-relabel min-cut. Nodes on the source side remain in the part.
class CutGraph {
    struct Arc { int next,reverse; double capacity; };
    std::vector<std::vector<Arc>> graph;
public:
    explicit CutGraph(int size):graph(size) {}
    void edge(int a,int b,double ab,double ba=0) {
        int reverse=int(graph[b].size()),forward=int(graph[a].size());
        graph[a].push_back({b,reverse,ab}); graph[b].push_back({a,forward,ba});
    }
    std::vector<bool> solve(int source,int sink) {
        const int n=int(graph.size());
        constexpr double eps=1e-12;
        std::vector<int> height(n),current(n);
        std::vector<double> excess(n);
        std::queue<int> active;
        auto push=[&](int u,Arc &e,double flow){
            if(excess[e.next]<=eps && e.next!=source && e.next!=sink) active.push(e.next);
            e.capacity-=flow; graph[e.next][e.reverse].capacity+=flow;
            excess[u]-=flow; excess[e.next]+=flow;
        };
        height[source]=n;
        for(auto &e:graph[source]) if(e.capacity>eps) push(source,e,e.capacity);
        // Initialize heights from the residual graph. Without global relabeling,
        // excess can spend millions of local relabels circulating inside a plate.
        auto relabel=[&] {
            std::fill(height.begin(),height.end(),2*n);
            std::fill(current.begin(),current.end(),0);
            height[source]=n; height[sink]=0;
            for(int root:{sink,source}) {
                std::queue<int> wave; wave.push(root);
                while(!wave.empty()) {
                    int u=wave.front(); wave.pop();
                    for(const auto &e:graph[u]) {
                        if(height[e.next]!=2*n || graph[e.next][e.reverse].capacity<=eps) continue;
                        height[e.next]=height[u]+1; wave.push(e.next);
                    }
                }
            }
        };
        relabel();
        size_t work=0, interval=0;
        for(const auto &edges:graph) interval+=edges.size();
        while(!active.empty()) {
            if(work>interval) {relabel(); work=0;}
            int u=active.front(); active.pop();
            while(excess[u]>eps) {
                if(current[u]==int(graph[u].size())) {
                    work+=graph[u].size();
                    int lowest=2*n;
                    for(auto &e:graph[u]) if(e.capacity>eps) lowest=std::min(lowest,height[e.next]);
                    if(lowest==2*n) break;
                    height[u]=lowest+1; current[u]=0; continue;
                }
                auto &e=graph[u][current[u]];
                if(e.capacity>eps && height[u]==height[e.next]+1) push(u,e,std::min(excess[u],e.capacity));
                else ++current[u];
            }
        }
        std::vector<bool> keep(n);
        active.push(source); keep[source]=true;
        while(!active.empty()) {
            int i=active.front(); active.pop();
            for(auto &e:graph[i]) if(e.capacity>eps && !keep[e.next]) {keep[e.next]=true; active.push(e.next);}
        }
        return keep;
    }
};
}
std::vector<int> MeshSelection::snapToCreases(const std::vector<int> &members,const std::vector<int> &anchors,float width) const {
    if(members.empty() || width<=0) return members;
    // Only a narrow, uncertain band can change; all earlier scroll stages
    // and the seed stay anchored. Minimize the full 3D rim, including rear edges.
    std::vector<int> state(faces.size(),-1);
    for(int i:members) state[i]=-2;
    for(int i:anchors) state[i]=-3;
    using Item=std::pair<float,int>;
    std::priority_queue<Item,std::vector<Item>,std::greater<Item>> queue;
    for(int i:members) if(state[i]==-2 && std::ranges::any_of(faces[i].neighbors,[&](int j){return j>=0 && state[j]==-1;}))
        queue.emplace(0,i);
    std::vector<int> band;
    while(!queue.empty()) {
        auto [d,i]=queue.top();queue.pop();
        if(state[i]!=-2) continue;
        state[i]=int(band.size());band.push_back(i);
        for(int j:faces[i].neighbors) if(j>=0 && state[j]==-2) {
            float next=d+(faces[i].center-faces[j].center).length();
            if(next<width) queue.emplace(next,j);
        }
    }
    int source=int(band.size()),sink=source+1;
    CutGraph graph(sink+1);
    for(int i:band) {
        const auto &f=faces[i];int a=state[i];
        graph.edge(source,a,.7*f.area/width);
        for(int k=0;k<3;++k) {
            int j=f.neighbors[k];
            if(j<0 || (state[j]>=0 && j<i)) continue;
            const auto &g=faces[j];
            double bend=1-std::clamp(QVector3D::dotProduct(f.normal,g.normal),-1.f,1.f);
            bool valley=QVector3D::dotProduct(g.center-f.center,f.normal-g.normal)>0;
            double cost=(points[f.points[k]]-points[f.points[(k+1)%3]]).length()/(1+bend*(valley?60:3));
            if(state[j]==-1) graph.edge(a,sink,cost);
            else if(state[j]<0) graph.edge(source,a,cost);
            else graph.edge(a,state[j],cost,cost);
        }
    }
    auto keep=graph.solve(source,sink);
    std::vector<int> result;
    for(int i:members) if(state[i]<0 || keep[state[i]]) result.push_back(i);
    return result;
}

// A deterministic sweep cut on the dual graph. Crossing an inward fold costs
// more geodesic distance, while putting the segment boundary there costs less.
Region MeshSelection::seamRegion(int seed,const SelectionOptions &options) const {
    Region out;
    const auto &members=islands[islandOf[seed]].members;
    using Entry=std::pair<float,int>;
    std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> queue;
    std::vector<float> distance(faces.size(),std::numeric_limits<float>::infinity());
    std::vector<bool> inside(faces.size());
    double total=0;
    for(int i:members) total+=faces[i].area;
    double area=0,perimeter=0,best=std::numeric_limits<double>::infinity();
    queue.emplace(0,seed); distance[seed]=0;
    while(!queue.empty()) {
        auto [d,i]=queue.top(); queue.pop();
        if(inside[i]) continue;
        inside[i]=true; out.faces.push_back(i);
        const auto &f=faces[i]; area+=f.area;
        for(int k=0;k<3;++k) {
            const int j=f.neighbors[k];
            if(j<0) continue;
            auto delta=faces[j].center-f.center;
            const float turn=1-std::clamp(QVector3D::dotProduct(f.normal,faces[j].normal),-1.f,1.f);
            bool inward=QVector3D::dotProduct(delta,f.normal-faces[j].normal)>0;
            float penalty=1+(.5f+options.edgeProtection*.14f)*turn*(inward?4.f:.25f);
            float length=(points[f.points[k]]-points[f.points[(k+1)%3]]).length();
            perimeter+=(inside[j]?-1:1)*length/penalty;
            float next=d+delta.length()*penalty;
            if(next<distance[j]) { distance[j]=next; queue.emplace(next,j); }
        }
        if(out.faces.size()<6 || area<total*.002 || area>total*.65) continue;
        double score=perimeter/std::sqrt(area*(1-area/total));
        if(score<best) { best=score; out.suggested=int(out.faces.size()); }
    }
    if(!out.suggested) out.suggested=int(out.faces.size());
    return out;
}

SelectionOutline MeshSelection::outline(std::span<const int> selected,std::span<const QVector4D> views) const {
    // Cache the facing of each selected triangle once for up to four panes.
    // Retain tangent faces conservatively; the shader still does its exact
    // edge test in each pane. Physical cut boundaries are never culled.
    Q_ASSERT(views.size()<=4);
    constexpr unsigned absent=0x100;
    std::vector<uint16_t> facing(faces.size(),absent);
    for(int i:selected) {
        unsigned mask=0;
        for(size_t pane=0;pane<views.size();++pane) {
            const auto &v=views[pane];
            auto ray=v.toVector3D()-faces[i].center*v.w();
            float sign=QVector3D::dotProduct(faces[i].normal,ray);
            const float epsilon=1e-6f*(1+ray.lengthSquared());
            if(sign>=-epsilon) mask|=1u<<pane;
            if(sign<=epsilon) mask|=1u<<(pane+4);
        }
        facing[i]=uint16_t(mask);
    }
    SelectionOutline outline;
    for(int i:selected) {
        const auto &f=faces[i];
        for(int k=0;k<3;++k) {
            int other=f.neighbors[k];
            if(other>=0 && facing[other]!=absent) continue;
            outline.edges.push_back({points[f.points[k]],points[f.points[(k+1)%3]],{},{}});
        }
    }
    outline.boundaryCount=int(outline.edges.size());
    // Candidate exterior edges. Each pane resolves facing and clips to the
    // outside of the projected selection using its stencil mask.
    for(int i:selected) {
        const auto &f=faces[i];
        for(int k=0;k<3;++k) {
            int other=f.neighbors[k];
            if(other<i || facing[other]==absent || f.normal==faces[other].normal) continue;
            if(!views.empty() && !(facing[i]&(facing[other]>>4)) && !(facing[other]&(facing[i]>>4))) continue;
            outline.edges.push_back({points[f.points[k]],points[f.points[(k+1)%3]],f.normal,faces[other].normal});
        }
    }
    return outline;
}

// Restrict subtraction to visible selection membership in 3D. When the wheel
// has added a fringe, its interface with the original proposal is a hard
// barrier. Inside the original part, remove a local fold-bounded surface patch.
Region MeshSelection::removalRegion(const std::vector<int> &selected,int hit,int origin,
                                              const Region &base) const {
    if(hit<0 || origin<0 || size_t(hit)>=faces.size() || size_t(origin)>=faces.size()) return {};
    std::vector<bool> allowed(faces.size());
    float area=0;
    for(int i:selected) {allowed[i]=true; area+=faces[i].area;}
    if(!allowed[hit]) return {};
    auto end=base.faces.begin()+base.suggested;
    bool fringe=std::find(base.faces.begin(),end,hit)==end;
    std::vector<bool> protectedFace(faces.size());
    if(fringe) for(auto it=base.faces.begin();it!=end;++it) protectedFace[*it]=true;
    if(hit!=origin) protectedFace[origin]=true;
    const bool separate=islandOf[origin]!=islandOf[hit];
    const float radius=std::sqrt(area)*(fringe?.70f:.23f);
    Region result;
    // Exhaust the fringe before entering the original part. Explicit wheel
    // growth can cross this interface; the initial red suggestion stops here.
    using Cost=std::pair<bool,float>;
    using Entry=std::pair<Cost,int>;
    std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> queue;
    std::vector<Cost> distance(faces.size(),{true,std::numeric_limits<float>::infinity()});
    distance[hit]={false,0}; queue.emplace(distance[hit],hit);
    while(!queue.empty()) {
        auto [cost,i]=queue.top(); queue.pop();
        if(cost!=distance[i]) continue;
        auto [crossed,d]=cost;
        result.faces.push_back(i);
        if(!crossed && (separate || d<=radius)) ++result.suggested;
        const auto &a=faces[i];
        for(int j:a.neighbors) {
            if(j<0 || !allowed[j]) continue;
            const auto &b=faces[j];
            auto delta=b.center-a.center;
            float bend=1-std::clamp(QVector3D::dotProduct(a.normal,b.normal),-1.f,1.f);
            bool inward=QVector3D::dotProduct(delta,a.normal-b.normal)>0;
            Cost next{crossed || protectedFace[j],d+delta.length()*(1+bend*(inward?12.f:3.f))};
            if(next>=distance[j]) continue;
            distance[j]=next; queue.emplace(next,j);
        }
    }
    result.buildStops();
    return result;
}

// Check the proposal in model space, independently of the active camera.
// Each projection stores the front AND rear depth limit. Only repair an
// isolated missing triangle if its entire topological rim is selected and
// its center is consistent with all six directional bounds. Never bridge a
// real opening or transfer the repair to a neighboring island.
std::vector<int> MeshSelection::checkedFaces(const Region &region,int count) const {
    count=std::clamp(count,0,int(region.faces.size()));
    std::vector<int> selected(region.faces.begin(),region.faces.begin()+count);
    if(!count || selected.size()==faces.size()) return selected;
    std::vector<bool> in(faces.size());
    QVector3D lo=faces[selected.front()].center,hi=lo;
    for(int i:selected) {
        in[i]=true;
        for(int v:faces[i].points) for(int a=0;a<3;++a) {
            lo[a]=std::min(lo[a],points[v][a]);
            hi[a]=std::max(hi[a],points[v][a]);
        }
    }
    constexpr int side=20;
    struct Interval { float near=std::numeric_limits<float>::infinity(),far=-std::numeric_limits<float>::infinity(); };
    std::array<std::array<Interval,side*side>,3> depth{};
    auto cell=[&](float x,int a){
        return std::clamp(int((x-lo[a])/std::max(1e-12f,hi[a]-lo[a])*(side-1)),0,side-1);
    };
    for(int i:selected) {
        const auto &f=faces[i];
        for(int axis=0;axis<3;++axis) {
            int u=(axis+1)%3,v=(axis+2)%3;
            auto a=points[f.points[0]],b=points[f.points[1]],c=points[f.points[2]];
            auto min=[&](int k){return std::min({a[k],b[k],c[k]});};
            auto max=[&](int k){return std::max({a[k],b[k],c[k]});};
            int x0=cell(min(u),u),x1=cell(max(u),u),y0=cell(min(v),v),y1=cell(max(v),v);
            float front=min(axis),back=max(axis);
            for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) {
                auto &bin=depth[axis][y*side+x];
                bin.near=std::min(bin.near,front); bin.far=std::max(bin.far,back);
            }
        }
    }
    std::vector<int> repairs;
    for(int i:selected) for(int j:faces[i].neighbors) {
        if(j<0 || in[j]) continue;
        const auto &f=faces[j];
        if(!std::ranges::all_of(f.neighbors,[&](int n){return n>=0 && in[n];}) ||
           i!=*std::min_element(f.neighbors.begin(),f.neighbors.end())) continue;
        bool supported=true;
        for(int a=0;a<3;++a) {
            int u=(a+1)%3,v=(a+2)%3;
            const auto &bin=depth[a][cell(f.center[v],v)*side+cell(f.center[u],u)];
            supported &= f.center[a]>=bin.near-1e-6f && f.center[a]<=bin.far+1e-6f;
        }
        if(supported) repairs.push_back(j);
    }
    selected.insert(selected.end(),repairs.begin(),repairs.end());
    return selected;
}
}
