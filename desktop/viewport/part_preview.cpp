#include "viewport.h"
#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <algorithm>

namespace sc {
namespace {
struct Proposal {
    Region region;
    std::vector<int> faces;
    int count=0;
};
}

void Viewport::queuePartInput(QPointF pos,int face,SelectionChange mode,float scroll,bool click) {
    if(!topology) return;
    clearAfterPartInput=false;
    PartInput input{pos,face,mode,scroll,click};
    // A click or wheel step belongs to the face hit at event time. Only
    // speculative pointer moves may be replaced while the worker is busy.
    if(!partInputs.empty() && partInputs.back().hoverOnly()) partInputs.pop_back();
    if(!partInputs.empty() && scroll!=0 && partInputs.back().scroll*scroll>0 &&
       partInputs.back().face==face && partInputs.back().mode==mode) {
        partInputs.back().scroll+=scroll;
        partInputs.back().pos=pos;
    } else partInputs.push_back(input);
    processPartInputs();
}

void Viewport::processPartInputs() {
    while(!computingPart && !partInputs.empty()) {
        auto input=partInputs.front(); partInputs.pop_front();
        preparePart(input);
    }
    if(!computingPart && clearAfterPartInput) clearHover();
}

void Viewport::confirmPart(SelectionChange mode) {
    if(mode!=SelectionChange::None) {applyChange(); return;}
    activateObject(partAtFace(hovered),false);
    rememberPreview(); committed=!edit.faces.empty();
    selectionDirty=true; update(); emit selectionCommitted();
}

void Viewport::preparePart(const PartInput &input) {
    auto mode=input.mode;
    if(!committed && mode!=SelectionChange::None && !input.hoverOnly()) return;
    if(!committed) mode=SelectionChange::None;
    if(mode!=changeMode) {
        clearChange(); changeMode=mode; overlay->update();
    }
    const bool modifying=mode!=SelectionChange::None;
    if(!modifying && (lineSelection || (committed && input.hoverOnly()))) return;
    int face=input.face;
    int &seed=modifying ? changeHit : hovered;
    int &count=modifying ? changeCount : previewCount;
    auto &proposal=modifying ? changeRegion : preview;
    auto &mask=modifying ? changeFaces : checkedPreview;
    float &remainder=modifying ? changeScroll : scrollRemainder;
    const bool selected=std::binary_search(edit.faces.begin(),edit.faces.end(),face);
    if(!modifying) {
        if(!input.hoverOnly()) objectFocused=false;
        if((committed || !edit.excluded.empty()) && (selected || edit.excluded.contains(face))) {
            if(seed!=edit.seed) restorePreview();
            face=edit.seed; showingEdit=true;
        } else {
            showingEdit=false; committed=false;
        }
    }
    const auto anchor=modifying ? changeWheelAnchor : (wheelAdjusted ? std::optional(wheelAnchor) : std::nullopt);
    if(anchor && face>=0 && face!=seed && (input.pos-*anchor).manhattanLength()<5 &&
       std::find(mask.begin(),mask.end(),face)!=mask.end()) face=seed;

    const bool reuse=seed==face;
    if(!reuse) {
        remainder=0;
        if(modifying) changeWheelAnchor.reset(); else wheelAdjusted=false;
    }
    remainder+=input.scroll;
    const int ticks=int(remainder);
    remainder-=ticks;
    if(reuse && !ticks) {
        if(input.click) confirmPart(mode);
        return;
    }
    const bool valid=face>=0 && (!modifying || (mode==SelectionChange::Remove)==selected);
    if(!valid) {
        seed=face; proposal={}; mask.clear(); count=0;
        if(modifying) changeDirty=true; else selectionDirty=true;
        update();
        if(input.click) confirmPart(mode);
        return;
    }

    // Snapshot only data needed by this operation. Workers never read mutable
    // document or viewport state, even when a different file is opened.
    Region start=reuse ? proposal : Region{};
    int startCount=reuse ? count : 0;
    EditableSelection edits;
    if(modifying) {
        edits.faces=edit.faces;
        if(!reuse && mode==SelectionChange::Remove) {edits.seed=edit.seed; edits.region=edit.region;}
        if(!reuse && mode==SelectionChange::Add && edit.excluded.contains(face)) edits.excluded=edit.excluded;
    } else if(face==edit.seed && ticks) {edits.excluded=edit.excluded; edits.added=edit.added;}

    auto compute=[hidden=hiddenFaces,index=topology,options=selectionOptions,mode,face,reuse,ticks,startCount,
                  region=std::move(start),edits=std::move(edits)]() mutable {
        if(!reuse) {
            if(mode==SelectionChange::Remove) region=index->removalRegion(edits.faces,face,edits.seed,edits.region);
            else region=index->region(face,options);
            if(mode==SelectionChange::Add && !edits.excluded.empty()) {
                std::vector<int> excluded(edits.excluded.begin(),edits.excluded.end());
                auto patch=index->removalRegion(excluded,face,face,{}).faces;
                std::unordered_set<int> patchIds(patch.begin(),patch.end());
                region.suggested=int(patch.size());
                for(int id:region.faces) if(!patchIds.contains(id)) patch.push_back(id);
                region.faces=std::move(patch); region.buildStops();
            }
            startCount=region.suggested;
        }
        for(int step=0;step<std::abs(ticks);++step) {
            if(ticks>0 && mode!=SelectionChange::Remove && startCount==int(region.faces.size()))
                index->extend(region,face,options);
            int next=region.step(startCount,ticks);
            if(next==startCount) break;
            startCount=next;
        }
        std::vector<int> faces;
        if(mode==SelectionChange::Remove) faces.assign(region.faces.begin(),region.faces.begin()+startCount);
        else {
            faces=index->checkedFaces(region,startCount);
            if(mode==SelectionChange::Add)
                std::erase_if(faces,[&](int id){return std::binary_search(edits.faces.begin(),edits.faces.end(),id);});
            else {
                if(!edits.excluded.empty()) std::erase_if(faces,[&](int id){return edits.excluded.contains(id);});
                if(!edits.added.empty()) {
                    faces.insert(faces.end(),edits.added.begin(),edits.added.end());
                    std::sort(faces.begin(),faces.end()); faces.erase(std::unique(faces.begin(),faces.end()),faces.end());
                }
            }
        }
        if(!hidden.isEmpty()) std::erase_if(faces,[&](int id){return hidden.testBit(id);});
        return Proposal{std::move(region),std::move(faces),startCount};
    };
    auto install=[this,input,mode,face,ticks](Proposal result) {
        if(mode==SelectionChange::None) {
            hovered=face; preview=std::move(result.region); previewCount=result.count;
            checkedPreview=std::move(result.faces);
            if(ticks) {committed=false; wheelAdjusted=true; wheelAnchor=input.pos; rememberPreview();}
            selectionDirty=true;
        } else {
            changeHit=face; changeRegion=std::move(result.region); changeCount=result.count;
            changeFaces=std::move(result.faces); if(ticks) changeWheelAnchor=input.pos;
            changeDirty=true;
        }
        update();
        if(input.click) confirmPart(mode);
    };
    // Small documents can complete the gesture in the same event. On dense
    // meshes keep at most one computation running, regardless of pointer rate.
    if(model->triangles.size()/3<100000) {install(compute()); return;}
    computingPart=true; runningClick=input.click;
    auto *watcher=new QFutureWatcher<Proposal>(this);
    connect(watcher,&QFutureWatcher<Proposal>::finished,this,[this,watcher,input,install,revision=partRevision]{
        const bool superseded=input.hoverOnly() && !partInputs.empty() &&
                (partInputs.front().face!=input.face || partInputs.front().mode!=input.mode);
        if(revision==partRevision && !superseded) install(watcher->future().takeResult());
        watcher->deleteLater(); computingPart=false; runningClick=false; processPartInputs();
    });
    watcher->setFuture(QtConcurrent::run(std::move(compute)));
}
}
