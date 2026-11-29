#include "document_history.h"
#include "model_edit.h"

namespace sc {
namespace {
template<class T> size_t bytesOf(const std::vector<T> &values) { return sizeof(T)*values.capacity(); }
}

GeometryPose::GeometryPose(std::shared_ptr<const Model> model) : base(std::move(model)) {
    if(!base) return;
    bytes=bytesOf(base->vertices)+bytesOf(base->triangles)+bytesOf(base->edges)+bytesOf(base->parts);
    for(const auto &part:base->parts)
        bytes+=bytesOf(part.positions)+bytesOf(part.colors)+bytesOf(part.normals)+bytesOf(part.corners)+bytesOf(part.faceSizes)
            +size_t(part.name.size())*sizeof(QChar);
}
std::shared_ptr<const Model> GeometryPose::materialize() const {
    if(transforms.isEmpty()) return base;
    return transformedModel(*base,transforms);
}

void DocumentHistory::reset(DocumentState initial) {
    states.clear();
    states.push_back(std::move(initial));
    cursor=0;
}
void DocumentHistory::push(DocumentState state) {
    if(states.empty()) { reset(std::move(state)); return; }
    if(state==current()) return;
    states.erase(states.begin()+cursor+1,states.end());
    states.push_back(std::move(state));
    // Count the shared mesh once per run. Keep at least the last undo even
    // for a single very large cut. The budget excludes the live renderer/BVH.
    constexpr size_t budget=512ULL*1024*1024;
    size_t bytes=0;
    const Model *previous=states.back().geometry.base.get();
    const char *previousRegion=nullptr;
    size_t keep=0;
    for(auto it=states.rbegin();it!=states.rend() && keep<=maxSteps;++it) {
        const auto &pose=it->geometry;
        if(pose.base.get()!=previous) bytes+=pose.bytes;
        previous=pose.base.get();
        if(it->selection.region.constData()!=previousRegion) bytes+=size_t(it->selection.region.size());
        previousRegion=it->selection.region.constData();
        bytes+=sizeof(DocumentState)+size_t(pose.transforms.size())*(sizeof(PartTransform)+48);
        if(bytes>budget && keep>=2) break;
        ++keep;
    }
    states.erase(states.begin(),states.end()-keep);
    cursor=last();
}
}
