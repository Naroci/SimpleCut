#pragma once
#include "core/model.h"
#include "appearance/settings.h"
#include <QByteArray>
#include <QMap>
#include <QSet>
#include <deque>
#include <memory>

namespace sc {
struct SelectionBookmark {
    int object=-1;
    bool whole=false;
    QByteArray region;
    bool operator==(const SelectionBookmark &) const = default;
};

// Each pose keeps an absolute per-object transform on the immutable mesh revision.
// Undo/redo restores the pose directly, including after non-uniform world scaling.
struct GeometryPose {
    std::shared_ptr<const Model> base;
    QMap<int,PartTransform> transforms;
    size_t bytes=0;
    explicit GeometryPose(std::shared_ptr<const Model> model={});
    std::shared_ptr<const Model> materialize() const;
    bool operator==(const GeometryPose &) const = default;
};

struct DocumentState {
    GeometryPose geometry;
    SelectionBookmark selection;
    Appearance appearance;
    QSet<QUuid> hiddenObjects;
    bool operator==(const DocumentState &) const = default;
};

class DocumentHistory {
public:
    static constexpr int maxSteps=4096;
    void reset(DocumentState initial);
    void push(DocumentState state);
    bool empty() const { return states.empty(); }
    int index() const { return cursor; }
    int last() const { return int(states.size())-1; }
    const DocumentState &at(int i) const { return states.at(i); }
    const DocumentState &current() const { return at(cursor); }
    void seek(int i) { Q_ASSERT(i>=0 && i<=last()); cursor=i; }
private:
    std::deque<DocumentState> states;
    int cursor=0;
};
}
