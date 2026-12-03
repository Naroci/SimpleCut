#include "viewport.h"
#include <QDataStream>
#include "move_gizmo.h"
#include <functional>
#include <numeric>
#include <rhi/qrhi.h>
#include <QFile>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>

namespace sc {
namespace {
#ifdef Q_OS_MACOS
constexpr auto physicalCtrl=Qt::MetaModifier;
constexpr auto physicalCtrlKey=Qt::Key_Meta;
#else
constexpr auto physicalCtrl=Qt::ControlModifier;
constexpr auto physicalCtrlKey=Qt::Key_Control;
#endif

bool transformsObject(EditTool tool) {
    return tool==EditTool::Move || tool==EditTool::Rotate || tool==EditTool::Scale;
}
HandleShape shapeOf(EditTool tool) {
    if(tool==EditTool::Rotate) return HandleShape::Ring;
    if(tool==EditTool::Scale) return HandleShape::Block;
    return HandleShape::Arrow;
}

SelectionChange changeFor(Qt::KeyboardModifiers modifiers) {
    if(modifiers==Qt::ShiftModifier) return SelectionChange::Add;
    if(modifiers==(physicalCtrl|Qt::ShiftModifier)) return SelectionChange::Remove;
    return SelectionChange::None;
}

class Labels : public QWidget {
public:
    Labels(QWidget *parent,const bool &quad,const EditTool &tool,const SelectionChange &mode,
           std::function<void(QPainter&)> gizmos) : QWidget(parent),quad(quad),tool(tool),mode(mode),gizmos(std::move(gizmos)) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setFocusPolicy(Qt::NoFocus);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        if (!quad && tool==EditTool::None) return;
        QPainter p(this);
        const int x = width()/2, y = height()/2;
        if (quad) {
            p.setPen(QColor("#707075"));
            p.drawLine(x,0,x,height());
            p.drawLine(0,y,width(),y);
            QFont f = font(); f.setPixelSize(18); p.setFont(f);
            p.setPen(QColor("#f1f1f1"));
            for (const auto &[pos,label] : std::array<std::pair<QPoint,QString>,4>{
                     {{QPoint(16,27),"Top"},{QPoint(x+16,27),"Perspective"},
                      {QPoint(16,y+27),"Front"},{QPoint(x+16,y+27),"Right"}}})
                p.drawText(pos,label);
        }
        gizmos(p);
        if (tool!=EditTool::None) {
            QFont f=font(); f.setBold(true); f.setPixelSize(15); p.setFont(f);
            const QString text=tool==EditTool::Select?"Active: Select":tool==EditTool::Move?"Active: Move":
                tool==EditTool::Rotate?"Active: Rotate":tool==EditTool::Scale?"Active: Scale":
                tool==EditTool::Delete?"Active: Delete":"Active: Cut";
            const int w=p.fontMetrics().horizontalAdvance(text)+20;
            p.setRenderHint(QPainter::Antialiasing);
            for(int i=0;i<(quad?4:1);++i) {
                int right=quad && i%2==0 ? x : width();
                p.setFont(f);
                QRect box(right-w-10,(i>=2?y:0)+10,w,28);
                p.setBrush(QColor("#172333")); p.setPen(QPen(QColor("#168cff"),2));
                p.drawRoundedRect(box,5,5);
                p.setPen(Qt::white); p.drawText(box,Qt::AlignCenter,text);
                if(tool==EditTool::Select && mode!=SelectionChange::None) {
                    auto small=f; small.setBold(false); small.setPixelSize(11); p.setFont(small);
                    bool add=mode==SelectionChange::Add;
                    p.setPen(QColor(add?"#91a895":"#ba9798"));
                    p.drawText(box.translated(0,box.height()+3),Qt::AlignRight|Qt::AlignTop,
                               add?"+ Add":"− Remove");
                }
            }
        }
    }
private:
    const bool &quad;
    const EditTool &tool;
    const SelectionChange &mode;
    std::function<void(QPainter&)> gizmos;
};
struct Uniform {
    float mvp[16], view[16];
    QVector4D eye, rightSpan, upSpan, forwardOrtho, grid, appearance, fallback, normalization;
};
static_assert(sizeof(Uniform) == 256);
QShader shader(const QString &name) {
    QFile file(":/shaders/"+name+".qsb");
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QShader::fromSerialized(file.readAll());
}
}

struct Viewport::Gpu {
    QRhi *device = nullptr;
    int stride = 0;
    std::unique_ptr<QRhiBuffer> vertices, indices, edges, background, uniforms;
    struct Highlight {
        std::unique_ptr<QRhiBuffer> indices, outlineEdges;
        int indexCount=0, outlineCount=0, boundaryCount=0;
        bool fullModel=false;
        std::vector<QVector4D> views;
    } selection, change, hover;
    std::unique_ptr<QRhiShaderResourceBindings> bindings;
    std::unique_ptr<QRhiGraphicsPipeline> surface, grid, wire, depthOnly, hiddenOutline, visibleOutline, stencilMask, hiddenRim, visibleRim;
};

Viewport::Viewport(QWidget *parent) : QRhiWidget(parent) {
    dashClock.start();
    dashFrame.setSingleShot(true);
    dashFrame.setInterval(32);
    connect(&dashFrame,&QTimer::timeout,this,[this]{ update(); });
    setFocusPolicy(Qt::StrongFocus);
    setSampleCount(4);
    setMouseTracking(true);
    cameras[0].yaw=0; cameras[0].pitch=90;
    cameras[2].yaw=0; cameras[2].pitch=0;
    cameras[3].yaw=90; cameras[3].pitch=0;
    for (int i : {0,2,3}) cameras[i].orthographic=true;
    overlay = new Labels(this,quad,tool,changeMode,[this](QPainter &p){paintGizmos(p);});
    connect(this,&QRhiWidget::renderFailed,this,[this]{emit graphicsError("Could not initialize the graphics device.");});
}
Viewport::~Viewport() { releaseResources(); }
void Viewport::releaseResources() { gpu.reset(); upload = selectionDirty = changeDirty = hoverDirty = true; }
void Viewport::setModel(std::shared_ptr<const Model> next,std::shared_ptr<const MeshSelection> index,bool preserveView) {
    transition.stop();
    clearPlane();
    const auto oldCenter=center; const float oldScale=scale;
    setObjectPicking(false);
    hiddenObjects.clear(); hiddenFaces.clear(); visibleRanges.clear();
    model = std::move(next); topology=std::move(index);
    committed=false; wholeObjectSelection=false; edit={}; clearHover(); selectionDirty=true;
    if(!model->vertices.empty()) {
        center = model->minimum*0.5f + model->maximum*0.5f;
        auto half = model->maximum*0.5f - model->minimum*0.5f;
        scale = 1.0f / std::max({half.x(),half.y(),half.z(),1e-15f});
        halfExtent = half*scale;
        if(preserveView) for(auto &camera:cameras) {
            camera.target=((camera.target/oldScale)+(oldCenter-center))*scale;
            camera.distance*=scale/oldScale; camera.fittedDistance*=scale/oldScale;
        } else frameAll();
    }
    moveAxis=-1; moveDelta={}; previewTransform={}; moveDirty=false; drag=Drag::None;
    hoverObject(-1); activateObject(-1,false);
    upload = true;
    update();
}
QRect Viewport::paneRect(int i,QSize s) const {
    if (!quad) return QRect(QPoint(),s);
    int x = s.width()/2, y = s.height()/2;
    return {i%2 ? x : 0,i/2 ? y : 0,i%2 ? s.width()-x : x,i/2 ? s.height()-y : y};
}
int Viewport::paneAt(QPointF pos) const {
    if (!quad) return 1;
    return (pos.x() >= width()/2) + 2*(pos.y() >= height()/2);
}
void Viewport::frame(int i) {
    auto rect=paneRect(i,size());
    if (model) cameras[i].frame(*model,center,scale,float(std::max(1,rect.width()))/std::max(1,rect.height()));
}
void Viewport::frameAll() { for(int i=0;i<4;++i) frame(i); }
void Viewport::setQuad(bool enabled) {
    if (quad==enabled) return;
    setObjectPicking(false);
    cancelTransform();
    transition.stop();
    if (enabled) {
        for (int i : {0,2,3}) {
            cameras[i].target=cameras[1].target;
            cameras[i].distance=cameras[1].distance;
        }
    }
    clearHover(); quad=enabled;
    active=1;
    drag=Drag::None;
    overlay->update();
    update();
    emit quadChanged(enabled);
}
void Viewport::resizeEvent(QResizeEvent *e) {
    QRhiWidget::resizeEvent(e);
    clearHover(); overlay->setGeometry(rect());
}
void Viewport::initialize(QRhiCommandBuffer *cb) {
    if (gpu && gpu->device == rhi()) return;
    releaseResources();
    auto g = std::make_unique<Gpu>();
    auto *r = rhi();
    g->device=r;
    g->stride=r->ubufAligned(sizeof(Uniform));
    g->uniforms.reset(r->newBuffer(QRhiBuffer::Dynamic,QRhiBuffer::UniformBuffer,40*g->stride));
    g->background.reset(r->newBuffer(QRhiBuffer::Immutable,QRhiBuffer::VertexBuffer,6*sizeof(float)));
    g->bindings.reset(r->newShaderResourceBindings());
    g->bindings->setBindings({QRhiShaderResourceBinding::uniformBufferWithDynamicOffset(0,
        QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage,g->uniforms.get(),sizeof(Uniform))});
    if (!g->uniforms->create() || !g->background->create() || !g->bindings->create()) {
        emit graphicsError("Could not allocate graphics memory."); return;
    }
    enum class Pass { Surface, Grid, Wire, Depth, Mask, HiddenCut, VisibleCut, HiddenRim, VisibleRim };
    auto pipeline = [&](Pass pass) {
        const bool outline=pass==Pass::HiddenCut || pass==Pass::VisibleCut || pass==Pass::HiddenRim || pass==Pass::VisibleRim;
        const bool rim=pass==Pass::HiddenRim || pass==Pass::VisibleRim;
        const bool mask=pass==Pass::Mask, lines=pass==Pass::Wire;
        const bool hidden=pass==Pass::HiddenCut || pass==Pass::HiddenRim;
        const bool mesh=!outline && pass!=Pass::Grid;
        QString name=mesh ? "surface" : (outline ? "outline" : "grid");
        auto p=std::unique_ptr<QRhiGraphicsPipeline>(r->newGraphicsPipeline());
        p->setShaderStages({{QRhiShaderStage::Vertex,shader(name+".vert")},
                            {QRhiShaderStage::Fragment,shader(name+".frag")}});
        QRhiVertexInputLayout layout;
        if (mesh) {
            layout.setBindings({{sizeof(Vertex)}});
            layout.setAttributes({{0,0,QRhiVertexInputAttribute::Float3,offsetof(Vertex,position)},
                                  {0,1,QRhiVertexInputAttribute::Float3,offsetof(Vertex,normal)},
                                  {0,2,QRhiVertexInputAttribute::Float4,offsetof(Vertex,material)}});
        } else if(outline) {
            layout.setBindings({{sizeof(OutlineEdge),QRhiVertexInputBinding::PerInstance}});
            layout.setAttributes({{0,0,QRhiVertexInputAttribute::Float3,offsetof(OutlineEdge,start)},
                                  {0,1,QRhiVertexInputAttribute::Float3,offsetof(OutlineEdge,end)},
                                  {0,2,QRhiVertexInputAttribute::Float3,offsetof(OutlineEdge,normalA)},
                                  {0,3,QRhiVertexInputAttribute::Float3,offsetof(OutlineEdge,normalB)}});
        } else {
            layout.setBindings({{2*sizeof(float)}});
            layout.setAttributes({{0,0,QRhiVertexInputAttribute::Float2,0}});
        }
        p->setVertexInputLayout(layout);
        if (lines) p->setTopology(QRhiGraphicsPipeline::Lines);
        if (mesh && !lines) {
            QRhiGraphicsPipeline::TargetBlend blend;
            blend.enable=pass==Pass::Surface;
            if(mask || pass==Pass::Depth) blend.colorWrite={};
            blend.srcColor=QRhiGraphicsPipeline::SrcAlpha;
            blend.dstColor=QRhiGraphicsPipeline::OneMinusSrcAlpha;
            p->setTargetBlends({blend});
        }
        p->setDepthTest((mesh || outline) && !mask);
        p->setDepthWrite(mesh && !mask);
        p->setDepthOp(hidden ? QRhiGraphicsPipeline::Greater : QRhiGraphicsPipeline::LessOrEqual);
        auto flags=QRhiGraphicsPipeline::Flags(QRhiGraphicsPipeline::UsesScissor);
        if(mask || rim) {
            flags|=QRhiGraphicsPipeline::UsesStencilRef;
            QRhiGraphicsPipeline::StencilOpState state;
            if(mask) state.passOp=QRhiGraphicsPipeline::Replace;
            if(rim) state.compareOp=QRhiGraphicsPipeline::NotEqual;
            p->setStencilTest(true);
            p->setStencilFront(state); p->setStencilBack(state);
        }
        p->setFlags(flags);
        p->setSampleCount(renderTarget()->sampleCount());
        p->setShaderResourceBindings(g->bindings.get());
        p->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
        if (!p->create()) p.reset();
        return p;
    };
    g->surface=pipeline(Pass::Surface);
    g->grid=pipeline(Pass::Grid);
    g->wire=pipeline(Pass::Wire);
    g->depthOnly=pipeline(Pass::Depth);
    g->stencilMask=pipeline(Pass::Mask);
    g->hiddenOutline=pipeline(Pass::HiddenCut);
    g->visibleOutline=pipeline(Pass::VisibleCut);
    g->hiddenRim=pipeline(Pass::HiddenRim);
    g->visibleRim=pipeline(Pass::VisibleRim);
    if (!g->surface || !g->grid || !g->wire || !g->depthOnly || !g->stencilMask ||
        !g->hiddenOutline || !g->visibleOutline || !g->hiddenRim || !g->visibleRim) {
        emit graphicsError("Could not load the viewport shaders."); return;
    }
    const float triangle[]{-1,-1,3,-1,-1,3};
    auto *batch=r->nextResourceUpdateBatch();
    batch->uploadStaticBuffer(g->background.get(),triangle);
    cb->resourceUpdate(batch);
    gpu=std::move(g);
}
void Viewport::render(QRhiCommandBuffer *cb) {
    if (!gpu) return;
    auto *batch=rhi()->nextResourceUpdateBatch();
    if(upload && model && model->vertices.empty()) {
        gpu->vertices.reset();
        gpu->indices.reset();
        gpu->edges.reset();
        upload=false;
    }
    if (upload && model) {
        const size_t vb=model->vertices.size()*sizeof(Vertex), ib=model->triangles.size()*sizeof(uint32_t);
        const size_t eb=model->edges.size()*sizeof(uint32_t);
        if (vb>INT_MAX || ib>INT_MAX || eb>INT_MAX) {
            gpu->vertices.reset(); gpu->indices.reset(); gpu->edges.reset();
            upload=false; batch->release();
            emit graphicsError("The model exceeds the viewport buffer limit."); return;
        }
        gpu->vertices.reset(rhi()->newBuffer(QRhiBuffer::Static,QRhiBuffer::VertexBuffer,int(vb)));
        gpu->indices.reset(rhi()->newBuffer(QRhiBuffer::Immutable,QRhiBuffer::IndexBuffer,int(ib)));
        gpu->edges.reset(rhi()->newBuffer(QRhiBuffer::Immutable,QRhiBuffer::IndexBuffer,int(eb)));
        upload=false;
        if (!gpu->vertices->create() || !gpu->indices->create() || !gpu->edges->create()) {
            gpu->vertices.reset(); gpu->indices.reset(); gpu->edges.reset(); batch->release();
            emit graphicsError("The model exceeds the available graphics memory."); return;
        }
        batch->uploadStaticBuffer(gpu->vertices.get(),model->vertices.data());
        batch->uploadStaticBuffer(gpu->indices.get(),model->triangles.data());
        batch->uploadStaticBuffer(gpu->edges.get(),model->edges.data());
    }
    if(moveDirty && gpu->vertices && model && object>=0) {
        moveDirty=false;
        auto begin=model->vertices.begin()+objectBase;
        std::vector<Vertex> vertices(begin,begin+model->parts[object].positions.size());
        const auto &matrix=previewTransform.matrix;
        const auto normals=matrix.normalMatrix();
        for(auto &v:vertices) {
            v.position=matrix.map(v.position);
            if(matrix.flags()>QMatrix4x4::Translation) v.normal=transformNormal(normals,v.normal);
        }
        batch->uploadStaticBuffer(gpu->vertices.get(),quint32(objectBase*sizeof(Vertex)),quint32(vertices.size()*sizeof(Vertex)),vertices.data());
    }
    auto uploadHighlight=[&](Gpu::Highlight &layer,std::span<const int> faces,bool dirty,bool transformed) {
        if(!dirty && layer.views.empty()) return;
        std::vector<QVector4D> views;
        if(faces.size()>=32768) {
            QMatrix4x4 inverse;
            if(transformed && !previewTransform.matrix.isIdentity()) {
                QMatrix4x4 local; local.scale(scale); local.translate(-center);
                local*=previewTransform.matrix; local.translate(center); local.scale(1.f/scale);
                inverse=local.inverted();
            }
            for(int i=0;i<4;++i) if(quad || i==1) {
                const auto &c=cameras[i];
                views.push_back(inverse*(c.orthographic ? QVector4D(c.backward(),0) :
                        QVector4D(c.target+c.backward()*c.distance,1)));
            }
        }
        if(!dirty && views==layer.views) return;
        layer.views=std::move(views);
        layer.outlineCount=layer.boundaryCount=0;
        if(faces.empty() || !topology || !gpu->indices) {layer.indexCount=0;layer.fullModel=false;return;}
        auto uploadBuffer=[&](auto &buffer,QRhiBuffer::UsageFlags type,const auto &data) {
            size_t bytes=data.size()*sizeof(data.front());
            if(!bytes || bytes>INT_MAX) return false;
            if(!buffer || buffer->size()<int(bytes)) {
                buffer.reset(rhi()->newBuffer(QRhiBuffer::Dynamic,type,int(bytes)));
                if(!buffer->create()) { buffer.reset(); return false; }
            }
            batch->updateDynamicBuffer(buffer.get(),0,int(bytes),data.data());
            return true;
        };
        if(dirty) {
            layer.fullModel=faces.size()==model->triangles.size()/3;
            layer.indexCount=int(faces.size()*3);
            if(!layer.fullModel) {
                std::vector<uint32_t> indices;
                indices.reserve(faces.size()*3);
                for(int face:faces) {
                    auto first=model->triangles.begin()+size_t(face)*3;
                    indices.insert(indices.end(),first,first+3);
                }
                if(!uploadBuffer(layer.indices,QRhiBuffer::IndexBuffer,indices)) {
                    layer.indexCount=0;
                    emit graphicsError("The selection exceeds the available graphics memory."); return;
                }
            }
        }
        auto outline=topology->outline(faces,layer.views);
        if(uploadBuffer(layer.outlineEdges,QRhiBuffer::VertexBuffer,outline.edges)) {
            layer.outlineCount=int(outline.edges.size());
            layer.boundaryCount=outline.boundaryCount;
        }
    };
    std::span<const int> highlighted;
    if(plane) highlighted=planeFaces;
    else if(tool==EditTool::Delete && wholeDeleteMode) {
        if(!pickingObject && deleteTarget()>=0) highlighted=objectFaces;
    }
    else if((transformsObject(tool) || objectFocused) && object>=0) highlighted=objectFaces;
    else if(selecting || tool==EditTool::Cut || tool==EditTool::Delete) highlighted=(committed || showingEdit) ? edit.faces : checkedPreview;
    uploadHighlight(gpu->selection,highlighted,selectionDirty,true);
    uploadHighlight(gpu->hover,listFaces,hoverDirty,listHover==object);
    uploadHighlight(gpu->change,changeFaces,changeDirty,false);
    selectionDirty=hoverDirty=changeDirty=false;
    const float phase=committed && !plane ? float(dashClock.elapsed()%650)/650.f : 0.f;
    const auto px=renderTarget()->pixelSize();
    for (int i=0;i<4;++i) {
        if (!quad && i!=1) continue;
        const QRect pane=paneRect(i,px);
        const float aspect=float(std::max(1,pane.width()))/std::max(1,pane.height());
        const auto &c=cameras[i];
        QMatrix4x4 transform;
        transform.scale(scale); transform.translate(-center);
        auto view=c.view();
        auto mvp=rhi()->clipSpaceCorrMatrix()*c.projection(aspect)*view*transform;
        Uniform u{};
        std::memcpy(u.mvp,mvp.constData(),sizeof(u.mvp));
        std::memcpy(u.view,view.constData(),sizeof(u.view));
        u.eye=QVector4D(c.target+c.backward()*c.distance,1);
        float span=Camera::tangent(aspect)*(c.orthographic?c.distance:1.0f);
        u.rightSpan=QVector4D(c.right(),span*aspect);
        u.upSpan=QVector4D(c.up(),span);
        u.forwardOrtho=QVector4D(-c.backward(),c.orthographic?1:0);
        u.grid={-halfExtent.z()-0.003f,0.35f,0,rhi()->isYUpInNDC()?1.f:-1.f};
        u.appearance={float(appearance.finish),float(appearance.light),appearance.wireframe?1.f:0.f,0};
        u.fallback={-1,-1,-1,0};
        if (auto base=appearance.baseColor) u.fallback={base->redF(),base->greenF(),base->blueF(),1};
        u.normalization=QVector4D(center,scale);
        batch->updateDynamicBuffer(gpu->uniforms.get(),i*gpu->stride,sizeof(u),&u);
        auto highlightUniforms=[&](const Gpu::Highlight &layer,int group,bool editing) {
            if(!layer.indexCount) return;
            Uniform highlight=u;
            highlight.appearance.setW(editing ? (changeMode==SelectionChange::Add ? 3 : 2) : 1);
            auto write=[&](int slot) {
                batch->updateDynamicBuffer(gpu->uniforms.get(),(i+slot)*gpu->stride,sizeof(highlight),&highlight);
            };
            write(group);
            auto normalizedMvp=rhi()->clipSpaceCorrMatrix()*c.projection(aspect)*view;
            if((group==4 || (group==28 && listHover==object)) && !previewTransform.matrix.isIdentity()) {
                // Outline edges and camera rays live in normalized model space.
                QMatrix4x4 local;
                local.scale(scale); local.translate(-center);
                local*=previewTransform.matrix; local.translate(center); local.scale(1.f/scale);
                normalizedMvp*=local;
                const auto inverse=local.inverted();
                highlight.eye=inverse*u.eye;
                highlight.forwardOrtho=QVector4D(inverse.mapVector(u.forwardOrtho.toVector3D()),u.forwardOrtho.w());
            }
            std::memcpy(highlight.mvp,normalizedMvp.constData(),sizeof(highlight.mvp));
            highlight.appearance={float(pane.width()),float(pane.height()),float(devicePixelRatioF()),
                                  !plane && (committed || objectFocused) && !editing && group!=28 ? 1.f : 0.f};
            float rasterY=rhi()->isYUpInFramebuffer()==rhi()->isYUpInNDC() ? 1.f : -1.f;
            highlight.fallback={group==28 ? 2.f : (editing ? 1.f : 0.f),editing ? 0.f : phase,rasterY,0};
            write(group+4);
            highlight.appearance.setW(1);
            write(group+8);
        };
        highlightUniforms(gpu->selection,4,false);
        highlightUniforms(gpu->change,16,true);
        highlightUniforms(gpu->hover,28,false);
    }
    cb->beginPass(renderTarget(),QColor("#2a2b2e"),{1,0},batch);
    for (int i=0;i<4;++i) {
        if (!quad && i!=1) continue;
        auto p=paneRect(i,px);
        if(p.isEmpty()) continue;
        const int bottom=px.height()-p.y()-p.height();
        auto bind=[&](QRhiGraphicsPipeline *pipeline, QRhiBuffer *vertices, QRhiBuffer *indices,int uniformGroup=0,quint32 vertexOffset=0) {
            cb->setGraphicsPipeline(pipeline);
            cb->setViewport({float(p.x()),float(bottom),float(p.width()),float(p.height())});
            cb->setScissor({p.x(),bottom,p.width(),p.height()});
            QRhiCommandBuffer::DynamicOffset offset{0,quint32((i+uniformGroup)*gpu->stride)};
            cb->setShaderResources(gpu->bindings.get(),1,&offset);
            QRhiCommandBuffer::VertexInput v{vertices,vertexOffset};
            cb->setVertexInput(0,1,&v,indices,0,QRhiCommandBuffer::IndexUInt32);
        };
        auto drawVisible=[&](bool edges) {
            if(hiddenObjects.isEmpty()) {
                cb->drawIndexed(quint32(edges?model->edges.size():model->triangles.size()));
                return;
            }
            for(const auto &range:visibleRanges)
                cb->drawIndexed(edges?range.edgeCount:range.triangleCount,1,edges?range.edgeStart:range.triangleStart);
        };
        bind(gpu->grid.get(),gpu->background.get(),nullptr); cb->draw(3);
        if (gpu->edges && model && appearance.wireframe) {
            bind(gpu->wire.get(),gpu->vertices.get(),gpu->edges.get());
            drawVisible(true);
        } else if (gpu->indices && model && !gpu->selection.fullModel) {
            bind(gpu->surface.get(),gpu->vertices.get(),gpu->indices.get());
            drawVisible(false);
        }
        if(appearance.wireframe && gpu->selection.indexCount && !gpu->selection.fullModel) {
            bind(gpu->depthOnly.get(),gpu->vertices.get(),gpu->indices.get());
            drawVisible(false);
        }
        auto drawHighlight=[&](const Gpu::Highlight &layer,int group,int stencil) {
            if(!layer.indexCount) return;
            auto *indices=layer.fullModel ? gpu->indices.get() : layer.indices.get();
            if(group!=28) {
                bind(gpu->surface.get(),gpu->vertices.get(),indices,group);
                cb->drawIndexed(layer.indexCount);
            }
            int rimCount=layer.outlineCount-layer.boundaryCount;
            if(rimCount) {
                bind(gpu->stencilMask.get(),gpu->vertices.get(),indices,group);
                cb->setStencilRef(stencil);
                cb->drawIndexed(layer.indexCount);
            }
            auto drawOutline=[&](bool hidden) {
                int outlineGroup=group+(hidden ? 8 : 4);
                if(rimCount) {
                    bind(hidden ? gpu->hiddenRim.get() : gpu->visibleRim.get(),layer.outlineEdges.get(),
                         nullptr,outlineGroup,quint32(layer.boundaryCount*sizeof(OutlineEdge)));
                    cb->setStencilRef(stencil); cb->draw(6,rimCount);
                }
                if(layer.boundaryCount) {
                    bind(hidden ? gpu->hiddenOutline.get() : gpu->visibleOutline.get(),layer.outlineEdges.get(),nullptr,outlineGroup);
                    cb->draw(6,layer.boundaryCount);
                }
            };
            if(group!=28) drawOutline(true);
            drawOutline(false);
        };
        drawHighlight(gpu->selection,4,1);
        drawHighlight(gpu->change,16,2);
        drawHighlight(gpu->hover,28,3);
    }
    cb->endPass();
    if(transformsObject(tool) || plane) overlay->update();
    if(!plane && (committed || objectFocused) && tool!=EditTool::None && isVisible() && !dashFrame.isActive()) dashFrame.start();
}
void Viewport::axis(int pane,float yaw,float pitch) {
    cameras[pane].yaw=yaw; cameras[pane].pitch=pitch; cameras[pane].roll=0;
    cameras[pane].orthographic=true;
}
void Viewport::syncSides(int pane) {
    if (!quad || !navigation.sync || pane==1) return;
    for (int i : {0,2,3}) {
        cameras[i].distance=cameras[pane].distance;
        cameras[i].target=cameras[pane].target;
    }
}
void Viewport::animate(int pane,Camera from) {
    transition.stop();
    disconnect(&transition,nullptr,this,nullptr);
    Camera to=cameras[pane];
    if (navigation.smoothMs<=0) { update(); return; }
    transition.setDuration(navigation.smoothMs);
    transition.setStartValue(0.f); transition.setEndValue(1.f);
    transition.setEasingCurve(QEasingCurve::InOutCubic);
    connect(&transition,&QVariantAnimation::valueChanged,this,[this,pane,from,to](QVariant v){
        float t=v.toFloat();
        auto &c=cameras[pane];
        c.yaw=from.yaw+std::remainder(to.yaw-from.yaw,360.f)*t;
        c.pitch=from.pitch+std::remainder(to.pitch-from.pitch,360.f)*t;
        c.roll=from.roll+std::remainder(to.roll-from.roll,360.f)*t;
        c.target=from.target*(1-t)+to.target*t;
        c.distance=std::lerp(from.distance,to.distance,t);
        syncSides(pane); update();
    });
    transition.start();
}
bool Viewport::apply(const NavigationAction &action,int pane) {
    if (action.op.isEmpty()) return false;
    transition.stop();
    if(selecting) clearHover();
    const auto &op=action.op;
    // Blender resolves axis/orbit/roll/projection operators to the unlocked user region.
    if (quad && navigation.locked && (op=="view3d.view_axis" || op=="view3d.view_orbit" ||
        op=="view3d.view_roll" || op=="view3d.view_persportho")) pane=1;
    auto &c=cameras[pane];
    const auto before=c;
    const auto kind=action.properties["type"].toString();
    const bool canRotate=pane==1 || !navigation.locked;
    bool smooth=false;
    if (op=="screen.region_quadview") setQuad(!quad);
    else if (op=="view3d.zoom") c.zoom(action.properties["delta"].toInt());
    else if (op=="view3d.view_all" || op=="view3d.view_selected") {
        if (action.properties["use_all_regions"].toBool()) frameAll(); else frame(pane);
        smooth=true;
    } else if(op=="view3d.view_pan") {
        const int dx=32*((kind=="PANLEFT")-(kind=="PANRIGHT"));
        const int dy=32*((kind=="PANUP")-(kind=="PANDOWN"));
        c.pan({double(dx),double(dy)},paneRect(pane,size()).size());
    } else if(op=="view3d.view_axis" && canRotate) {
        if (kind=="TOP" || kind=="BOTTOM") axis(pane,0,kind=="TOP"?90:-90);
        if (kind=="FRONT" || kind=="BACK") axis(pane,kind=="FRONT"?0:180,0);
        if (kind=="RIGHT" || kind=="LEFT") axis(pane,kind=="RIGHT"?90:-90,0);
        smooth=true;
    } else if(op=="view3d.view_persportho" && canRotate) c.orthographic=!c.orthographic;
    else if(op=="view3d.view_roll" && canRotate) {
        c.roll+=(kind=="LEFT"?1:-1)*navigation.rotationStep; smooth=true;
    } else if(op=="view3d.view_orbit" && canRotate) {
        const float step=action.properties.contains("angle")
            ? qRadiansToDegrees(action.properties["angle"].toDouble()) : navigation.rotationStep;
        if(kind=="ORBITLEFT" || kind=="ORBITRIGHT") c.yaw+=(kind=="ORBITLEFT"?-1:1)*step;
        if(kind=="ORBITUP" || kind=="ORBITDOWN") c.pitch+=(kind=="ORBITUP"?1:-1)*step;
        if (step>179.9f) c.pitch=-c.pitch;
        smooth=true;
    }
    if (smooth) animate(pane,before);
    syncSides(pane); update(); return true;
}
void Viewport::clearHover() {
    ++partRevision; partInputs.clear(); runningClick=false; clearAfterPartInput=false;
    clearChange();
    showingEdit=false; wheelAdjusted=false; hovered=-1; checkedPreview.clear(); preview={}; previewCount=0; scrollRemainder=0;
    selectionDirty=true; update();
}
void Viewport::setTool(EditTool value) {
    setObjectPicking(false);
    clearPlane(); cancelTransform(); tool=value; selecting=value==EditTool::Select;
    objectFocused=transformsObject(tool) && object>=0;
    clearHover(); overlay->update(); setFocus();
}
std::vector<int> Viewport::facesOf(int id) const {
    if(!model || id<0 || size_t(id)>=model->parts.size()) return {};
    int first=0;
    for(int i=0;i<id;++i) first+=int(model->parts[i].triangleIndexCount/3);
    std::vector<int> ids(model->parts[id].triangleIndexCount/3);
    std::iota(ids.begin(),ids.end(),first); return ids;
}
int Viewport::partAtFace(int face) const {
    if(face<0 || !model) return -1;
    for(int i=0;i<int(model->parts.size());++i) {
        face-=int(model->parts[i].triangleIndexCount/3); if(face<0) return i;
    }
    return -1;
}
void Viewport::activateObject(int id,bool focus) {
    bool changed=object!=id;
    if(changed && moveDirty) {
        // A cancelled preview may still be in the old object's GPU range.
        // Restore the source mesh before drawing a different active object.
        upload=true; moveDirty=false;
    }
    object=id; objectFocused=focus && id>=0;
    if(changed) {
        objectFaces=facesOf(id); objectBase=0;
        if(id>=0) {
            for(int i=0;i<id;++i) objectBase+=model->parts[i].positions.size();
            const auto metrics=activeMetrics();
            pivot=(metrics.minimum+metrics.maximum)*.5f;
        }
    }
    selectionDirty=true; overlay->update(); update();
    if(changed) emit activeObjectChanged(id);
}
bool Viewport::canCut() const {
    if (!model || !committed || edit.faces.empty()) return false;
    auto first = edit.faces.begin();
    int endFace = 0;
    for (const auto &part : model->parts) {
        const int count = int(part.triangleIndexCount / 3);
        endFace += count;
        const auto end = std::lower_bound(first, edit.faces.end(), endFace);
        if (end != first && end - first < count) return true;
        first = end;
    }
    return false;
}
SelectionBookmark Viewport::selectionBookmark() const {
    SelectionBookmark state{object,committed && wholeObjectSelection,{}};
    if(!committed || state.whole) return state;
    QByteArray bytes;
    QDataStream out(&bytes,QIODevice::WriteOnly);
    auto list=[](const auto &ids) {return QList<int>(ids.begin(),ids.end());};
    auto excluded=list(edit.excluded),added=list(edit.added);
    std::sort(excluded.begin(),excluded.end());
    std::sort(added.begin(),added.end());
    out << edit.seed << edit.count << edit.region.suggested << edit.region.triedJoining
        << list(edit.region.faces) << list(edit.region.stops) << list(edit.faces) << excluded << added;
    state.region=qCompress(bytes,1);
    return state;
}

void Viewport::restoreSelection(const SelectionBookmark &state) {
    setObjectPicking(false);
    clearPlane(); cancelTransform();
    clearHover();
    if(state.whole) { selectObject(state.object); return; }
    activateObject(state.object,transformsObject(tool));
    edit={};
    committed=!state.region.isEmpty();
    wholeObjectSelection=false;
    if(committed) {
        QDataStream in(qUncompress(state.region));
        QList<int> region,stops,faces,excluded,added;
        in >> edit.seed >> edit.count >> edit.region.suggested >> edit.region.triedJoining
           >> region >> stops >> faces >> excluded >> added;
        edit.region.faces.assign(region.begin(),region.end());
        edit.region.stops.assign(stops.begin(),stops.end());
        edit.faces.assign(faces.begin(),faces.end());
        edit.excluded.insert(excluded.begin(),excluded.end());
        edit.added.insert(added.begin(),added.end());
        restorePreview();
    }
    selectionDirty=true; overlay->update(); update();
}
void Viewport::selectObject(int id) {
    if(!model || id<0 || size_t(id)>=model->parts.size() || isObjectHidden(id)) return;
    setObjectPicking(false);
    clearPlane(); clearHover(); activateObject(id,true);
    edit={}; edit.faces=objectFaces; edit.region.faces=objectFaces;
    edit.count=edit.region.suggested=int(objectFaces.size()); edit.region.buildStops();
    if (objectFaces.empty()) {committed=false; return;}
    edit.seed=objectFaces.front(); committed=true; wholeObjectSelection=true; restorePreview();
    emit selectionCommitted();
}
bool Viewport::isObjectHidden(int id) const {
    return model && id>=0 && size_t(id)<model->parts.size() && hiddenObjects.contains(model->parts[id].objectId);
}

void Viewport::setHiddenObjects(const QSet<QUuid> &hidden) {
    if(!model || hidden==hiddenObjects) return;
    hiddenObjects=hidden;
    hiddenFaces.clear();
    visibleRanges.clear();
    if(!hidden.isEmpty()) {
        hiddenFaces.resize(model->triangles.size()/3);
        quint32 triangle=0,edge=0;
        for(const auto &part:model->parts) {
            auto triangles=quint32(part.triangleIndexCount),edges=quint32(2*part.corners.size());
            if(hidden.contains(part.objectId)) {
                hiddenFaces.fill(true,triangle/3,(triangle+triangles)/3);
            } else if(!visibleRanges.empty() && visibleRanges.back().triangleStart+visibleRanges.back().triangleCount==triangle) {
                visibleRanges.back().triangleCount+=triangles;
                visibleRanges.back().edgeCount+=edges;
            } else visibleRanges.push_back({triangle,triangles,edge,edges});
            triangle+=triangles; edge+=edges;
        }
    }
    clearHover();
    if(plane && isObjectHidden(plane->part)) clearPlane();
    if(isObjectHidden(listHover)) hoverObject(-1);
    if(isObjectHidden(object) || (!hiddenFaces.isEmpty() && std::ranges::any_of(edit.faces,[this](int f){return hiddenFaces.testBit(f);}))) {
        cancelTransform();
        edit={}; committed=wholeObjectSelection=false;
        activateObject(-1,false);
    }
    overlay->update(); update();
}

void Viewport::hoverObject(int id) {
    if(isObjectHidden(id)) id=-1;
    if(id==listHover) return;
    listHover=id; listFaces=facesOf(id); hoverDirty=true; update();
}
void Viewport::setWholeDeleteMode(bool whole) {
    setObjectPicking(false);
    wholeDeleteMode=whole;
    selectionDirty=true;
    update();
}

void Viewport::setObjectPicking(bool enabled) {
    if(enabled && (tool!=EditTool::Delete || !wholeDeleteMode || !model || model->parts.empty())) return;
    if(enabled==pickingObject) return;
    pickingObject=enabled; selectionDirty=true; update();
    hoverObject(-1);
    if(enabled) {
        QPixmap cursor(32,32);
        cursor.fill(Qt::transparent);
        QPainter p(&cursor);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor("#111820"),1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.setBrush(Qt::white);
        p.drawPolygon(QPolygonF{{1,1},{4,20},{8,15},{12,21},{15,19},{11,13},{17,12}});
        p.setBrush(QColor("#182631")); p.setPen(QPen(QColor("#68d5ff"),1.5));
        p.drawPolygon(QPolygonF{{23,15},{30,19},{30,26},{23,30},{16,26},{16,19}});
        p.drawPolyline(QPolygonF{{16,19},{23,23},{30,19}}); p.drawLine(23,23,23,30);
        p.end(); setCursor(QCursor(cursor,1,1)); setFocus();
    } else unsetCursor();
    overlay->update();
    emit objectPickingChanged();
}

void Viewport::paintGizmos(QPainter &p) const {
    if(pickingObject) {
        p.save();
        QFont font=p.font(); font.setPixelSize(13); p.setFont(font);
        const QString message="Click an object to select it · Esc to cancel";
        auto box=p.fontMetrics().boundingRect(message).adjusted(-12,-6,12,6);
        box.moveCenter(QPoint(width()/2,height()-box.height()/2-8));
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QColor("#72818e")); p.setBrush(QColor(31,35,39,235)); p.drawRoundedRect(box,6,6);
        p.setPen(Qt::white); p.drawText(box,Qt::AlignCenter,message); p.restore();
    }
    if(selecting && lineSelection) paintPlane(p);
    if(!transformsObject(tool) || object<0) return;
    for(int i=0;i<4;++i) if(quad || i==1) {
        QRect pane=paneRect(i,size()); p.save(); p.setClipRect(pane);
        MoveGizmo(cameras[i],pane,(pivot+moveDelta-center)*scale,scale,shapeOf(tool)).draw(p); p.restore();
    }
}
void Viewport::cancelTransform() {
    if(previewTransform.matrix.isIdentity() && drag!=Drag::Transform) return;
    previewTransform={}; emit transformPreview(object,previewTransform);
    moveDelta={}; emit translationPreview(moveDelta); moveDirty=true; drag=Drag::None; moveAxis=-1; update(); overlay->update();
}
int Viewport::hitAt(QPointF pos) const {
    if(!topology || !rect().contains(pos.toPoint())) return -1;
    int pane=paneAt(pos);
    auto r=paneRect(pane,size());
    if(r.isEmpty()) return -1;
    const auto &c=cameras[pane];
    float aspect=float(r.width())/r.height();
    float u=2*(pos.x()-r.x())/r.width()-1, v=1-2*(pos.y()-r.y())/r.height();
    auto offset=Camera::tangent(aspect)*(c.right()*(u*aspect)+c.up()*v);
    auto origin=c.target+c.backward()*c.distance;
    auto direction=-c.backward();
    if(c.orthographic) {
        origin=c.target+offset*c.distance;
        // Normalized model bounds fit inside the sphere of radius sqrt(3).
        origin+=c.backward()*(2-QVector3D::dotProduct(origin,c.backward()));
    }
    else { direction=(direction+offset).normalized(); }
    return topology->pick(origin,direction,hiddenFaces);
}

void Viewport::rememberPreview() {
    wholeObjectSelection=false;
    if(edit.seed!=hovered) edit={};
    edit.seed=hovered; edit.count=previewCount;
    edit.region=preview; edit.faces=checkedPreview;
    if(edit.faces.size()==model->triangles.size()/3) std::iota(edit.faces.begin(),edit.faces.end(),0);
    else std::sort(edit.faces.begin(),edit.faces.end());
}

void Viewport::restorePreview() {
    hovered=edit.seed; preview=edit.region; previewCount=edit.count;
    checkedPreview=edit.faces;
}

void Viewport::clearChange() {
    if(changeMode==SelectionChange::None) return;
    changeMode=SelectionChange::None;
    changeHit=-1; changeCount=0; changeScroll=0; changeWheelAnchor.reset();
    changeRegion={}; changeFaces.clear(); changeDirty=true;
    overlay->update(); update();
}

void Viewport::applyChange() {
    if(changeFaces.empty()) return;
    wholeObjectSelection=false;
    objectFocused=false;
    if(changeMode==SelectionChange::Add) {
        for(int id:changeFaces) {
            edit.excluded.erase(id);
            edit.added.insert(id);
        }
        edit.faces.insert(edit.faces.end(),changeFaces.begin(),changeFaces.end());
        std::sort(edit.faces.begin(),edit.faces.end());
        edit.faces.erase(std::unique(edit.faces.begin(),edit.faces.end()),edit.faces.end());
    } else {
        for(int id:changeFaces) {
            edit.added.erase(id);
            edit.excluded.insert(id);
        }
        std::erase_if(edit.faces,[&](int id){ return edit.excluded.contains(id); });
    }
    committed=!edit.faces.empty();
    auto mode=changeMode;
    clearChange();
    if(!committed) edit={};
    else changeMode=mode;
    restorePreview(); showingEdit=committed; selectionDirty=true; overlay->update(); update();
    emit selectionCommitted();
}

void Viewport::hover(QPointF pos) {
    if(selecting && topology && !lineSelection && !committed)
        queuePartInput(pos,hitAt(pos),SelectionChange::None);
}
void Viewport::mousePressEvent(QMouseEvent *e) {
    if(drag==Drag::Transform || drag==Drag::DrawLine || drag==Drag::MovePlane || drag==Drag::RotatePlane) {
        e->accept(); return;
    }
    setFocus(); transition.stop();
    active=dragPane=paneAt(e->position()); previous=dragStart=e->position();
    dragOrigin=cameras[active]; dragButton=e->button();
    if(pickingObject && dragButton==Qt::LeftButton) {
        const int id=partAtFace(hitAt(e->position()));
        if(id>=0) selectObject(id);
        dragButton=Qt::NoButton; e->accept(); return;
    }
    if(transformsObject(tool) && dragButton==Qt::LeftButton && e->modifiers()==Qt::NoModifier) {
        if(object>=0) moveAxis=MoveGizmo(cameras[active],paneRect(active,size()),(pivot-center)*scale,scale,shapeOf(tool)).hit(e->position());
        if(moveAxis>=0) drag=Drag::Transform;
        else { int id=partAtFace(hitAt(e->position())); if(id>=0) selectObject(id); else { edit={};committed=false;activateObject(-1,false); emit selectionCommitted(); } }
        e->accept(); return;
    }
    if(selecting && lineSelection && topology && dragButton==Qt::LeftButton &&
       (plane || e->modifiers()==Qt::NoModifier)) {
        if(!plane) { drag=Drag::DrawLine; clearHover(); }
        else if(!beginPlaneEdit(e->position())) { updatePlaneSide(e->position()); commitHalf(); }
        overlay->update(); e->accept(); return;
    }
    auto mode=changeFor(e->modifiers());
    if(selecting && dragButton==Qt::LeftButton &&
       (e->modifiers()==Qt::NoModifier || mode!=SelectionChange::None)) {
        queuePartInput(e->position(),hitAt(e->position()),mode,0,true);
        dragButton=Qt::NoButton; e->accept(); return;
    }
    if(selecting) clearHover();
    auto event=Navigation::button(dragButton);
    auto a=navigation.lookup(event,e->modifiers());
    if (a.op=="view3d.move") drag=Drag::Pan;
    else if (a.op=="view3d.zoom") drag=Drag::Dolly;
    else if (a.op=="view3d.rotate" && (active==1 || !navigation.locked)) drag=Drag::Orbit;
    else if (!navigation.lookup(event,e->modifiers(),"NORTH").op.isEmpty()) drag=Drag::Axis;
}
void Viewport::mouseReleaseEvent(QMouseEvent *e) {
    if(e->button()==Qt::LeftButton && drag==Drag::DrawLine) {
        finishLine(e->position()); drag=Drag::None; overlay->update(); e->accept(); return;
    }
    if(e->button()==Qt::LeftButton && (drag==Drag::MovePlane || drag==Drag::RotatePlane)) {
        updatePlaneDrag(e->position()); drag=Drag::None; overlay->update(); e->accept(); return;
    }
    if(drag==Drag::Transform && e->button()==Qt::LeftButton) {
        updateTransform(e->position());
        drag=Drag::None; moveAxis=-1;
        if(!previewTransform.matrix.isIdentity()) {
            if(tool==EditTool::Move) emit translateObject(object,moveDelta);
            emit transformObject(object,previewTransform);
        }
        e->accept(); return;
    }
    if (e->button()==dragButton) { drag=Drag::None; active=paneAt(e->position()); hover(e->position()); }
}
void Viewport::updateTransform(QPointF pos) {
    MoveGizmo gizmo(cameras[dragPane],paneRect(dragPane,size()),(pivot-center)*scale,scale,shapeOf(tool));
    if(gizmo.unit<=0) return;
    previewTransform={};
    auto &matrix=previewTransform.matrix;
    const auto travel=pos-dragStart;
    if(tool==EditTool::Move) {
        moveDelta[moveAxis]=gizmo.displacement(moveAxis,travel);
        matrix.translate(moveDelta); emit translationPreview(moveDelta);
    } else {
        QVector3D axis;
        matrix.translate(pivot);
        if(tool==EditTool::Rotate) {
            axis[moveAxis]=1;
            float angle=gizmo.rotationDegrees(moveAxis,dragStart,pos);
            previewTransform.rotation=QQuaternion::fromAxisAndAngle(axis,angle);
            matrix.rotate(previewTransform.rotation);
        } else {
            const float factor=gizmo.scaleFactor(moveAxis,travel);
            QVector3D factors(1,1,1);
            if(moveAxis==3) factors=QVector3D(factor,factor,factor);
            else factors[moveAxis]=factor;
            matrix.scale(factors);
        }
        matrix.translate(-pivot);
        emit transformPreview(object,previewTransform);
    }
    moveDirty=true; overlay->update(); update();
}
void Viewport::mouseMoveEvent(QMouseEvent *e) {
    QPointF pos=e->position(), delta=pos-previous;
    previous=pos;
    if(drag==Drag::DrawLine) {overlay->update(); return;}
    if(drag==Drag::MovePlane || drag==Drag::RotatePlane) {updatePlaneDrag(pos); return;}
    if(plane && drag==Drag::None) {updatePlaneSide(pos); return;}
    if(drag==Drag::Transform) {updateTransform(pos); return;}
    if (drag==Drag::None) {
        active=paneAt(pos);
        if(pickingObject) { hoverObject(partAtFace(hitAt(pos))); return; }
        auto mode=changeFor(e->modifiers());
        if(selecting && (mode!=SelectionChange::None || changeMode!=SelectionChange::None || (!committed && !lineSelection)))
            queuePartInput(pos,hitAt(pos),mode);
        return;
    }
    auto &c=cameras[dragPane];
    const auto pane=paneRect(dragPane,size());
    if (drag==Drag::Pan) c.pan(delta,pane.size());
    if (drag==Drag::Dolly) {
        const bool x=navigation.horizontalDolly;
        c.dolly(dragOrigin.distance,x?pane.right()-dragStart.x():dragStart.y()-pane.top(),
                x?pane.right()-pos.x():pos.y()-pane.top(),navigation.invertedDolly);
    }
    if (drag==Drag::Orbit) {
        c.orbit(delta,navigation.sensitivity);
        if (navigation.automaticPerspective) c.orthographic=false;
    }
    if (drag==Drag::Axis) {
        auto d=pos-dragStart;
        if (d.manhattanLength()<7) return;
        QString direction=std::abs(d.x())>std::abs(d.y()) ? (d.x()>0?"EAST":"WEST") : (d.y()>0?"SOUTH":"NORTH");
        auto a=navigation.lookup(Navigation::button(dragButton),e->modifiers(),direction);
        // Blender's relative axis gesture chooses the nearest world-axis view in this direction.
        QVector3D toward=direction=="EAST"?c.right():direction=="WEST"?-c.right():direction=="NORTH"?c.up():-c.up();
        int axis=0;
        for(int i=1;i<3;++i) if(std::abs(toward[i])>std::abs(toward[axis])) axis=i;
        const std::array positive{"RIGHT","BACK","TOP"},negative{"LEFT","FRONT","BOTTOM"};
        a.properties["type"]=toward[axis]>0?positive[axis]:negative[axis];
        apply(a,dragPane); drag=Drag::None;
    }
    syncSides(dragPane); update();
}
void Viewport::wheelEvent(QWheelEvent *e) {
    if(drag==Drag::Transform || drag==Drag::MovePlane || drag==Drag::RotatePlane || drag==Drag::DrawLine) {e->accept(); return;}
    transition.stop();
    active=paneAt(e->position());
    const float steps=e->pixelDelta().y() ? e->pixelDelta().y()/48.f : e->angleDelta().y()/120.f;
    auto mode=changeFor(e->modifiers());
    if(selecting && !plane && ((committed && mode!=SelectionChange::None) ||
                              (!lineSelection && e->modifiers()==Qt::NoModifier))) {
        const auto face=hitAt(e->position());
        queuePartInput(e->position(),face,mode,steps);
        if(face>=0 || mode!=SelectionChange::None) {e->accept(); return;}
    }
    auto &c=cameras[active];
    auto pixels=e->pixelDelta();
    if (!pixels.isNull()) {
        auto a=navigation.lookup("TRACKPADPAN",e->modifiers());
        if (e->inverted()) pixels=-pixels;
        if(a.op=="view3d.move") c.pan(pixels,paneRect(active,size()).size());
        if(a.op=="view3d.rotate" && (active==1 || !navigation.locked)) c.orbit(pixels,navigation.sensitivity);
        if(a.op=="view3d.zoom") c.zoom(pixels.y()/60.f);
    } else if (auto dy=e->angleDelta().y()) {
        bool inward=(dy>0)!=navigation.invertedWheel;
        auto a=navigation.lookup(inward?"WHEELINMOUSE":"WHEELOUTMOUSE",e->modifiers());
        if(a.op=="view3d.zoom") c.zoom(a.properties["delta"].toInt()*std::abs(dy)/120.f);
        else apply(a,active);
    } else apply(navigation.lookup(e->angleDelta().x()>0?"WHEELRIGHTMOUSE":"WHEELLEFTMOUSE",e->modifiers()),active);
    e->accept(); syncSides(active); update();
}
bool Viewport::event(QEvent *e) {
    if(e->type()==QEvent::FocusOut && (drag==Drag::DrawLine || drag==Drag::MovePlane || drag==Drag::RotatePlane))
        clearPlane();
    if(e->type()==QEvent::FocusOut && drag==Drag::Transform) cancelTransform();
    if(e->type()==QEvent::Leave || e->type()==QEvent::FocusOut) {
        if(pickingObject) hoverObject(-1);
        // A pointer leaving the pane must not cancel a click already received.
        if(runningClick || std::ranges::any_of(partInputs,[](const auto &input){return input.click;})) {
            if(!partInputs.empty() && partInputs.back().hoverOnly()) partInputs.pop_back();
            clearAfterPartInput=true;
        } else clearHover();
    }
    if (e->type()==QEvent::NativeGesture) {
        if(selecting) clearHover();
        auto *g=static_cast<QNativeGestureEvent*>(e);
        int pane=paneAt(g->position());
        if (g->gestureType()==Qt::PanNativeGesture) {
            auto action=navigation.lookup("TRACKPADPAN",g->modifiers());
            if (action.op=="view3d.move") cameras[pane].pan(g->delta(),paneRect(pane,size()).size());
            if (action.op=="view3d.rotate" && (pane==1 || !navigation.locked))
                cameras[pane].orbit(g->delta(),navigation.sensitivity);
            if (action.op=="view3d.zoom") cameras[pane].zoom(g->delta().y()/60.f);
        } else if (g->gestureType()==Qt::ZoomNativeGesture && navigation.lookup("TRACKPADZOOM",g->modifiers()).op=="view3d.zoom")
            cameras[pane].zoom(float(g->value())*5);
        else if (g->gestureType()==Qt::RotateNativeGesture && pane==1 && navigation.lookup("MOUSEROTATE",g->modifiers()).op=="view3d.rotate")
            cameras[pane].yaw+=g->value();
        else return QRhiWidget::event(e);
        syncSides(pane); update(); return true;
    }
    return QRhiWidget::event(e);
}
bool Viewport::handleModifierKey(QKeyEvent *e,bool pressed) {
    if(!selecting || plane || !committed || drag!=Drag::None) return false;
    Qt::KeyboardModifier bit=Qt::NoModifier;
    if(e->key()==Qt::Key_Shift) bit=Qt::ShiftModifier;
    else if(e->key()==physicalCtrlKey) bit=physicalCtrl;
    else return false;
    if(!e->isAutoRepeat()) {
        auto mods=e->modifiers();
        mods.setFlag(bit,pressed);
        auto pos=mapFromGlobal(QCursor::pos());
        queuePartInput(pos,hitAt(pos),changeFor(mods));
    }
    e->accept(); return true;
}
void Viewport::keyPressEvent(QKeyEvent *e) {
    if(pickingObject && e->key()==Qt::Key_Escape) {setObjectPicking(false); e->accept(); return;}
    if(e->key()==Qt::Key_Escape && (plane || drag==Drag::DrawLine)) {
        clearPlane(); e->accept(); return;
    }
    if(e->key()==Qt::Key_Escape && drag==Drag::Transform) {cancelTransform(); e->accept(); return;}
    if(handleModifierKey(e,true)) return;
    if(e->key()==Qt::Key_Escape && drag!=Drag::None) {
        cameras[dragPane]=dragOrigin; drag=Drag::None; update(); return;
    }
    if(apply(navigation.lookup(Navigation::key(*e),e->modifiers()),active)) e->accept();
    else QRhiWidget::keyPressEvent(e);
}
void Viewport::keyReleaseEvent(QKeyEvent *e) {
    if(handleModifierKey(e,false)) return;
    QRhiWidget::keyReleaseEvent(e);
}

}
