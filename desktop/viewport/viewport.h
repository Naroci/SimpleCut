#pragma once
#include "core/model.h"
#include "edit/document_history.h"
#include "appearance/settings.h"
#include "camera.h"
#include "navigation.h"
#include "selection/mesh_selection.h"
#include <QElapsedTimer>
#include <QPainter>
#include <QTimer>
#include <QVariantAnimation>
#include <QRhiWidget>
#include <array>
#include <deque>
#include <memory>
#include <optional>
#include <unordered_set>

namespace sc {
enum class EditTool { None, Select, Cut, Delete, Move, Rotate, Scale };
enum class SelectionChange { None, Add, Remove };

class Viewport : public QRhiWidget {
    Q_OBJECT
public:
    explicit Viewport(QWidget *parent = nullptr);
    ~Viewport() override;
    void setModel(std::shared_ptr<const Model> model, std::shared_ptr<const MeshSelection> topology,bool preserveView=false);
    void setTool(EditTool value);
    void setSelectionTool(bool enabled) { setTool(enabled ? EditTool::Select : EditTool::None); }
    const std::vector<int> &confirmedFaces() const {
        static const std::vector<int> empty;
        return committed ? edit.faces : empty;
    }
    SelectionBookmark selectionBookmark() const;
    void restoreSelection(const SelectionBookmark &state);
    PartMetrics activeMetrics() const { return topology && object>=0 ? topology->partMetrics(object) : PartMetrics{}; }
    bool canCut() const;
    void selectObject(int id);
    void hoverObject(int id);
    void setHiddenObjects(const QSet<QUuid> &hidden);
    bool isObjectHidden(int id) const;
    int deleteTarget() const { return committed ? object : -1; }
    void setWholeDeleteMode(bool whole);
    void setObjectPicking(bool enabled);
    bool isPickingObject() const { return pickingObject; }
    void cancelTransform();
    void setSelectionOptions(SelectionOptions value) { selectionOptions=value; if(!committed) edit={}; clearHover(); }
    void setLineSelection(bool enabled);
    void setAngleSnap(int degrees) { angleSnap=degrees; }
    void setQuad(bool enabled);
    void setAppearance(const Appearance &settings) { appearance=settings; update(); }
    bool isQuad() const { return quad; }
signals:
    void activeObjectChanged(int id);
    void objectPickingChanged();
    void selectionCommitted();
    void transformPreview(int id,PartTransform delta);
    void transformObject(int id,PartTransform delta);
    void translationPreview(QVector3D delta);
    void translateObject(int id,QVector3D delta);
    void quadChanged(bool enabled);
    void graphicsError(QString message);
protected:
    void initialize(QRhiCommandBuffer *) override;
    void render(QRhiCommandBuffer *) override;
    void releaseResources() override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void keyReleaseEvent(QKeyEvent *) override;
    bool event(QEvent *) override;
private:
    enum class Drag { None, Orbit, Pan, Dolly, Axis, Transform, DrawLine, MovePlane, RotatePlane };
    struct SelectionPlane {
        QVector3D origin, along, normal;
        int part=-1;
    };
    bool lineSelection=false, positiveHalf=true;
    int angleSnap=15, planeAxis=-1;
    float rotationAngle=0;
    std::optional<SelectionPlane> plane;
    SelectionPlane planeAtPress;
    std::vector<int> planeFaces;
    void clearPlane();
    void finishLine(QPointF pos);
    void updatePlaneDrag(QPointF pos);
    void updatePlaneSide(QPointF pos);
    void classifyHalf();
    void commitHalf();
    void paintPlane(QPainter &p) const;
    bool beginPlaneEdit(QPointF pos);
    EditTool tool=EditTool::None;
    QSet<QUuid> hiddenObjects;
    QBitArray hiddenFaces;
    struct DrawRange { quint32 triangleStart,triangleCount,edgeStart,edgeCount; };
    std::vector<DrawRange> visibleRanges;
    int object=-1,listHover=-1,moveAxis=-1;
    size_t objectBase=0;
    QVector3D pivot,moveDelta;
    PartTransform previewTransform;
    void updateTransform(QPointF pos);
    std::vector<int> objectFaces,listFaces;
    bool wholeDeleteMode=false,pickingObject=false;
    bool objectFocused=false,hoverDirty=true,moveDirty=false;
    void activateObject(int id,bool focus);
    int partAtFace(int id) const;
    std::vector<int> facesOf(int id) const;
    void paintGizmos(QPainter &p) const;
    struct Gpu;
    std::unique_ptr<Gpu> gpu;
    std::shared_ptr<const Model> model;
    std::shared_ptr<const MeshSelection> topology;
    bool selecting=false, selectionDirty=true;
    int hovered=-1, previewCount=0;
    float scrollRemainder=0;
    Region preview;
    SelectionOptions selectionOptions;
    QPointF wheelAnchor;
    bool wheelAdjusted=false;
    std::vector<int> checkedPreview;
    struct EditableSelection {
        int seed=-1, count=0;
        Region region;
        std::vector<int> faces;
        std::unordered_set<int> excluded, added;
    } edit;
    bool showingEdit=false, committed=false, wholeObjectSelection=false;
    SelectionChange changeMode=SelectionChange::None;
    std::vector<int> changeFaces;
    int changeHit=-1, changeCount=0;
    float changeScroll=0;
    std::optional<QPointF> changeWheelAnchor;
    Region changeRegion;
    bool changeDirty=true;
    QElapsedTimer dashClock;
    QTimer dashFrame;
    void clearChange();
    struct PartInput {
        QPointF pos;
        int face;
        SelectionChange mode;
        float scroll;
        bool click;
        bool hoverOnly() const { return !click && scroll==0; }
    };
    std::deque<PartInput> partInputs;
    quint64 partRevision=0;
    bool computingPart=false, runningClick=false, clearAfterPartInput=false;
    void queuePartInput(QPointF pos,int face,SelectionChange mode,float scroll=0,bool click=false);
    void processPartInputs();
    void preparePart(const PartInput &input);
    void confirmPart(SelectionChange mode);
    bool handleModifierKey(QKeyEvent *event,bool pressed);
    int hitAt(QPointF pos) const;
    void rememberPreview();
    void restorePreview();
    void applyChange();
    void hover(QPointF pos);
    void clearHover();
    Appearance appearance;
    std::array<Camera,4> cameras;
    QWidget *overlay;
    QVector3D halfExtent{1,1,1}, center;
    float scale = 1;
    bool quad = false, upload = true;
    int active = 1, dragPane = 1;
    Drag drag = Drag::None;
    QPointF previous, dragStart;
    Camera dragOrigin;
    Qt::MouseButton dragButton=Qt::NoButton;
    Navigation navigation;
    QVariantAnimation transition;
    bool apply(const NavigationAction &action,int pane);
    void animate(int pane,Camera from);
    void syncSides(int pane);
    QRect paneRect(int pane, QSize size) const;
    int paneAt(QPointF pos) const;
    void frame(int pane);
    void frameAll();
    void axis(int pane, float yaw, float pitch);
};
}
