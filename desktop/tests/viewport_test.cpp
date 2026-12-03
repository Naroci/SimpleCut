#include "app/window.h"
#include "app/export_dialog.h"
#include "app/preview_tile.h"
#include "app/appearance_palette.h"
#include "viewport/viewport.h"
#include <QApplication>
#include <QListWidget>
#include <QScrollBar>
#include <QRadioButton>
#include "viewport/move_gizmo.h"
#include <QPainter>
#include <QCryptographicHash>
#include <cmath>
#include <QDir>
#include <QLabel>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QTreeView>
#include <QDialogButtonBox>
#include <QScopeGuard>
#include <QComboBox>
#include <QToolButton>
#include <QCheckBox>
#include <QSlider>
#include <QSplitter>
#include <QMenu>
#include <QSettings>
#include "app/selection_panel.h"
#include <QWheelEvent>
#include <QScreen>
#include <numbers>
#include <map>
#include <QFile>
#include <QColorDialog>
#include <QTemporaryDir>
#include <QTimer>
#include <QLineEdit>
#include "io/mesh_io.h"
#include "io/model_export.h"
#include <QStandardPaths>
#include <QPushButton>
#include <QtTest>

class ViewTest : public QObject {
    Q_OBJECT
    static void verifyDenseSelection(sc::Viewport *view,const QImage &image,const QString &name) {
        // Hit a rendered surface in the perspective pane. Issue a burst
        // without yielding so the final click lands while detection is busy.
        const QRect pane=view->isQuad()
            ? QRect(image.width()/2,0,image.width()/2,image.height()/2) : image.rect();
        QPoint pixel;
        for(int radius=0;pixel.isNull() && radius<pane.height()/2;radius+=3)
            for(int dy=-radius;dy<=radius && pixel.isNull();dy+=3)
                for(int dx:{-radius,radius}) {
                    auto candidate=pane.center()+QPoint(dx,dy);
                    if(pane.contains(candidate) && image.pixelColor(candidate).red()>140) {
                        pixel=candidate; break;
                    }
                }
        QVERIFY(!pixel.isNull());
        QPoint hit(pixel.x()*view->width()/image.width(),pixel.y()*view->height()/image.height());
        view->setSelectionTool(true);
        QSignalSpy confirmed(view,&sc::Viewport::selectionCommitted);
        QElapsedTimer selectionClock; selectionClock.start();
        for(int dx=-15;dx<=0;++dx) {
            auto pos=hit+QPoint(dx,0);
            QMouseEvent move(QEvent::MouseMove,pos,view->mapToGlobal(pos),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&move);
        }
        QWheelEvent shrink(hit,view->mapToGlobal(hit),{},QPoint(0,-120),Qt::NoButton,
                           Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(view,&shrink);
        QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,hit,0);
        QEvent leave(QEvent::Leave); QApplication::sendEvent(view,&leave);
        const auto dispatchMs=selectionClock.elapsed();
        QCOMPARE(confirmed.count(),0);
        int selectionTicks=0;
        QTimer pulse;
        connect(&pulse,&QTimer::timeout,&pulse,[&]{++selectionTicks;});
        pulse.start(20);
        QTRY_COMPARE_WITH_TIMEOUT(confirmed.count(),1,60000);
        QVERIFY(selectionTicks>0);
        QVERIFY(!view->confirmedFaces().empty());
        QVERIFY(std::ranges::is_sorted(view->confirmedFaces()));
        qInfo().noquote()<<name<<"selected"<<view->confirmedFaces().size()<<"faces,"
            <<dispatchMs<<"ms to dispatch pointer burst, wheel and click,"
            <<selectionTicks<<"UI ticks before confirmation";
        const size_t initial=view->confirmedFaces().size();
#ifdef Q_OS_MACOS
        auto subtract=Qt::ShiftModifier|Qt::MetaModifier;
#else
        auto subtract=Qt::ShiftModifier|Qt::ControlModifier;
#endif
        // Abandon an in-flight subtraction; the next tool session owns its result.
        QTest::mouseClick(view,Qt::LeftButton,subtract,hit,0);
        view->setSelectionTool(false);
        view->setSelectionTool(true);
        QTest::mouseClick(view,Qt::LeftButton,subtract,hit,0);
        QTRY_COMPARE_WITH_TIMEOUT(confirmed.count(),2,60000);
        const size_t reduced=view->confirmedFaces().size();
        QVERIFY(reduced>0 && reduced<initial);
        QTest::mouseClick(view,Qt::LeftButton,Qt::ShiftModifier,hit,0);
        QTRY_COMPARE_WITH_TIMEOUT(confirmed.count(),3,60000);
        QVERIFY(view->confirmedFaces().size()>reduced);
        view->setSelectionTool(false);
    }
    QTemporaryDir settingsDir;
private slots:
    void initTestCase() {
        QVERIFY(settingsDir.isValid());
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settingsDir.path());
    }

    void workspaceControls() {
        sc::Window window;
        window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *splitter=window.findChild<QSplitter*>("workspaceSplitter");
        auto *view=window.findChild<sc::Viewport*>();
        auto *left=window.findChild<QToolButton*>("toolsPanelToggle");
        auto *right=window.findChild<QToolButton*>("objectsPanelToggle");
        auto *properties=window.findChild<QToolButton*>("propertiesToggle");
        auto *recent=window.findChild<QToolButton*>("recentModels");
        auto *undo=window.findChild<QPushButton*>("undoButton");
        auto *redo=window.findChild<QPushButton*>("redoButton");
        QVERIFY(recent->x()<window.findChild<QPushButton*>("open")->x());
        for(bool quad:{false,true}) {
            view->setQuad(quad); splitter->setSizes({125,650,250});
            auto sizes=splitter->sizes();
            QTest::mouseClick(left,Qt::LeftButton); QTest::mouseClick(right,Qt::LeftButton);
            QVERIFY(splitter->sizes()[1]>sizes[1]);
            QVERIFY(!window.findChild<QListWidget*>("objects")->isVisible());
            QApplication::processEvents();
            const int height=view->height();
            QTest::mouseClick(properties,Qt::LeftButton);
            QVERIFY(!properties->isChecked());
            QTRY_VERIFY(view->height()>height);
            QTest::mouseClick(properties,Qt::LeftButton);
            QTest::mouseClick(right,Qt::LeftButton); QTest::mouseClick(left,Qt::LeftButton);
            QCOMPARE(splitter->sizes(),sizes);
        }
        QTemporaryDir files;
        auto open=[&](const QString &name) {
            QFile file(files.filePath(name+".obj")); QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"); file.close();
            window.openPath(file.fileName()); QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled(),20000);
        };
        open("first"); open("second");
        QVERIFY(!undo->isEnabled() && !redo->isEnabled());
        view->selectObject(0); QVERIFY(undo->isEnabled());
        QTest::mouseClick(undo,Qt::LeftButton); QVERIFY(view->confirmedFaces().empty());
        QVERIFY(redo->isEnabled()); QTest::mouseClick(redo,Qt::LeftButton);
        QCOMPARE(view->confirmedFaces().size(),1U);
        sc::Window next;
        auto *menu=next.findChild<QMenu*>("recentMenu");
        menu->popup(QPoint(10,10));
        QCOMPARE(menu->actions()[1]->data().toString(),files.filePath("second.obj"));
        QCOMPARE(menu->actions()[2]->data().toString(),files.filePath("first.obj"));
        menu->actions()[2]->trigger(); menu->hide();
        auto *newView=next.findChild<sc::Viewport*>();
        QTRY_VERIFY_WITH_TIMEOUT(newView->isEnabled(),20000);
        menu->popup(QPoint(10,10));
        QCOMPARE(menu->actions()[1]->data().toString(),files.filePath("first.obj")); menu->hide();
    }

    void blenderCameraReference() {
        // Blender 5.0.1, 1050px wide region. Measured with the actual user's keymap.
        sc::Navigation nav;
        QCOMPARE(nav.locked,true); QCOMPARE(nav.sync,false);
        sc::Camera c;
        c.distance=c.fittedDistance=18.388f;
        c.pitch=c.yaw=0;
        c.pan({50,25},{1050,608});
        QVERIFY(std::abs(c.target.x()+1.2609f)<0.001f);
        QVERIFY(std::abs(c.target.z()-0.6304f)<0.001f);
        c.dolly(18.388f,304,329,nav.invertedDolly);
        QVERIFY(std::abs(c.distance-21.3635f)<0.001f);
        c.zoom(1);
        QVERIFY(std::abs(c.distance-17.8029f)<0.001f);
        c.yaw=qRadiansToDegrees(std::atan2(0.8188f,0.3617f));
        c.pitch=qRadiansToDegrees(std::asin(0.4458f));
        c.orbit({50,25},nav.sensitivity);
        QVERIFY((c.backward()-QVector3D(.5801f,-.5569f,.5944f)).length()<0.001f);
    }
    void connectedShape() {
        // Two lobes joined by a thin wrist. Exact shared coordinates include a seam.
        sc::Model m;
        constexpr int rings=25, sides=28;
        for(int i=0;i<rings;++i) {
            float radius=.18f+.82f*std::min(1.f,std::abs(i-9)/4.f);
            for(int j=0;j<sides;++j) {
                float angle=2*std::numbers::pi_v<float>*j/sides;
                m.vertices.push_back({{radius*std::cos(angle),radius*std::sin(angle),i*.18f},{},{}});
            }
        }
        for(int i=0;i<rings-1;++i) for(int j=0;j<sides;++j) {
            unsigned a=i*sides+j, b=i*sides+(j+1)%sides;
            m.triangles.insert(m.triangles.end(),{a,b,a+sides,b,b+sides,a+sides});
        }
        m.minimum={-1,-1,0}; m.maximum={1,1,(rings-1)*.18f};
        m.parts.emplace_back().triangleIndexCount=m.triangles.size();
        sc::MeshSelection selection(m);
        int seed=2*sides*2;
        auto region=selection.region(seed);
        QCOMPARE(region.faces.size(),m.triangles.size()/3);
        QVERIFY(region.suggested>100);
        QVERIFY(region.suggested<int(region.faces.size())/2);
        QVERIFY(std::none_of(region.faces.begin(),region.faces.begin()+region.suggested,
            [](int face){return face/(2*sides)>13;}));
        // Pick the nearer of two overlapping disconnected triangles.
        sc::Model stacked;
        for(float z:{0.f,1.f}) for(auto xy:{QPointF(-1,-1),QPointF(1,-1),QPointF(0,1)})
            stacked.vertices.push_back({{float(xy.x()),float(xy.y()),z},{},{}});
        stacked.minimum={-1,-1,0}; stacked.maximum={1,1,1}; stacked.triangles={0,1,2,3,4,5};
        stacked.parts.emplace_back().triangleIndexCount=6;
        sc::MeshSelection layers(stacked);
        QCOMPARE(layers.pick({0,0,4},{0,0,-1}),1);
        QCOMPARE(layers.region(1).suggested,1);
        QCOMPARE(layers.pick({3,0,4},{0,0,-1}),-1);
    }
    void selectionFromSixSides() {
        const auto mesh=sc::readModel(":/models/Grabensoldat.stl");
        sc::MeshSelection index(*mesh);
        sc::Camera c;
        const auto center=(mesh->minimum+mesh->maximum)*.5f;
        const auto half=(mesh->maximum-mesh->minimum)*.5f;
        float scale=1/std::max({half.x(),half.y(),half.z()});
        const float aspect=802.f/759;
        c.frame(*mesh,center,scale,aspect);
        auto hit=[&](int x,int y){
            auto dir=-c.backward()+c.tangent(aspect)*(c.right()*((2.f*(x-65)/802-1)*aspect)+c.up()*(1-2.f*(y-106)/759));
            return index.pick(c.backward()*c.distance,dir.normalized());
        };
        auto headSeed=hit(433,266),plateSeed=hit(380,292);
        QVERIFY(headSeed>=0 && plateSeed>=0);
        auto head=index.region(headSeed);
        auto shell=head.suggested;
        index.extend(head,headSeed);
        int whole=head.step(shell,1);
        QVERIFY(whole>shell); QCOMPARE(head.step(whole,-1),shell);
        auto plate=index.region(plateSeed);
        auto selectedHead=index.checkedFaces(head,whole),selectedPlate=index.checkedFaces(plate,plate.suggested);
        for (const auto &faces : {selectedHead, selectedPlate}) {
            for (auto fill : {sc::CutFill::Open, sc::CutFill::Follow, sc::CutFill::Flat}) {
                const auto cut=sc::cutSelection(*mesh,faces,fill);
                QCOMPARE(cut.model->parts.size(),mesh->parts.size()+1);
                QVERIFY(cut.detached >= 0);
                const auto &detached=cut.model->parts.at(cut.detached);
                QVERIFY(detached.triangleIndexCount >= faces.size()*3);
                // Both outputs retain the exact original surface, including normals
                // on duplicated vertices along the mask and armour creases.
                std::vector<bool> removed(mesh->triangles.size()/3,false);
                for(int face:faces) removed.at(face)=true;
                size_t cursor[2]{0,cut.model->parts.front().triangleIndexCount};
                for(size_t f=0;f<removed.size();++f) {
                    auto &next=cursor[removed[f]];
                    for(int corner=0;corner<3;++corner) {
                        const auto &before=mesh->vertices.at(mesh->triangles[3*f+corner]);
                        const auto &after=cut.model->vertices.at(cut.model->triangles.at(next++));
                        QCOMPARE(after.position,before.position);
                        QCOMPARE(after.normal,before.normal);
                    }
                }
                const QVector3D delta(3,-7,5);
                const auto moved=sc::movePart(*cut.model,cut.detached,delta);
                QCOMPARE(moved->parts.front().positions, cut.model->parts.front().positions);
                QCOMPARE(moved->parts.at(cut.detached).positions.front(),detached.positions.front()+delta);
            }
        }
        sc::SelectionOptions modeOptions;
        modeOptions.mode=sc::DetectionMode::Island;
        auto entire=index.region(plateSeed,modeOptions);
        QCOMPARE(entire.suggested,int(entire.faces.size()));
        index.extend(entire,plateSeed,modeOptions); QCOMPARE(entire.suggested,int(entire.faces.size()));
        modeOptions.mode=sc::DetectionMode::Plates;
        auto planar=index.region(plateSeed,modeOptions);
        QCOMPARE(planar.suggested,plate.suggested);
        modeOptions.mode=sc::DetectionMode::Bottlenecks;
        auto narrow=index.region(plateSeed,modeOptions);
        QVERIFY(narrow.suggested>0 && narrow.suggested!=entire.suggested);
        modeOptions.mode=sc::DetectionMode::Concavities;
        auto seams=index.region(plateSeed,modeOptions);
        QVERIFY(seams.suggested>0 && seams.suggested<entire.suggested && seams.suggested!=narrow.suggested);
        QVERIFY(std::ranges::find(selectedHead,hit(431,320))!=selectedHead.end());
        QVERIFY(std::ranges::find(selectedPlate,hit(405,280))!=selectedPlate.end());
        QVERIFY(std::ranges::find(selectedHead,plateSeed)==selectedHead.end());
        QVERIFY(std::ranges::find(selectedPlate,headSeed)==selectedPlate.end());
        for(auto collar:{QPoint(434,327),QPoint(425,323),QPoint(454,329)})
            QVERIFY(std::ranges::find(selectedHead,hit(collar.x(),collar.y()))==selectedHead.end());
        const auto expanded=index.checkedFaces(plate,plate.step(plate.suggested,1));
        const int cloak=hit(368,397);
        QVERIFY(std::ranges::find(expanded,cloak)!=expanded.end());
        auto candidate=index.removalRegion(expanded,cloak,plateSeed,plate);
        QVERIFY(candidate.step(candidate.suggested,1)>candidate.suggested);
        int smaller=candidate.step(candidate.suggested,-1);
        QVERIFY(smaller<candidate.suggested);
        QCOMPARE(candidate.step(smaller,1),candidate.suggested);
        auto removed=candidate.faces; removed.resize(candidate.suggested);
        QVERIFY(removed.size()>1);
        QVERIFY(std::ranges::find(removed,cloak)!=removed.end());
        std::sort(removed.begin(),removed.end());
        for(int f:selectedPlate) QVERIFY(!std::binary_search(removed.begin(),removed.end(),f));
        QVERIFY(index.removalRegion(expanded,headSeed,plateSeed,plate).faces.empty());
        std::array<std::vector<int>,2> parts{selectedHead,selectedPlate};
        // Render the actual selected triangles in isolation so the torso can't
        // hide spill or missing rear faces during inspection.
        const int tile=186;
        QImage sheet(6*tile,2*(tile+24),QImage::Format_RGB32); sheet.fill(QColor("#242629"));
        QPainter painter(&sheet);
        const QStringList views{"Vorne","Hinten","Links","Rechts","Oben","Unten"};
        const std::array<QVector3D,6> dirs{{{0,-1,0},{0,1,0},{-1,0,0},{1,0,0},{0,0,1},{0,0,-1}}};
        for(int part=0;part<2;++part) {
            auto &triangles=parts[part];
            auto point=[&](int f,int k){return mesh->vertices[mesh->triangles[3*f+k]].position;};
            QVector3D low=point(triangles.front(),0),high=low;
            for(int f:triangles) for(int k=0;k<3;++k) for(int axis=0;axis<3;++axis) {
                float x=point(f,k)[axis]; low[axis]=std::min(low[axis],x); high[axis]=std::max(high[axis],x);
            }
            if(part==0) {
                QVERIFY(low.z()>.288f && low.z()<.325f && high.z()>.48f);
                QVERIFY(low.x()>-.17f && high.x()<.06f);
            } else {
                QVERIFY(high.z()>.40f && low.z()<.20f && low.z()>.13f);
            }
            float zoom=(tile-20)/(high-low).length();
            for(int side=0;side<6;++side) {
                auto dir=dirs[side];
                auto up=side<4?QVector3D(0,0,1):QVector3D(0,1,0);
                auto right=QVector3D::crossProduct(up,dir);
                std::vector<std::pair<float,int>> order;
                for(int f:triangles) order.emplace_back(QVector3D::dotProduct(point(f,0)+point(f,1)+point(f,2),dir),f);
                std::sort(order.begin(),order.end());
                painter.save();
                painter.translate(side*tile+tile/2,part*(tile+24)+tile/2);
                int front=0;
                for(auto [depth,f]:order) {
                    QPolygonF polygon;
                    for(int k=0;k<3;++k) {
                        auto p=(point(f,k)-(high+low)*.5f)*zoom;
                        polygon<<QPointF(QVector3D::dotProduct(p,right),-QVector3D::dotProduct(p,up));
                    }
                    auto normal=QVector3D::normal(point(f,0),point(f,1),point(f,2));
                    float facing=QVector3D::dotProduct(normal,dir);
                    if(facing>.15f) ++front;
                    float shade=.55f+.43f*std::abs(facing);
                    QColor color=QColor::fromRgbF(shade,shade*.79f,shade*.14f);
                    painter.setPen(QPen(color,.6)); painter.setBrush(color); painter.drawPolygon(polygon);
                }
                QVERIFY2(front>5,qPrintable(views[side]));
                painter.restore(); painter.setPen(Qt::white);
                painter.drawText(QRect(side*tile,part*(tile+24)+tile,tile,22),Qt::AlignCenter,
                                 (part==0?"Kopf · ":"Platte · ")+views[side]);
            }
        }
        painter.end();
        auto dir=qEnvironmentVariable("SIMPLECUT_CAPTURE_DIR");
        if(!dir.isEmpty()) QVERIFY(sheet.save(QDir(dir).filePath("auswahl-sechs-seiten.png")));
    }
    void cutKeepsUncutObjPolygons() {
        sc::Part sheet;
        sheet.name="Faltblech";
        sheet.positions={{0,0,0},{1,0,0},{1,1,0},{0,1,0},
                         {0,0,0},{0,1,0},{0,1,1},{0,0,1}};
        sheet.normals.assign(4,QVector3D(0,0,1));
        sheet.normals.insert(sheet.normals.end(),4,QVector3D(1,0,0));
        sheet.faceSizes={4,4}; sheet.corners={0,1,2,3,4,5,6,7};
        sc::Model source;
        sc::appendPart(source,std::move(sheet),{0,1,2,0,2,3,4,5,6,4,6,7});
        auto cut=sc::cutSelection(source,std::array{3},sc::CutFill::Open);
        const auto &rest=cut.model->parts.front();
        QCOMPARE(rest.faceSizes,(std::vector<uint32_t>{4,3}));
        QCOMPARE(rest.positions[rest.corners[0]],rest.positions[rest.corners[4]]);
        QCOMPARE(rest.normals[rest.corners[0]],QVector3D(0,0,1));
        QCOMPARE(rest.normals[rest.corners[4]],QVector3D(1,0,0));
        QTemporaryDir dir;
        QString path=dir.filePath("Schnitt.obj");
        sc::writeModel(*cut.model,path);
        auto reopened=sc::readModel(path);
        QCOMPARE(reopened->parts.front().faceSizes,rest.faceSizes);
    }

    void deleteFacesAndWholeParts() {
        sc::Part tetra;
        tetra.name="Body";
        tetra.positions={{0,0,0},{1,0,0},{0,1,0},{0,0,1}};
        tetra.corners={0,2,1,0,1,3,1,2,3,2,0,3}; tetra.faceSizes.assign(4,3);
        sc::Model source;
        for(QString name:{"Body","Plate","Base"}) {
            tetra.name=name; sc::appendPart(source,tetra,tetra.corners);
        }
        for(auto fill:{sc::CutFill::Open,sc::CutFill::Follow,sc::CutFill::Flat}) {
            // One face of Body and every face of Plate. Base shares their coordinates.
            auto rest=sc::deleteSelection(source,std::array{0,4,5,6,7},fill);
            QCOMPARE(rest->parts.size(),2U);
            QCOMPARE(rest->parts[0].name,"Body");
            QCOMPARE(rest->parts[0].triangleIndexCount,fill==sc::CutFill::Open?9U:12U);
            QCOMPARE(rest->parts[1].name,"Base");
            QCOMPARE(rest->parts[1].positions,source.parts[2].positions);
            QCOMPARE(rest->parts[1].corners,source.parts[2].corners);
        }
        auto rest=sc::deleteObject(source,1);
        QCOMPARE(rest->parts.size(),2U);
        QCOMPARE(rest->parts[1].name,"Base");
        rest=sc::deleteObject(*rest,0);
        auto empty=sc::deleteSelection(*rest,std::array{0,1,2,3},sc::CutFill::Follow);
        QVERIFY(empty->parts.empty() && empty->triangles.empty() && empty->vertices.empty());
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,sc::deleteObject(*rest,1));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,sc::deleteSelection(*rest,std::array{-1},sc::CutFill::Open));
    }

    void pickDeleteAndRestoreInEveryPane() {
        QTemporaryDir dir;
        const auto path=dir.filePath("Target.obj");
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("o Shoulder\nv -1 -1 -1\nv 1 -1 -1\nv 0 1 -1\nv 0 0 1\n"
                   "f 1 3 2\nf 1 2 4\nf 2 3 4\nf 3 1 4\n");
        file.close();
        sc::Window window; window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window)); window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *view=window.findChild<sc::Viewport*>();
        auto *objects=window.findChild<QListWidget*>("objects");
        window.openPath(path); QTRY_COMPARE(objects->count(),1);
        const QString name=objects->item(0)->text();
        auto *remove=window.findChild<QToolButton*>("deleteTool");
        remove->click();
        auto *apply=window.findChild<QPushButton*>("executeDelete");
        auto *target=window.findChild<QPushButton*>("deleteTarget");
        auto *modes=window.findChild<sc::PreviewChoices*>("deleteMode");
        QVERIFY(!apply->isEnabled()); modes->group->button(1)->click();
        QCOMPARE(target->text(),"Select Object");
        QVERIFY(!apply->isEnabled());
        QSignalSpy errors(view,&sc::Viewport::graphicsError);
        target->click(); QVERIFY(view->isPickingObject());
        QTest::mouseClick(view,Qt::LeftButton,{},QPoint(view->width()-3,view->height()-3));
        QVERIFY(view->isPickingObject()); QVERIFY(view->confirmedFaces().empty());
        QTest::keyClick(view,Qt::Key_Escape); QVERIFY(!view->isPickingObject());
        for(int pane=-1;pane<4;++pane) {
            view->setQuad(pane>=0);
            const QPoint center=pane<0 ? view->rect().center() :
                QPoint((1+2*(pane%2))*view->width()/4,(1+2*(pane/2))*view->height()/4);
            const auto before=view->selectionBookmark();
            target->click(); QVERIFY(view->isPickingObject());
            QCOMPARE(view->cursor().shape(),Qt::BitmapCursor);
            QVERIFY(!apply->isEnabled());
            QTest::mouseMove(view,center);
            QCOMPARE(view->selectionBookmark(),before);
            QTest::mouseClick(view,Qt::LeftButton,{},center);
            QVERIFY(!view->isPickingObject());
            QCOMPARE(view->confirmedFaces().size(),4U);
            QCOMPARE(target->text(),name); QVERIFY(apply->isEnabled());
            QCOMPARE(objects->count(),1);
        }
        apply->click(); QTRY_COMPARE(objects->count(),0);
        QVERIFY(!apply->isEnabled() && !target->isEnabled());
        QCOMPARE(target->text(),"Select Object");
        QTest::keyClick(view,Qt::Key_Z,Qt::ControlModifier);
        QTRY_COMPARE(objects->count(),1);
        QCOMPARE(target->text(),name); QCOMPARE(view->confirmedFaces().size(),4U);
        QTest::keyClick(view,Qt::Key_Y,Qt::ControlModifier);
        QTRY_COMPARE(objects->count(),0);
        QVERIFY(view->confirmedFaces().empty()); QVERIFY(view->grabFramebuffer().size().isValid());
        QCOMPARE(errors.count(),0);
    }

    void deleteShoulderFromBody() {
        sc::Window window;
        window.findChild<QToolButton*>("propertiesToggle")->setChecked(false);
        window.resize(1440,896);
        window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.activateWindow(); QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *view=window.findChild<sc::Viewport*>();
        auto *objects=window.findChild<QListWidget*>("objects");
        window.openPath(":/models/Grabensoldat.stl");
        QTRY_COMPARE_WITH_TIMEOUT(objects->count(),1,20000);
        window.findChild<QToolButton*>("selectionTool")->click();
        auto model=sc::readModel(":/models/Grabensoldat.stl");
        const auto center=(model->maximum+model->minimum)*.5f;
        const auto half=(model->maximum-model->minimum)*.5f;
        const float scale=1.f/std::max({half.x(),half.y(),half.z()});
        // Locate the same shoulder face independently of window aspect ratio.
        sc::Camera reference;
        const float aspect=802.f/759.f;
        reference.frame(*model,center,scale,aspect);
        auto eye=reference.target+reference.backward()*reference.distance;
        auto ray=-reference.backward()+sc::Camera::tangent(aspect)*
            (reference.right()*((2*315.f/802-1)*aspect)+reference.up()*(1-2*186.f/759));
        sc::MeshSelection mesh(*model);
        const int face=mesh.pick(eye,ray.normalized());
        QVERIFY(face>=0);
        QVector3D point;
        for(int i=0;i<3;++i) point+=model->vertices[model->triangles[face*3+i]].position/3;
        sc::Camera camera;
        camera.frame(*model,center,scale,float(view->width())/view->height());
        sc::MoveGizmo projected(camera,view->rect(),(point-center)*scale,scale);
        QPoint plate=projected.origin.toPoint();
        QTest::mouseClick(view,Qt::LeftButton,{},plate);
        QVERIFY(view->canCut());
        const auto selection=view->selectionBookmark();
        auto *remove=window.findChild<QToolButton*>("deleteTool");
        auto *apply=window.findChild<QPushButton*>("executeDelete");
        remove->click();
        auto *panel=window.findChild<sc::PreviewPanel*>("deletePanel");
        QTRY_VERIFY(!panel->horizontalScrollBar()->isVisible());
        QTRY_VERIFY(!panel->verticalScrollBar()->isVisible());
        for(int mode:{0,1,2}) {
            auto *tile=window.findChild<QRadioButton*>(QString("deletePreview%1").arg(mode));
            QVERIFY(tile->isVisible()); tile->click(); QVERIFY(tile->isChecked());
            QVERIFY(apply->isEnabled());
            if(mode==0 && !qEnvironmentVariableIsEmpty("SIMPLECUT_CAPTURE_DIR")) {
                view->grabFramebuffer();
                QVERIFY(window.grab().save(QDir(qEnvironmentVariable("SIMPLECUT_CAPTURE_DIR")).filePath("delete-faces.png")));
            }
            apply->click(); QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled(),20000);
            QCOMPARE(objects->count(),1); QVERIFY(view->confirmedFaces().empty());
            QVERIFY(!apply->isEnabled());
            QTest::keyClick(view,Qt::Key_Z,Qt::ControlModifier); QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled(),20000);
            QCOMPARE(view->selectionBookmark(),selection);
        }
        window.findChild<QToolButton*>("cutTool")->click();
        window.findChild<QPushButton*>("executeCut")->click();
        QTRY_COMPARE_WITH_TIMEOUT(objects->count(),2,20000);
        auto plateName=objects->item(1)->text();
        auto bodyName=objects->item(0)->text();
        view->selectObject(0); remove->click();
        window.findChild<sc::PreviewChoices*>("deleteMode")->group->button(1)->click();
        auto *target=window.findChild<QPushButton*>("deleteTarget");
        QCOMPARE(target->text(),bodyName);
        target->click();
        QVERIFY(!view->childAt(plate) || view->childAt(plate)->testAttribute(Qt::WA_TransparentForMouseEvents));
        QTest::mouseMove(view,plate+QPoint(3,2));
        QTest::mouseMove(view,plate);
        QCOMPARE(objects->currentRow(),0);
        if(!qEnvironmentVariableIsEmpty("SIMPLECUT_CAPTURE_DIR")) {
            QTest::qWait(120);
            auto shot=window.grab();
            const auto cursor=view->cursor();
            QPainter p(&shot);
            p.drawPixmap(view->mapTo(&window,plate)-cursor.hotSpot(),cursor.pixmap()); p.end();
            QVERIFY(shot.save(QDir(qEnvironmentVariable("SIMPLECUT_CAPTURE_DIR")).filePath("delete-pick.png")));
        }
        QTest::mouseClick(view,Qt::LeftButton,{},plate);
        QCOMPARE(target->text(),plateName);
        QCOMPARE(objects->currentRow(),1);
        apply->click(); QTRY_COMPARE_WITH_TIMEOUT(objects->count(),1,20000);
        QCOMPARE(objects->item(0)->text(),bodyName);
        QTest::keyClick(view,Qt::Key_Z,Qt::ControlModifier); QTRY_COMPARE_WITH_TIMEOUT(objects->count(),2,20000);
        QCOMPARE(target->text(),plateName);
    }

    void nonPlanarCutStaysClosed() {
        sc::Model source;
        sc::Part part;
        part.positions={{-1,-1,.3f},{1,-1,-.3f},{1,1,.3f},{-1,1,-.3f},{0,0,2},{0,0,-2}};
        for(unsigned i=0;i<4;++i) {
            unsigned j=(i+1)%4;
            part.corners.insert(part.corners.end(),{i,j,4,j,i,5});
        }
        part.faceSizes.assign(8,3);
        const auto triangles=part.corners;
        sc::appendPart(source,std::move(part),triangles);
        for(auto mode:{sc::CutFill::Follow,sc::CutFill::Flat}) {
            auto result=sc::cutSelection(source,std::array{0,2,4,6},mode);
            for(const auto &side:result.model->parts) {
                using Point=std::array<float,3>;
                std::map<std::pair<Point,Point>,std::pair<int,int>> edges;
                int horizontal=0;
                for(size_t i=0;i<side.corners.size();i+=3) {
                    const auto a=side.positions.at(side.corners[i]);
                    const auto b=side.positions.at(side.corners[i+1]);
                    const auto c=side.positions.at(side.corners[i+2]);
                    QVERIFY(QVector3D::crossProduct(b-a,c-a).lengthSquared()>0);
                    if(i>=12 && a.z()==b.z() && a.z()==c.z()) ++horizontal;
                    for(int k=0;k<3;++k) {
                        auto v=side.positions[side.corners[i+k]],w=side.positions[side.corners[i+(k+1)%3]];
                        Point from{v.x(),v.y(),v.z()},to{w.x(),w.y(),w.z()};
                        auto &edge=edges[std::minmax(from,to)];
                        ++edge.first; edge.second+=(from<to?1:-1);
                    }
                }
                for(auto [key,counts]:edges) {
                    QCOMPARE(counts.first,2);
                    QCOMPARE(counts.second,0);
                }
                if(mode==sc::CutFill::Flat) QCOMPARE(horizontal,2);
            }
        }
    }

    void largeSelectionCuts() {
        const auto paths=qEnvironmentVariable("SIMPLECUT_TEST_LARGE_MODELS").split(QDir::listSeparator(),Qt::SkipEmptyParts);
        if(paths.isEmpty()) QSKIP("Set SIMPLECUT_TEST_LARGE_MODELS to single-object STL fixtures for the dense cut test.");
        for(const auto &path:paths) {
            auto source=sc::readModel(path);
            QCOMPARE(source->parts.size(),1U);
            sc::MeshSelection topology(*source);
            const int seed=topology.pick({.21f,-3,0},{0,1,0});
            QVERIFY(seed>=0);
            const auto region=topology.region(seed);
            const auto part=topology.checkedFaces(region,region.suggested);
            const size_t total=source->triangles.size()/3;
            std::vector<int> half;
            for(int f=0;f<int(total);++f) if(topology.faceCenter(f).z()>=0) half.push_back(f);
            for(const auto *selection:std::array<const std::vector<int>*,2>{&part,&half}) {
                const auto count=selection->size();
                QVERIFY(count>0 && count<total);
                std::vector<bool> selected(total);
                for(int id:*selection) selected.at(id)=true;
                for(auto fill:{sc::CutFill::Open,sc::CutFill::Follow,sc::CutFill::Flat}) {
                    auto cut=sc::cutSelection(*source,*selection,fill);
                    QCOMPARE(cut.detached,1);
                    const auto &out=*cut.model;
                    QCOMPARE(out.parts.size(),2U);
                    const auto second=out.parts[0].triangleIndexCount;
                    std::array<size_t,2> next{0,second};
                    // Every original face must appear once on the intended side,
                    // retaining its vertex order, coordinates, and split normals.
                    for(size_t f=0;f<total;++f) for(int k=0;k<3;++k) {
                        const auto &before=source->vertices.at(source->triangles.at(3*f+k));
                        const auto &after=out.vertices.at(out.triangles.at(next[selected[f]]++));
                        if(after.position!=before.position || after.normal!=before.normal)
                            QFAIL("Cut changed an original surface or assigned it to the wrong side");
                    }
                    const size_t capCorners=second-next[0];
                    QCOMPARE(capCorners,out.triangles.size()-next[1]);
                    if(fill==sc::CutFill::Open) { QCOMPARE(capCorners,0U); continue; }
                    QVERIFY(capCorners>0);
                    for(size_t i=0;i<capCorners;i+=3) {
                        std::array<QVector3D,3> triangle;
                        for(int k=0;k<3;++k) {
                            triangle[k]=out.vertices.at(out.triangles.at(next[0]+i+k)).position;
                            const auto mirror=out.vertices.at(out.triangles.at(next[1]+i+(3-k)%3)).position;
                            if(triangle[k]!=mirror) QFAIL("Opposing cut surfaces do not match");
                        }
                        if(QVector3D::crossProduct(triangle[1]-triangle[0],triangle[2]-triangle[0]).isNull())
                            QFAIL("Cut produced a zero-area triangle");
                    }
                }
            }
        }
    }

    void maskAfterShoulderCut() {
        auto source=sc::readModel(":/models/Grabensoldat.stl");
        auto topology=std::make_shared<sc::MeshSelection>(*source);
        sc::Viewport view;
        view.resize(802,759);
        view.setModel(source,topology);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        auto original=view.grabFramebuffer();
        view.setSelectionTool(true);
        QTest::mouseClick(&view,Qt::LeftButton,{},QPoint(315,186));
        auto faces=view.confirmedFaces();
        QVERIFY(!faces.empty());
        view.setSelectionTool(false);
        auto pixels=[&](QRect region) {
            const double scale=double(original.width())/view.width();
            return QRect((region.topLeft()*scale),(region.size()*scale));
        };
        const auto mask=pixels(QRect(371,169,28,40));
        const auto crop=pixels(QRect(263,103,208,235));
        QImage comparison(2*crop.width(),crop.height()+28,QImage::Format_RGB32);
        comparison.fill(QColor("#28292b"));
        QPainter painter(&comparison);
        painter.setPen(Qt::white);
        painter.drawText(8,19,"Original");
        painter.drawImage(0,28,original.copy(crop));
        for(auto mode:{sc::CutFill::Open,sc::CutFill::Follow,sc::CutFill::Flat}) {
            auto cut=sc::cutSelection(*source,faces,mode);
            auto rest=std::make_shared<sc::Model>();
            const auto &part=cut.model->parts.front();
            std::vector<uint32_t> indices(cut.model->triangles.begin(),cut.model->triangles.begin()+part.triangleIndexCount);
            sc::appendPart(*rest,part,indices);
            view.setModel(rest,std::make_shared<sc::MeshSelection>(*rest),true);
            auto after=view.grabFramebuffer();
            const auto beforeMask=original.copy(mask),afterMask=after.copy(mask);
            int changed=0;
            for(int y=0;y<mask.height();++y) for(int x=0;x<mask.width();++x) {
                auto a=beforeMask.pixelColor(x,y),b=afterMask.pixelColor(x,y);
                if(std::max({std::abs(a.red()-b.red()),std::abs(a.green()-b.green()),std::abs(a.blue()-b.blue())})>2) ++changed;
            }
            QVERIFY2(changed<=mask.width()*mask.height()/100,qPrintable(QString("Geänderte Maskenpixel: %1").arg(changed)));
            if(mode==sc::CutFill::Follow) {
                painter.drawText(crop.width()+8,19,"Restkörper nach Schulterschnitt");
                painter.drawImage(crop.width(),28,after.copy(crop));
            }
        }
        painter.end();
        auto dir=qEnvironmentVariable("SIMPLECUT_CAPTURE_DIR");
        if(!dir.isEmpty()) QVERIFY(comparison.save(QDir(dir).filePath("schulterschnitt-restkoerper.png")));
    }

    void denseOutlineKeepsEveryPaneSilhouette() {
        sc::Model mesh;
        sc::Part part;
        part.positions={{0,0,0},{1,0,0},{0,1,0},{0,0,1}};
        sc::appendPart(mesh,std::move(part),{0,1,2,0,2,3});
        sc::MeshSelection index(mesh);
        const std::array selected{0,1};
        const QVector4D front(2,0,2,1),side(-1,0,1,0);
        // A folded pair has four physical edges and one possible silhouette.
        // A second pane can see the crease even while the first cannot.
        const auto frontOnly=index.outline(selected,std::array{front});
        QCOMPARE(frontOnly.boundaryCount,4);
        QCOMPARE(frontOnly.edges.size(),4U);
        QCOMPARE(index.outline(selected,std::array{side}).edges.size(),5U);
        QCOMPARE(index.outline(selected,std::array{front,side}).edges.size(),5U);
    }

    void visibleAndOccludedCutLine() {
        // A rear rectangle extends horizontally behind a taller foreground
        // rectangle. The same straight top edge must switch styles mid-edge.
        sc::Camera camera;
        auto model=std::make_shared<sc::Model>();
        auto rectangle=[&](float left,float right,float halfHeight,float depth) {
            unsigned first=model->vertices.size();
            for(auto xy:{QPointF(left,-halfHeight),QPointF(right,-halfHeight),
                         QPointF(right,halfHeight),QPointF(left,halfHeight)}) {
                auto p=camera.right()*float(xy.x())+camera.up()*float(xy.y())+camera.backward()*depth;
                model->vertices.push_back({p,camera.backward(),{}});
                for(int a=0;a<3;++a) {
                    model->minimum[a]=std::min(p[a],model->minimum[a]);
                    model->maximum[a]=std::max(p[a],model->maximum[a]);
                }
            }
            for(unsigned i:{0,1,2,0,2,3}) model->triangles.push_back(first+i);
            for(unsigned i:{0,1,1,2,2,3,3,0}) model->edges.push_back(first+i);
            model->parts.emplace_back().triangleIndexCount=6;
        };
        rectangle(-1,1,.32f,0); rectangle(-.29f,.29f,.57f,.18f);
        auto topology=std::make_shared<sc::MeshSelection>(*model);
        QCOMPARE(topology->outline(std::array{0,1}).boundaryCount,4);
        sc::Viewport view;
        view.resize(640,480); view.setModel(model,topology); view.setSelectionTool(true);
        view.show(); QVERIFY(QTest::qWaitForWindowExposed(&view));
        auto center=(model->maximum+model->minimum)*.5f, half=(model->maximum-model->minimum)*.5f;
        float scale=1/std::max({half.x(),half.y(),half.z()});
        float aspect=float(view.width())/view.height();
        camera.frame(*model,center,scale,aspect);
        auto project=[&](float x,float y) {
            auto point=(camera.right()*x+camera.up()*y-center)*scale;
            auto ndc=(camera.projection(aspect)*camera.view()).map(point);
            return QPointF((ndc.x()+1)*view.width()/2,(1-ndc.y())*view.height()/2);
        };
        QTest::mouseMove(&view,project(-.7f,0).toPoint());
        auto image=view.grabFramebuffer();
        QVERIFY(!image.isNull());
        auto coverage=[&](float left,float right) {
            auto a=project(left,.32f)*image.devicePixelRatio(), b=project(right,.32f)*image.devicePixelRatio();
            int colored=0;
            for(int x=qCeil(a.x());x<=qFloor(b.x());++x) {
                for(int y=qRound(a.y())-2;y<=qRound(a.y())+2;++y) {
                    auto c=image.pixelColor(x,y);
                    if(c.green()>160 && c.blue()>180 && c.red()<60) { ++colored; break; }
                }
            }
            return colored/(b.x()-a.x());
        };
        QTRY_VERIFY((image=view.grabFramebuffer(),coverage(-.9f,-.45f)>.90f));
        auto through=coverage(-.20f,.20f);
        QVERIFY2(through>.32f && through<.82f,qPrintable(QString::number(through)));
        QTest::mouseClick(&view,Qt::LeftButton,{},project(-.7f,0).toPoint());
        image=view.grabFramebuffer();
        auto acceptedCoverage=coverage(-.9f,-.45f);
        QVERIFY(acceptedCoverage>.32f && acceptedCoverage<.82f);
        QTest::qWait(120);
        QVERIFY(view.grabFramebuffer()!=image);
    }
    void shoulderThroughBack() {
        auto model=sc::readModel(":/models/Grabensoldat.stl");
        auto index=std::make_shared<sc::MeshSelection>(*model);
        sc::Viewport view;
        view.resize(802,759); view.setModel(model,index);
        view.show(); QVERIFY(QTest::qWaitForWindowExposed(&view));
        view.setSelectionTool(true);
        QTest::mouseClick(&view,Qt::LeftButton,{},QPoint(380-65,292-106));
        QTest::mouseMove(&view,QPoint(4,4));
        QTest::keyClick(&view,Qt::Key_1,Qt::ControlModifier|Qt::KeypadModifier);
        QTest::qWait(300);
        auto selected=view.grabFramebuffer();
        const auto capture=qEnvironmentVariable("SIMPLECUT_CAPTURE_DIR");
        if(!capture.isEmpty()) selected.save(QDir(capture).filePath("schnittvorschau-rueckseite.png"));
        view.setSelectionTool(false);
        auto plain=view.grabFramebuffer();
        int throughSurface=0;
        // Look for contour over grey model surface well away from yellow fill.
        for(int y=8;y<plain.height()-8;++y) for(int x=8;x<plain.width()-8;++x) {
            auto c=selected.pixelColor(x,y);
            if(c.red()>55 || c.green()<170 || c.blue()<180 || plain.pixelColor(x,y).red()<105) continue;
            bool touchesYellow=false;
            for(int dy=-6;dy<=6 && !touchesYellow;dy+=2) for(int dx=-6;dx<=6;dx+=2) {
                auto near=selected.pixelColor(x+dx,y+dy);
                if(near.red()>145 && near.green()>105 && near.blue()<80) touchesYellow=true;
            }
            if(!touchesYellow) ++throughSurface;
        }
        QVERIFY2(throughSurface>30,qPrintable(QString::number(throughSurface)));
    }
    void objectEyesInEveryPane() {
        QTemporaryDir dir;
        QFile file(dir.filePath("Nested.obj"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        // The outer tetrahedron occludes the inner one from every camera.
        file.write("o Shell\nv -2 -2 -2\nv 2 -2 -2\nv 0 2 -2\nv 0 0 2\n"
                   "f 1 3 2\nf 1 2 4\nf 2 3 4\nf 3 1 4\n"
                   "o Core\nv -1 -1 -1\nv 1 -1 -1\nv 0 1 -1\nv 0 0 1\n"
                   "f 5 7 6\nf 5 6 8\nf 6 7 8\nf 7 5 8\n");
        file.close();
        sc::Window window; window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *view=window.findChild<sc::Viewport*>();
        auto *objects=window.findChild<QListWidget*>("objects");
        window.openPath(file.fileName()); QTRY_COMPARE(objects->count(),2);
        auto toggle=[&](int row) {
            auto r=objects->visualItemRect(objects->item(row));
            QTest::mouseClick(objects->viewport(),Qt::LeftButton,{},QPoint(r.right()-12,r.center().y()));
        };
        view->setTool(sc::EditTool::Delete);
        view->setWholeDeleteMode(true);
        auto pick=[&](int pane,int expected) {
            QPoint center=pane<0?view->rect().center():
                QPoint((1+2*(pane%2))*view->width()/4,(1+2*(pane/2))*view->height()/4);
            view->setObjectPicking(true);
            QTest::mouseClick(view,Qt::LeftButton,{},center);
            QCOMPARE(view->isPickingObject(),expected<0);
            if(expected>=0) QCOMPARE(view->deleteTarget(),expected);
            view->setObjectPicking(false);
        };
        pick(-1,0);
        toggle(0);
        QVERIFY(view->isObjectHidden(0));
        QVERIFY(view->confirmedFaces().empty());
        QCOMPARE(objects->count(),2);
        pick(-1,1);
        view->setQuad(true);
        for(int pane=0;pane<4;++pane) pick(pane,1);
        toggle(1);
        QVERIFY(view->isObjectHidden(1));
        for(int pane=0;pane<4;++pane) pick(pane,-1);
        const auto empty=view->grabFramebuffer();
        QVERIFY(!empty.isNull());
        sc::Appearance wire;
        wire.wireframe=true;
        view->setAppearance(wire);
        QCOMPARE(view->grabFramebuffer(),empty);
        toggle(1);
        auto coreWire=view->grabFramebuffer();
        for(int pane=0;pane<4;++pane) {
            QRect area((pane%2)*empty.width()/2,(pane/2)*empty.height()/2,empty.width()/2,empty.height()/2);
            QVERIFY(coreWire.copy(area)!=empty.copy(area));
        }
        toggle(1);
        QCOMPARE(view->grabFramebuffer(),empty);
        view->setAppearance({});
        toggle(0);
        auto shell=view->grabFramebuffer();
        for(int pane=0;pane<4;++pane) {
            QRect area((pane%2)*shell.width()/2,(pane/2)*shell.height()/2,shell.width()/2,shell.height()/2);
            QVERIFY(shell.copy(area)!=empty.copy(area));
            pick(pane,0);
        }
        // Delete the visible object. The hidden one moves to row zero.
        window.findChild<QToolButton*>("deleteTool")->click();
        window.findChild<sc::PreviewChoices*>("deleteMode")->group->button(1)->click();
        view->selectObject(0);
        window.findChild<QPushButton*>("executeDelete")->click();
        QTRY_COMPARE(objects->count(),1);
        QCOMPARE(objects->item(0)->text(),"Core");
        QVERIFY(view->isObjectHidden(0));
        window.activateWindow(); QVERIFY(QTest::qWaitForWindowActive(&window));
        QTest::keyClick(view,Qt::Key_Z,Qt::ControlModifier);
        QTRY_COMPARE(objects->count(),2);
        QVERIFY(!view->isObjectHidden(0) && view->isObjectHidden(1));
        toggle(1);
        QVERIFY(!view->isObjectHidden(1));
        QTest::keyClick(view,Qt::Key_Z,Qt::ControlModifier);
        QTRY_VERIFY(view->isObjectHidden(1));
        QTest::keyClick(view,Qt::Key_Y,Qt::ControlModifier);
        QTRY_VERIFY(!view->isObjectHidden(1));
    }
    void objectListScrollsWithMouseWheel() {
        QTemporaryDir temp;
        QFile file(temp.filePath("Viele Teile.obj"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        for(int i=0;i<90;++i) {
            file.write("o Teil_"+QByteArray::number(i)+"\n");
            file.write("v 0 0 0\nv 1 0 0\nv 0 1 0\nf -3 -2 -1\n");
        }
        file.close();
        sc::Window window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.openPath(file.fileName());
        auto *objects=window.findChild<QListWidget*>("objects");
        QTRY_COMPARE_WITH_TIMEOUT(objects->count(),90,10000);
        auto *bar=objects->verticalScrollBar();
        QVERIFY(bar->isVisible());
        auto *view=objects->viewport();
        QPoint pos=view->rect().center();
        QWheelEvent down(pos,view->mapToGlobal(pos),{},QPoint(0,-120),Qt::NoButton,
                         Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(view,&down);
        QVERIFY(bar->value()>0);
        QWheelEvent up(pos,view->mapToGlobal(pos),{},QPoint(0,120),Qt::NoButton,
                       Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(view,&up);
        QCOMPARE(bar->value(),0);
    }
    void deepHistoryAndBranching() {
        sc::DocumentHistory history;
        sc::DocumentState state{sc::GeometryPose(std::make_shared<sc::Model>()),{},{}};
        history.reset(state);
        for(int i=1;i<=5000;++i) {
            state.selection.object=i;
            history.push(state);
        }
        QCOMPARE(history.index(),4096);
        QCOMPARE(history.at(0).selection.object,904);
        history.seek(80);
        history.push(history.current());
        QCOMPARE(history.last(),4096);
        state.selection.object=6000;
        history.push(state);
        QCOMPARE(history.last(),81);
        QCOMPARE(history.current().selection.object,6000);
        history.reset(state);
        QCOMPARE(history.index(),0); QCOMPARE(history.last(),0);
    }
    void illustratedOptionsFitViewport() {
        sc::Window window; window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *view=window.findChild<sc::Viewport*>();
        auto *select=window.findChild<QToolButton*>("selectionTool");
        auto *settings=window.findChild<QToolButton*>("selectionSettings");
        auto *panel=window.findChild<sc::SelectionPanel*>();
        auto *method=window.findChild<sc::PreviewChoices*>("selectionMethod");
        auto *angles=window.findChild<sc::PreviewChoices*>("angleSnap");
        QTest::mouseClick(select,Qt::LeftButton);
        QTest::mouseClick(method->group->button(1),Qt::LeftButton);
        for(auto *choice:angles->group->buttons()) {
            QVERIFY(choice->isVisible()); QVERIFY(!choice->toolTip().isEmpty());
            QTest::mouseClick(choice,Qt::LeftButton); QVERIFY(choice->isChecked());
        }
        QTest::mouseClick(method->group->button(0),Qt::LeftButton);
        QTest::mouseClick(settings,Qt::LeftButton);
        auto *detection=panel->findChild<sc::PreviewChoices*>("detectionMode");
        for(auto *choice:detection->group->buttons()) {
            QVERIFY(!choice->toolTip().isEmpty()); QTest::mouseClick(choice,Qt::LeftButton);
            QCOMPARE(int(panel->options().mode),detection->group->id(choice));
        }
        int images=0;
        for(auto *label:panel->findChildren<QLabel*>()) if(!label->pixmap().isNull()) {
            QVERIFY(!label->toolTip().isEmpty()); ++images;
        }
        QCOMPARE(images,3);
        auto *flyout=window.findChild<sc::PreviewPanel*>("methodPanel");
        QVERIFY(flyout->isAncestorOf(panel) && flyout->isAncestorOf(settings));
        const auto capture=qEnvironmentVariable("SIMPLECUT_CAPTURE_DIR");
        if(!capture.isEmpty()) {
            panel->findChild<QPushButton*>("selectionReset")->click();
            QVERIFY(flyout->widget()->grab().save(QDir(capture).filePath("selection-settings.png")));
        }
        QCOMPARE(flyout->horizontalScrollBar()->maximum(),0);
        auto *splitter=window.findChild<QSplitter*>("workspaceSplitter");
        const auto sizes=splitter->sizes();
        splitter->setSizes({sizes[0]+30,sizes[1]-60,sizes[2]+30});
        QVERIFY(splitter->sizes()[0]>sizes[0] && splitter->sizes()[2]>sizes[2]);
        window.resize(window.minimumSize()); view->setQuad(true); QApplication::processEvents();
        QVERIFY(view->rect().contains(flyout->geometry()));
        auto *reset=panel->findChild<QPushButton*>("selectionReset");
        flyout->ensureWidgetVisible(reset,0,0); QApplication::processEvents();
        QVERIFY(flyout->viewport()->rect().contains(reset->mapTo(flyout->viewport(),reset->rect().center())));
        QTest::mouseClick(reset,Qt::LeftButton); QCOMPARE(panel->options().mode,sc::DetectionMode::Automatic);
        flyout->ensureWidgetVisible(settings,0,0); QApplication::processEvents();
        QTest::mouseClick(settings,Qt::LeftButton); QVERIFY(!panel->isVisible());
    }
    void lineHalfInEveryPane() {
        sc::Window window;
        window.resize(1180,820);
        window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.activateWindow(); QVERIFY(QTest::qWaitForWindowActive(&window));
        window.openPath(":/models/Grabensoldat.stl");
        auto *view=window.findChild<sc::Viewport*>();
        QTRY_COMPARE_WITH_TIMEOUT(window.findChild<QListWidget*>("objects")->count(),1,20000);
        QTest::mouseClick(window.findChild<QToolButton*>("selectionTool"),Qt::LeftButton);
        auto *method=window.findChild<sc::PreviewChoices*>("selectionMethod");
        QTest::mouseClick(method->group->button(1),Qt::LeftButton);
        auto *snap=window.findChild<sc::PreviewChoices*>("angleSnap");
        QVERIFY(snap->isVisible()); QCOMPARE(snap->group->checkedId(),15);
        auto model=sc::readModel(":/models/Grabensoldat.stl");
        const int triangles=int(model->triangles.size()/3);
        auto drag=[&](QPoint a,QPoint b) {
            QTest::mousePress(view,Qt::LeftButton,{},a);
            QTest::mouseMove(view,b);
            QTest::mouseRelease(view,Qt::LeftButton,{},b);
        };
        const QString capture=qEnvironmentVariable("SIMPLECUT_CAPTURE_DIR");
        for(int field=-1;field<4;++field) {
            view->setQuad(field>=0);
            int w=view->width(),h=view->height();
            QRect pane=field<0 ? view->rect() : QRect(field%2*w/2,field/2*h/2,w/2,h/2);
            QPoint mid=pane.center();
            QPoint a(pane.left()+12,mid.y()+12),b(pane.right()-12,mid.y()-12);
            QPoint upper(pane.right()-26,pane.top()+50),lower(pane.right()-26,pane.bottom()-40);
            auto before=view->confirmedFaces();
            drag(a,b);
            QTest::mouseMove(view,upper);
            QCOMPARE(view->confirmedFaces(),before);
            if(!capture.isEmpty() && (field<0 || field==3)) {
                QTest::qWait(100);
                QVERIFY(window.grab().save(QDir(capture).filePath(field<0 ? "line-half.png" : "line-half-quad.png")));
            }
            QTest::mouseClick(view,Qt::LeftButton,{},upper);
            auto upperFaces=view->confirmedFaces();
            QVERIFY(!upperFaces.empty() && int(upperFaces.size())<triangles);
            drag(a,b); QTest::keyClick(view,Qt::Key_Escape);
            QCOMPARE(view->confirmedFaces(),upperFaces);
            drag(a,b); QTest::mouseClick(view,Qt::LeftButton,{},lower);
            auto lowerFaces=view->confirmedFaces();
            QCOMPARE(int(upperFaces.size()+lowerFaces.size()),triangles);
            std::vector<int> overlap;
            std::ranges::set_intersection(upperFaces,lowerFaces,std::back_inserter(overlap));
            QVERIFY(overlap.empty());
            QTest::keyClick(view,Qt::Key_Z,Qt::ControlModifier);
            QCOMPARE(view->confirmedFaces(),upperFaces);
            QTest::keyClick(view,Qt::Key_Y,Qt::ControlModifier);
            QCOMPARE(view->confirmedFaces(),lowerFaces);
            drag(a,b);
            // Move the white center handle downward. This changes the upper half.
            drag(mid,mid+QPoint(0,25));
            QTest::mouseClick(view,Qt::LeftButton,{},upper);
            QVERIFY(view->confirmedFaces().size()>upperFaces.size());
        }
    }
    void planeAxesAndSnap() {
        sc::Window window;
        window.resize(1180,820); window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.openPath(":/models/Grabensoldat.stl");
        QTRY_COMPARE_WITH_TIMEOUT(window.findChild<QListWidget*>("objects")->count(),1,20000);
        auto *view=window.findChild<sc::Viewport*>();
        auto model=sc::readModel(":/models/Grabensoldat.stl");
        const int count=int(model->triangles.size()/3);
        // The duplicate is coincident, so a visibility filter or a scene-wide
        // plane test would silently select the wrong faces.
        auto duplicate=model->parts.front();
        duplicate.name="Second object";
        sc::appendPart(*model,std::move(duplicate),std::vector<uint32_t>(model->triangles));
        auto topology=std::make_shared<sc::MeshSelection>(*model);
        view->setModel(model,topology); view->selectObject(0);
        QTest::mouseClick(window.findChild<QToolButton*>("selectionTool"),Qt::LeftButton);
        QTest::mouseClick(window.findChild<sc::PreviewChoices*>("selectionMethod")->group->button(1),Qt::LeftButton);
        auto *snap=window.findChild<sc::PreviewChoices*>("angleSnap");
        const auto rect=view->rect();
        const auto center=(model->minimum+model->maximum)*.5f;
        const auto half=(model->maximum-model->minimum)*.5f;
        const float norm=1/std::max({half.x(),half.y(),half.z()});
        const float aspect=float(rect.width())/rect.height();
        sc::Camera cam; cam.frame(*model,center,norm,aspect);
        const float perPixel=2*sc::Camera::tangent(aspect)*cam.distance/rect.height();
        QPoint mid(rect.width()/2,rect.height()/2);
        auto atDepth=[&](QPoint pos) {
            return perPixel*(cam.right()*(pos.x()-rect.width()*.5f)+cam.up()*(rect.height()*.5f-pos.y()));
        };
        const auto origin=atDepth(mid);
        const auto sight=(origin-cam.backward()*cam.distance).normalized();
        const auto normal=QVector3D::crossProduct(cam.right(),sight).normalized();
        sc::MoveGizmo arrows(cam,rect,origin,1,sc::HandleShape::PlaneArrow);
        sc::MoveGizmo rings(cam,rect,origin,1,sc::HandleShape::Ring,.62f);
        auto drag=[&](QPoint a,QPoint b){
            QTest::mousePress(view,Qt::LeftButton,{},a); QTest::mouseMove(view,b);
            QTest::mouseRelease(view,Qt::LeftButton,{},b);
        };
        auto begin=[&]{drag(mid-QPoint(200,0),mid+QPoint(200,0));};
        auto check=[&](QVector3D point,QVector3D expectedNormal){
            const QPoint click(rect.right()-10,rect.top()+50);
            QTest::mouseClick(view,Qt::LeftButton,{},click);
            const bool positive=QVector3D::dotProduct(atDepth(click)-point,expectedNormal)>=0;
            const auto &selected=view->confirmedFaces();
            QVERIFY(!selected.empty()); QVERIFY(selected.back()<count);
            for(int id=0;id<count;++id) {
                const float d=QVector3D::dotProduct(topology->faceCenter(id)-point,expectedNormal);
                if(std::abs(d)>2e-5f)
                    QCOMPARE(std::binary_search(selected.begin(),selected.end(),id),(d>=0)==positive);
            }
        };
        for(int axis=0;axis<3;++axis) {
            begin();
            auto tip=arrows.tips[axis].toPoint();
            auto delta=((arrows.tips[axis]-arrows.origin)*.45f).toPoint();
            drag(tip,tip+delta);
            QVector3D moved=origin; moved[axis]+=arrows.displacement(axis,delta);
            check(moved,normal);
        }
        for(int increment:{0,15,45,90}) for(int axis=0;axis<3;++axis) {
            QTest::mouseClick(snap->group->button(increment),Qt::LeftButton); begin();
            QPoint start,end;
            for(int dy=-55;dy<=55 && start.isNull();dy+=2)
                for(int dx=-55;dx<=55 && start.isNull();dx+=2) {
                    QPoint pos=mid+QPoint(dx,dy);
                    if(rings.hit(pos)!=axis || QLineF(mid,pos).length()<12) continue;
                    if(std::ranges::any_of(arrows.tips,[&](auto tip){return QLineF(pos,tip).length()<10;})) continue;
                    const QPoint target=pos+QPoint(43,29);
                    const float degrees=std::abs(rings.rotationDegrees(axis,pos,target));
                    if(degrees>50 && degrees<125) {start=pos;end=target;}
                }
            QVERIFY(!start.isNull());
            float degrees=rings.rotationDegrees(axis,start,end);
            if(increment) degrees=increment*std::round(degrees/increment);
            drag(start,end);
            QVector3D direction; direction[axis]=1;
            auto expected=QQuaternion::fromAxisAndAngle(direction,degrees).rotatedVector(normal);
            auto dir=qEnvironmentVariable("SIMPLECUT_CAPTURE_DIR");
            if(!dir.isEmpty() && increment==15 && axis==0) {
                QTest::mouseMove(view,QPoint(rect.right()-10,rect.top()+50));
                QTest::qWait(50);
                QVERIFY(window.grab().save(QDir(dir).filePath("line-half-rotated.png")));
            }
            check(origin,expected);
        }
    }
    void loadingIndicator() {
        sc::Window window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTemporaryDir dir;
        QFile shortFile(dir.filePath("Kurz.obj"));
        QVERIFY(shortFile.open(QIODevice::WriteOnly));
        shortFile.write("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"); shortFile.close();
        auto *overlay=window.findChild<QWidget*>("loadingOverlay");
        auto *view=window.findChild<sc::Viewport*>();
        auto *objects=window.findChild<QListWidget*>("objects");
        window.openPath(shortFile.fileName());
        QVERIFY(!overlay->isVisible());
        QTRY_COMPARE(objects->count(),1);
        QTest::qWait(380);
        QVERIFY(!overlay->isVisible());
        // Optional full-size assets are supplied locally, never copied into the repository.
        int index=0;
        for(const auto &path:qEnvironmentVariable("SIMPLECUT_TEST_LARGE_MODELS").split(QDir::listSeparator(),Qt::SkipEmptyParts)) {
            const auto name=QFileInfo(path).fileName();
            view->setQuad(index++%2!=0);
            QElapsedTimer clock; clock.start();
            int visibleTicks=0;
            QTimer heartbeat;
            connect(&heartbeat,&QTimer::timeout,&window,[&]{if(overlay->isVisible()) ++visibleTicks;});
            heartbeat.start(100);
            window.openPath(path);
            QTRY_VERIFY_WITH_TIMEOUT(overlay->isVisible(),2000);
            QCOMPARE(overlay->geometry(),view->rect());
            QVERIFY(overlay->accessibleDescription().contains(name));
            QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled() && !overlay->isVisible(),240000);
            QCOMPARE(objects->item(0)->text(),QFileInfo(path).completeBaseName());
            auto image=view->grabFramebuffer();
            QVERIFY(!image.isNull());
            int surface=0;
            for(int y=0;y<image.height();y+=5) for(int x=0;x<image.width();x+=5)
                if(image.pixelColor(x,y).red()>120) ++surface;
            QVERIFY(surface>30);
            QVERIFY(visibleTicks>=2);
            qInfo().noquote()<<name<<clock.elapsed()<<"ms vom Öffnen bis zur gerenderten Ansicht,"<<visibleTicks<<"aktive UI-Takte";

            verifyDenseSelection(view,image,name);
            QVERIFY(view->canCut());
            auto *cutTool=window.findChild<QToolButton*>("cutTool");
            QTest::mouseClick(cutTool,Qt::LeftButton);
            auto *separate=window.findChild<QPushButton*>("executeCut");
            QVERIFY(separate->isEnabled());
            QTest::mouseClick(separate,Qt::LeftButton);
            QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled() && objects->count()==2,240000);
            QVERIFY(objects->currentRow()>=0);
            QVERIFY(!view->grabFramebuffer().isNull());
            QTest::mouseClick(cutTool,Qt::LeftButton);
        }
    }
    void transformedObjectExport() {
        auto base=std::make_shared<sc::Model>();
        sc::Part part;
        part.name="Panzer";
        part.positions={{2,0,1},{4,1,1},{2,2,3}};
        const auto faceNormal=QVector3D::normal(part.positions[0],part.positions[1],part.positions[2]);
        part.normals.assign(3,faceNormal);
        part.faceSizes={3}; part.corners={0,1,2};
        sc::appendPart(*base,part,{0,1,2});
        part.name="Koerper";
        sc::appendPart(*base,part,{0,1,2});

        sc::GeometryPose pose(base);
        auto &delta=pose.transforms[0];
        const QVector3D pivot(3,1,2);
        delta.rotation=QQuaternion::fromAxisAndAngle({0,0,1},90);
        delta.matrix.translate(pivot);
        delta.matrix.scale(2,3,.75f);
        delta.matrix.rotate(delta.rotation);
        delta.matrix.translate(-pivot);
        auto object=pose.materialize();
        const auto &changed=object->parts[0];
        QCOMPARE(object->parts[1].positions,base->parts[1].positions);
        QCOMPARE(changed.orientation,delta.rotation);
        for(size_t i=0;i<3;++i) {
            const auto v=part.positions[i]-pivot;
            const auto expected=pivot+QVector3D(-2*v.y(),3*v.x(),.75f*v.z());
            QVERIFY((changed.positions[i]-expected).length()<1e-5f);
        }
        const auto normal=QVector3D::normal(changed.positions[0],changed.positions[1],changed.positions[2]);
        QVERIFY((normal-changed.normals[0]).length()<1e-5f);
        QTemporaryDir dir;
        for(auto ext:{"obj","stl"}) {
            const auto path=dir.filePath(QString("Transformiert.")+ext);
            sc::writeModel(*object,path);
            auto saved=sc::readModel(path);
            QCOMPARE(saved->triangles.size(),6U);
            for(const auto &v:changed.positions)
                QVERIFY(std::ranges::any_of(saved->vertices,[v](auto &point){return (point.position-v).length()<1e-5f;}));
        }
    }
    void splitAndMoveObjects() {
        sc::Window window;
        window.findChild<QToolButton*>("propertiesToggle")->setChecked(false);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        window.openPath(":/models/Grabensoldat.stl");
        auto *view=window.findChild<sc::Viewport*>();
        auto *objects=window.findChild<QListWidget*>("objects");
        QTRY_COMPARE_WITH_TIMEOUT(objects->count(),1,20000);
        auto click=[&](QString id) { QTest::mouseClick(window.findChild<QToolButton*>(id),Qt::LeftButton); };
        click("selectionTool");
        QPoint plate(view->width()*315/802,view->height()*186/759);
        QTest::mouseClick(view,Qt::LeftButton,Qt::NoModifier,plate);
        QVERIFY(view->canCut());
        auto original=sc::readModel(":/models/Grabensoldat.stl");
        const auto beforeCut=view->selectionBookmark();
        auto split=sc::cutSelection(*original,view->confirmedFaces(),sc::CutFill::Follow);
        click("cutTool");
        auto *apply=window.findChild<QPushButton*>("executeCut");
        QVERIFY(apply->isVisible() && apply->isEnabled());
        for(int i:{0,2,1}) {
            auto *tile=window.findChild<QRadioButton*>(QString("cutPreview%1").arg(i));
            QVERIFY(tile && tile->isVisible() && !tile->toolTip().isEmpty());
            QTest::mouseClick(tile,Qt::LeftButton,{},QPoint(30,25));
            QVERIFY(tile->isChecked());
            for(int j=0;j<3;++j)
                QCOMPARE(window.findChild<QRadioButton*>(QString("cutPreview%1").arg(j))->isChecked(),i==j);
        }
        const auto capture=qEnvironmentVariable("SIMPLECUT_CAPTURE_DIR");
        if(!capture.isEmpty()) QVERIFY(window.grab().save(QDir(capture).filePath("schulterpanzer-fuellvorschau.png")));
        QTest::mouseClick(apply,Qt::LeftButton);
        QTRY_COMPARE_WITH_TIMEOUT(objects->count(),2,20000);
        QCOMPARE(objects->currentRow(),1);
        QVERIFY(!apply->isEnabled());
        QTest::keyClick(&window,Qt::Key_Z,Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(objects->count(),1,15000);
        QCOMPARE(view->selectionBookmark(),beforeCut);
        QVERIFY(apply->isEnabled());
        QTest::keyClick(&window,Qt::Key_Y,Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(objects->count(),2,15000);
        QCOMPARE(objects->currentRow(),1);
        auto pick=[&](int i) {
            QTest::mouseClick(objects->viewport(),Qt::LeftButton,Qt::NoModifier,objects->visualItemRect(objects->item(i)).center());
        };
        pick(0);
        QTest::mouseMove(objects->viewport(),objects->visualItemRect(objects->item(1)).center());
        QCOMPARE(objects->currentRow(),0);
        pick(1);
        click("moveTool");
        QTest::mouseClick(window.findChild<QPushButton*>("quad"),Qt::LeftButton);
        QVERIFY(view->isQuad());
        const auto center=(original->maximum+original->minimum)*.5f;
        const auto extent=(original->maximum-original->minimum)*.5f;
        const auto scale=1/std::max({extent.x(),extent.y(),extent.z()});
        const auto &points=split.model->parts.at(split.detached).positions;
        auto low=points.front(),high=low;
        for(const auto &point:points) for(int a=0;a<3;++a) {
            low[a]=std::min(low[a],point[a]); high[a]=std::max(high[a],point[a]);
        }
        auto pivot=(low+high)*.5f;
        sc::Camera perspective;
        perspective.frame(*original,center,scale,float(view->width())/view->height());
        auto *position=window.findChild<QLabel*>("propertyPosition");
        auto *dimensions=window.findChild<QLabel*>("propertyDimensions");
        QString initialDimensions=dimensions->text();
        QStringList positions{position->text()};
        if(!capture.isEmpty()) {
            QTest::mouseClick(window.findChild<QPushButton*>("single"),Qt::LeftButton);
            sc::MoveGizmo arrow(perspective,view->rect(),(pivot-center)*scale,scale);
            const auto start=(arrow.origin+.8*(arrow.tips[0]-arrow.origin)).toPoint();
            const auto end=start+QPoint(279,0);
            QTest::mousePress(view,Qt::LeftButton,{},start);
            QTest::mouseMove(view,end);
            QTest::mouseRelease(view,Qt::LeftButton,{},end);
            QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled(),20000);
            view->grabFramebuffer();
            QVERIFY(window.grab().save(QDir(capture).filePath("schulterplatte-verschoben.png")));
            QTest::keyClick(&window,Qt::Key_Z,Qt::ControlModifier);
            QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled(),20000);
            QTest::mouseClick(window.findChild<QPushButton*>("quad"),Qt::LeftButton);
        }
        QSignalSpy moves(view,&sc::Viewport::translateObject);
        for(int pane=0;pane<4;++pane) {
            auto camera=perspective;
            if(pane!=1) {
                camera.orthographic=true;
                camera.pitch=pane==0?90:0;
                camera.yaw=pane==3?90:0;
            }
            int w=view->width()/2,h=view->height()/2;
            QRect bounds(pane%2?w:0,pane/2?h:0,pane%2?view->width()-w:w,pane/2?view->height()-h:h);
            sc::MoveGizmo gizmo(camera,bounds,(pivot-center)*scale,scale);
            int axis=pane%3;
            auto direction=gizmo.tips[axis]-gizmo.origin;
            auto grab=(gizmo.origin+.76*direction).toPoint();
            auto end=grab+(QLineF(QPointF(),direction).length()<7?QPoint(0,-12):(.22*direction).toPoint());
            QTest::mousePress(view,Qt::LeftButton,Qt::NoModifier,grab);
            QTest::mouseMove(view,end);
            QVERIFY(position->text()!=positions.back());
            QTest::mouseRelease(view,Qt::LeftButton,Qt::NoModifier,end);
            QCOMPARE(moves.size(),pane+1);
            auto delta=moves.last()[1].value<QVector3D>();
            QVERIFY(std::abs(delta[axis])>0.0001f);
            QCOMPARE(delta[(axis+1)%3],0.f);
            QCOMPARE(delta[(axis+2)%3],0.f);
            pivot+=delta;
            QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled(),20000);
            QCOMPARE(objects->currentRow(),1);
            positions<<position->text();
        }
        // Verify queued geometry undo and exact redo across all four moves.
        for(int i=0;i<4;++i) QTest::keyClick(&window,Qt::Key_Z,Qt::ControlModifier);
        QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled(),20000);
        QCOMPARE(position->text(),positions.front());
        for(int i=0;i<4;++i) QTest::keyClick(&window,Qt::Key_Y,Qt::ControlModifier);
        QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled(),20000);
        QCOMPARE(position->text(),positions.back());
        QCOMPARE(dimensions->text(),initialDimensions);
        auto dir=qEnvironmentVariable("SIMPLECUT_CAPTURE_DIR");
        if(!dir.isEmpty()) QVERIFY(window.grab().save(QDir(dir).filePath("bewegen-quad.png")));
        // Exercise every viewport through its actual handles. Undo each gesture
        // before the next to keep a known world-space pivot and reference camera.
        QSignalSpy transformed(view,&sc::Viewport::transformObject);
        for(auto shape:{sc::HandleShape::Ring,sc::HandleShape::Block}) {
            click(shape==sc::HandleShape::Ring?"rotateTool":"scaleTool");
            for(int pane:{0,1,2,3,-1}) {
                const bool singlePane=pane<0;
                if(singlePane) QTest::mouseClick(window.findChild<QPushButton*>("single"),Qt::LeftButton);
                auto camera=perspective;
                if(!singlePane && pane!=1) {
                    camera.orthographic=true;
                    camera.pitch=pane==0?90:0;
                    camera.yaw=pane==3?90:0;
                }
                const int w=view->width()/2,h=view->height()/2;
                const QRect bounds=singlePane ? view->rect() :
                    QRect(pane%2?w:0,pane/2?h:0,pane%2?view->width()-w:w,pane/2?view->height()-h:h);
                sc::MoveGizmo gizmo(camera,bounds,(pivot-center)*scale,scale,shape);
                const int axis=singlePane ? (shape==sc::HandleShape::Ring?2:3) : pane%3;
                QPoint start,end;
                if(shape==sc::HandleShape::Block) {
                    start=axis==3?gizmo.origin.toPoint():gizmo.tips[axis].toPoint();
                    end=start+(axis==3?QPoint(18,-18):((gizmo.tips[axis]-gizmo.origin)*.4).toPoint());
                } else {
                    bool found=false;
                    const QPoint drag(16,11);
                    for(int y=-80;y<=80 && !found;y+=2) for(int x=-80;x<=80 && !found;x+=2) {
                        QPoint candidate=gizmo.origin.toPoint()+QPoint(x,y);
                        if(!bounds.contains(candidate) || gizmo.hit(candidate)!=axis) continue;
                        if(std::abs(gizmo.rotationDegrees(axis,candidate,candidate+drag))<8) continue;
                        start=candidate; end=start+drag; found=true;
                    }
                    QVERIFY(found);
                }
                QCOMPARE(gizmo.hit(start),axis);
                const int before=transformed.size();
                QTest::mousePress(view,Qt::LeftButton,{},start);
                QTest::mouseMove(view,end);
                QVERIFY(dimensions->text()!=initialDimensions);
                if(pane==0) {
                    QTest::keyClick(view,Qt::Key_Escape);
                    QTest::mouseRelease(view,Qt::LeftButton,{},end);
                    QCOMPARE(transformed.size(),before);
                    QCOMPARE(dimensions->text(),initialDimensions);
                    QTest::mousePress(view,Qt::LeftButton,{},start);
                    QTest::mouseMove(view,end);
                }
                QTest::mouseRelease(view,Qt::LeftButton,{},end);
                QCOMPARE(transformed.size(),before+1);
                QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled(),20000);
                const auto accepted=dimensions->text();
                QVERIFY(accepted!=initialDimensions);
                if(!dir.isEmpty() && (pane==3 || singlePane)) {
                    const auto file=QString(shape==sc::HandleShape::Ring?"drehen-":"skalieren-")+
                        (singlePane?"einzel.png":"quad.png");
                    QApplication::processEvents();
                    QVERIFY(window.grab().save(QDir(dir).filePath(file)));
                }
                QTest::keyClick(&window,Qt::Key_Z,Qt::ControlModifier);
                QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled(),20000);
                QCOMPARE(dimensions->text(),initialDimensions);
                if(singlePane) {
                    QTest::keyClick(&window,Qt::Key_Y,Qt::ControlModifier);
                    QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled(),20000);
                    QCOMPARE(dimensions->text(),accepted);
                    QTest::keyClick(&window,Qt::Key_Z,Qt::ControlModifier);
                    QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled(),20000);
                    QTest::mouseClick(window.findChild<QPushButton*>("quad"),Qt::LeftButton);
                }
            }
        }
        auto *toggle=window.findChild<QToolButton*>("propertiesToggle");
        QTest::mouseClick(toggle,Qt::LeftButton);
        QVERIFY(position->isVisible());
        QVERIFY(window.findChild<QLabel*>("propertyName")->text()==objects->currentItem()->text());
        QVERIFY(window.findChild<QLabel*>("propertySource")->text().contains("Grabensoldat.stl"));
        if(!dir.isEmpty()) {
            QTest::mouseClick(window.findChild<QPushButton*>("single"),Qt::LeftButton);
            QVERIFY(window.grab().save(QDir(dir).filePath("eigenschaften.png")));
            toggle->click();
            window.findChild<QPushButton*>("quad")->click();
            click("moveTool");
            auto row=objects->visualItemRect(objects->item(1));
            QTest::mouseClick(objects->viewport(),Qt::LeftButton,{},QPoint(row.right()-12,row.center().y()));
            QVERIFY(view->isObjectHidden(1));
            view->grabFramebuffer(); QApplication::processEvents();
            QVERIFY(window.grab().save(QDir(dir).filePath("object-visibility.png")));
        }
    }
    void openModelLocations() {
        QTemporaryDir folder;
        QFile file(folder.filePath("Plate.obj")); QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("o Plate\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"); file.close();
        sc::Window window; window.show(); window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto *objects=window.findChild<QListWidget*>("objects");
        for(bool accept:{false,true}) {
            bool visited=false;
            QTimer inspect;
            connect(&inspect,&QTimer::timeout,&window,[&] {
                auto *dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
                if(!dialog || dialog->objectName()!="openModelDialog" || !dialog->isVisible()) return;
                inspect.stop();
                auto close=qScopeGuard([&]{dialog->reject();});
                auto *list=dialog->findChild<QListWidget*>("openLocations"); QVERIFY(list && list->isVisible());
                QCOMPARE(list->item(0)->text(),"Places");
                auto headers=list->findItems("Devices",Qt::MatchExactly); QCOMPARE(headers.size(),1);
                QVERIFY(!(headers[0]->flags() & Qt::ItemIsSelectable));
                QHash<QString,QListWidgetItem*> paths;
                for(int i=0;i<list->count();++i) {
                    auto *item=list->item(i);
                    QString path=item->data(Qt::UserRole).toString();
                    if(path.isEmpty()) continue;
                    QVERIFY(QFileInfo(path).isDir()); QVERIFY(!paths.contains(path)); paths.insert(path,item);
                }
                auto navigate=[&](QString path) {
                    path=QFileInfo(path).canonicalFilePath();
                    QVERIFY2(paths.contains(path),qPrintable(path));
                    auto *item=paths[path]; list->scrollToItem(item);
                    QTest::mouseClick(list->viewport(),Qt::LeftButton,{},list->visualItemRect(item).center());
                    QCOMPARE(dialog->directory().canonicalPath(),path);
                    QCOMPARE(list->currentItem(),item);
                };
                navigate(QDir::homePath());
                auto downloads=QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
                if(!downloads.isEmpty() && QDir(downloads).exists()) navigate(downloads);
                const auto volume=qEnvironmentVariable("SIMPLECUT_TEST_VOLUME");
                if(!volume.isEmpty()) navigate(volume);
                if(accept) {
                    dialog->setDirectory(folder.path());
                    QVERIFY(!list->currentItem());
                    dialog->selectFile(file.fileName());
                    auto *buttons=dialog->findChild<QDialogButtonBox*>();
                    QVERIFY(buttons && buttons->button(QDialogButtonBox::Open)->isEnabled());
                    const auto capture=qEnvironmentVariable("SIMPLECUT_CAPTURE_DIR");
                    if(!capture.isEmpty()) {
                        QTest::qWait(100);
                        QVERIFY(dialog->grab().save(QDir(capture).filePath("open-model.png")));
                    }
                    buttons->button(QDialogButtonBox::Open)->click();
                    QCOMPARE(dialog->result(),int(QDialog::Accepted)); close.dismiss();
                }
                visited=true;
            });
            inspect.start(20);
            if(accept) QTest::keySequence(&window,QKeySequence::Open);
            else window.findChild<QPushButton*>("open")->click();
            QTRY_VERIFY(visited);
            QTRY_COMPARE(objects->count(),accept?1:0);
        }
        QCOMPARE(objects->item(0)->text(),"Plate");
    }

    void exportFolderLocations_data() {
        QTest::addColumn<bool>("collection");
        QTest::newRow("Export")<<false;
        QTest::newRow("Export Collection")<<true;
    }
    void exportFolderLocations() {
        QFETCH(bool,collection);
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid() && QDir(tmp.path()).mkdir("Finished parts"));
        const auto destination=tmp.filePath("Finished parts");
        const auto home=QFileInfo(QDir::homePath()).canonicalFilePath();
        sc::Model model;
        model.parts.emplace_back().name="Plate";
        QWidget parent;
        sc::ExportDialog settings(tmp.filePath("Model.obj"),model,false,{},&parent,collection);
        settings.show();
        auto *folder=settings.findChild<QLineEdit*>("exportFolder");
        auto *browse=settings.findChild<QPushButton*>("browseExportFolder");
        QVERIFY(folder && browse);
        // Cancel navigation, accept the displayed place, then select a child folder.
        for(int pass=0;pass<3;++pass) {
            folder->setText(QDir::toNativeSeparators(tmp.path()));
            bool visited=false;
            QTimer inspect;
            connect(&inspect,&QTimer::timeout,&settings,[&] {
                auto *picker=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
                if(!picker || !picker->isVisible()) return;
                inspect.stop();
                auto close=qScopeGuard([&]{picker->reject();});
                QCOMPARE(picker->windowTitle(),"Choose Destination Folder");
                QCOMPARE(picker->directory().canonicalPath(),QDir(tmp.path()).canonicalPath());
                QVERIFY(picker->testOption(QFileDialog::ShowDirsOnly));
                auto *create=picker->findChild<QToolButton*>("newFolderButton");
                QVERIFY(create && create->isVisible() && create->isEnabled());
                auto *list=picker->findChild<QListWidget*>("openLocations");
                QVERIFY(list && list->isVisible());
                QCOMPARE(list->item(0)->text(),"Places");
                QCOMPARE(list->findItems("Devices",Qt::MatchExactly).size(),1);
                auto *box=picker->findChild<QDialogButtonBox*>();
                QVERIFY(box);
                if(pass<2) {
                    auto path=pass==0?qEnvironmentVariable("SIMPLECUT_TEST_VOLUME",home):home;
                    path=QFileInfo(path).canonicalFilePath();
                    QListWidgetItem *place=nullptr;
                    for(int i=0;i<list->count();++i)
                        if(list->item(i)->data(Qt::UserRole).toString()==path) place=list->item(i);
                    QVERIFY2(place,qPrintable(path));
                    list->scrollToItem(place);
                    QTest::mouseClick(list->viewport(),Qt::LeftButton,{},list->visualItemRect(place).center());
                    QCOMPARE(picker->directory().canonicalPath(),path);
                } else {
                    auto *tree=picker->findChild<QTreeView*>("treeView");
                    auto *fs=picker->findChild<QFileSystemModel*>();
                    QVERIFY(tree && fs);
                    QTRY_VERIFY(fs->index(destination).isValid() && !tree->visualRect(fs->index(destination)).isEmpty());
                    QTest::mouseClick(tree->viewport(),Qt::LeftButton,{},tree->visualRect(fs->index(destination)).center());
                }
                if(pass==0) box->button(QDialogButtonBox::Cancel)->click();
                else {
                    auto *confirm=box->button(QDialogButtonBox::Open);
                    QVERIFY(confirm && confirm->isEnabled());
                    QCOMPARE(confirm->text(),"Select Folder");
                    confirm->click();
                    QCOMPARE(picker->result(),int(QDialog::Accepted));
                }
                visited=true;
                close.dismiss();
            });
            inspect.start(20);
            browse->click();
            QVERIFY(visited && settings.isVisible());
            const auto expected=pass==0?tmp.path():pass==1?home:destination;
            QCOMPARE(QFileInfo(folder->text()).canonicalFilePath(),QFileInfo(expected).canonicalFilePath());
        }
        settings.accept();
        QCOMPARE(settings.result(),int(QDialog::Accepted));
        QCOMPARE(QDir::cleanPath(settings.outputPath()),collection?destination:QDir(destination).filePath("Model.glb"));
    }

    void importExportThroughWindow_data() {
        QTest::addColumn<QString>("format");
        for(const auto &filter:sc::exportFilters()) {
            const auto ext=sc::exportSuffix(filter);
            QTest::newRow(qPrintable(ext))<<ext;
        }
    }
    void importExportThroughWindow() {
        QFETCH(QString,format);
        if(format=="blend" && QStandardPaths::findExecutable("blender").isEmpty() && qEnvironmentVariableIsEmpty("SIMPLECUT_BLENDER"))
            QSKIP("Blender für diese Plattform ist nicht installiert.");
        QVERIFY(sc::modelOpenFilter().contains("*."+format));
        QTemporaryDir tmp;
        QFile input(tmp.filePath("Start.obj"));
        QVERIFY(input.open(QIODevice::WriteOnly));
        input.write("o Shield\nv 2 3 4\nv 7 3 4\nv 2 5 4\nf 1 2 3\n"); input.close();
        sc::Window window; window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *objects=window.findChild<QListWidget*>("objects");
        auto *view=window.findChild<sc::Viewport*>();
        window.openPath(input.fileName());
        QTRY_COMPARE_WITH_TIMEOUT(objects->count(),1,10000);
        const auto filename="Bearbeitet."+format;
        QTimer::singleShot(0,&window,[&]{
            auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto *combo=dialog->findChild<QComboBox*>("exportFormat");
            combo->setCurrentIndex(combo->findData(format));
            dialog->findChild<QLineEdit*>("exportName")->setText(filename);
            dialog->findChild<QLineEdit*>("exportFolder")->setText(tmp.path());
            QTest::mouseClick(dialog->findChild<QPushButton*>("confirmExport"),Qt::LeftButton);
        });
        QTest::mouseClick(window.findChild<QPushButton*>("exportButton"),Qt::LeftButton);
        QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled() && QFileInfo::exists(tmp.filePath(filename)),30000);
        window.openPath(tmp.filePath(filename));
        QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled() && std::ranges::any_of(window.findChildren<QLabel*>(),
            [&](auto *label){return label->text()==filename;}),30000);
        QCOMPARE(objects->count(),1);
        auto check=sc::readModel(tmp.filePath(filename));
        QCOMPARE(check->triangles.size(),3U);
        QVERIFY((check->maximum-QVector3D(7,5,4)).length()<.001f);
    }
    void exportSelectionAndCollection() {
        QTemporaryDir temp;
        QFile fixture(temp.filePath("Model.v2.obj"));
        QVERIFY(fixture.open(QIODevice::WriteOnly));
        fixture.write("o Shield\nv 0 0 0\nv 2 0 0\nv 0 2 0\nf 1 2 3\n"
                      "o Helmet\nv 5 5 5\nv 6 5 5\nv 6 6 5\nv 5 6 5\nf 4 5 6 7\n");
        fixture.close();
        sc::Window window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.openPath(fixture.fileName());
        auto *objects=window.findChild<QListWidget*>("objects");
        auto *view=window.findChild<sc::Viewport*>();
        QTRY_COMPARE_WITH_TIMEOUT(objects->count(),2,15000);
        QTest::mouseClick(objects->viewport(),Qt::LeftButton,{},objects->visualItemRect(objects->item(1)).center());
        QCOMPARE(view->confirmedFaces().size(),2U);
        for(bool direct:{false,true}) {
            QTimer::singleShot(0,&window,[&,direct]{
                auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                QTimer::singleShot(4000,dialog,&QDialog::reject);
                auto *format=dialog->findChild<QComboBox*>("exportFormat");
                format->setCurrentIndex(format->findData("stl"));
                auto *folder=dialog->findChild<QLineEdit*>("exportFolder");
                folder->setText(temp.path());
                auto *name=dialog->findChild<QLineEdit*>("exportName");
                auto *files=dialog->findChild<QListWidget*>("exportPreview");
                auto *regularCollection=dialog->findChildren<QRadioButton*>().at(2);
                QCOMPARE(regularCollection->text(),"Collection");
                QVERIFY(!regularCollection->toolTip().isEmpty());
                if(direct) {
                    QVERIFY(!regularCollection->isVisible() && !name->isVisible());
                    QCOMPARE(files->count(),2);
                    QCOMPARE(files->item(1)->text(),"Model.v2.Helmet.stl");
                    auto capture=qEnvironmentVariable("SIMPLECUT_CAPTURE_DIR");
                    if(!capture.isEmpty()) QVERIFY(dialog->grab().save(QDir(capture).filePath("collection-direktexport.png")));
                } else {
                    QTest::mouseClick(regularCollection,Qt::LeftButton,{},QPoint(10,regularCollection->height()/2));
                    QVERIFY(files->isVisible() && !name->isVisible());
                    auto *selection=dialog->findChildren<QRadioButton*>().at(1);
                    QTest::mouseClick(selection,Qt::LeftButton,{},QPoint(10,selection->height()/2));
                    QVERIFY(selection->isChecked() && name->isVisible() && !files->isVisible());
                    QCOMPARE(name->text(),"Model.v2.Selection.stl");
                }
                QTest::mouseClick(dialog->findChild<QPushButton*>("confirmExport"),Qt::LeftButton);
            });
            QTest::mouseClick(window.findChild<QPushButton*>(direct?"collectionExport":"exportButton"),Qt::LeftButton);
            QTRY_VERIFY_WITH_TIMEOUT(view->isEnabled(),20000);
            QVERIFY(QFile::exists(temp.filePath(direct?"Model.v2.Helmet.stl":"Model.v2.Selection.stl")));
        }
        QCOMPARE(sc::readModel(temp.filePath("Model.v2.Shield.stl"))->triangles.size(),3U);
        QCOMPARE(sc::readModel(temp.filePath("Model.v2.Helmet.stl"))->triangles.size(),6U);
        QCOMPARE(sc::readModel(temp.filePath("Model.v2.Selection.stl"))->minimum,QVector3D(5,5,5));
    }
    void modelAndNavigation() {
        sc::Window window;
        window.findChild<QToolButton*>("propertiesToggle")->setChecked(false);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        window.openPath(":/models/Grabensoldat.stl");
        QTRY_VERIFY_WITH_TIMEOUT(std::ranges::any_of(window.findChildren<QLabel*>(),[](auto *l){
            return l->text()=="Grabensoldat.stl";
        }),20000);
        auto *view=window.findChild<sc::Viewport*>();
        QVERIFY(view);
        auto single=view->grabFramebuffer();
        QVERIFY(!single.isNull());
        // Distinguish the shaded model from a clear pass or the dark floor grid.
        auto bright=[](const QImage &image,QRect r) {
            size_t n=0;
            for(int y=r.top();y<=r.bottom();y+=4) for(int x=r.left();x<=r.right();x+=4)
                if(image.pixelColor(x,y).red()>125) ++n;
            return n;
        };
        QVERIFY(bright(single,single.rect())>100);
        auto dump=[&](const QString &name) {
            QApplication::processEvents();
            auto dir=qEnvironmentVariable("SIMPLECUT_CAPTURE_DIR");
            if(!dir.isEmpty()) window.grab().save(QDir(dir).filePath(name));
        };
        dump("einzel.png");
        auto *selection=window.findChild<QToolButton*>("selectionTool");
        QVERIFY(selection);
        QTest::mouseClick(selection,Qt::LeftButton);
        auto yellow=[](const QImage &img){
            int count=0;
            for(int y=0;y<img.height();++y) for(int x=0;x<img.width();++x) {
                auto c=img.pixelColor(x,y);
                if(c.red()>145 && c.green()>105 && c.blue()<80) ++count;
            }
            return count;
        };
        QPoint helmet(view->width()*.465,view->height()*.24);
        QTest::mouseMove(view,helmet);
        QTRY_VERIFY(yellow(view->grabFramebuffer())>15);
        auto selected=view->grabFramebuffer();
        dump("teileauswahl-einzel.png");
        auto scroll=[&](int delta){
            QWheelEvent wheel(helmet,view->mapToGlobal(helmet),{},QPoint(0,delta),Qt::NoButton,
                              Qt::NoModifier,Qt::NoScrollPhase,false);
            QApplication::sendEvent(view,&wheel);
        };
        // Probe the real default model using logical coordinates from the reference view.
        auto pixel=[&](const QImage &im,int x,int y) {
            const QPoint point((x-65)*im.width()/802,(y-106)*im.height()/759);
            // The anti-aliased keyline may cover the exact sample center.
            for(int dy=-1;dy<=1;++dy) for(int dx=-1;dx<=1;++dx) {
                auto color=im.pixelColor(point+QPoint(dx,dy));
                if((color.red()>145 && color.green()>105 && color.blue()<80) ||
                   (color.red()<60 && color.green()>160 && color.blue()>180)) return true;
            }
            return false;
        };
        scroll(120);
        const auto head=view->grabFramebuffer();
        dump("auswahl-kopf.png");
        QVERIFY(pixel(head,434,310) && pixel(head,442,319));
        QVERIFY(!pixel(head,368,360) && !pixel(head,418,340));
        scroll(-120);
        QCOMPARE(view->grabFramebuffer(),selected);
        QPoint platePoint(view->width()*(380-65)/802,view->height()*(292-106)/759);
        QTest::mouseMove(view,platePoint);
        QTRY_VERIFY(pixel(view->grabFramebuffer(),380,292));
        auto plate=view->grabFramebuffer(); dump("auswahl-platte.png");
        QVERIFY(pixel(plate,368,360) && pixel(plate,397,272));
        QVERIFY(!pixel(plate,434,310) && !pixel(plate,418,340));
        const QPoint cloakPoint(view->width()*(368-65)/802,view->height()*(397-106)/759);
#ifdef Q_OS_MACOS
        auto ctrl=Qt::MetaModifier;
#else
        auto ctrl=Qt::ControlModifier;
#endif
        const auto removeModifiers=ctrl|Qt::ShiftModifier;
        {
            QTest::mouseClick(view,Qt::LeftButton,{},QPoint(4,4));
            QWheelEvent grow(platePoint,view->mapToGlobal(platePoint),{},QPoint(0,120),
                             Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
            QApplication::sendEvent(view,&grow);
            QVERIFY(pixel(view->grabFramebuffer(),368,397));
            QTest::mouseClick(view,Qt::LeftButton,{},platePoint);
            QTest::mouseMove(view,cloakPoint);
            // Flush native pointer motion before synthesizing keyboard modifiers.
            QTest::qWait(50);
            {
                if(!qEnvironmentVariableIsEmpty("SIMPLECUT_CAPTURE_DIR")) {
                    for(int i=0;i<10;++i) {
                        dump(QString("auswahl-animation-%1.png").arg(i,2,10,QChar('0')));
                        QTest::qWait(45);
                    }
                }
                auto redCount=[&] {
                    const auto frame=view->grabFramebuffer();
                    int n=0;
                    for(int y=0;y<frame.height();++y) for(int x=0;x<frame.width();++x) {
                        auto c=frame.pixelColor(x,y);
                        if(c.red()>140 && c.green()<75 && c.blue()<75) ++n;
                    }
                    return n;
                };
                QTest::keyPress(view,Qt::Key_Shift,ctrl);
                int original=redCount();
                QVERIFY(original>5);
                dump("abwahl-vorschau.png");
                auto whiteFrame=view->grabFramebuffer();
                bool white=false;
                for(int dy=-30;dy<=30;++dy) for(int dx=-30;dx<=30;++dx) {
                    auto c=whiteFrame.pixelColor((cloakPoint+QPoint(dx,dy))*whiteFrame.devicePixelRatio());
                    white|=c.red()>230 && c.green()>230 && c.blue()>230;
                }
                QVERIFY(white);
                QWheelEvent shrink(cloakPoint,view->mapToGlobal(cloakPoint),{},QPoint(0,-120),
                                   Qt::NoButton,removeModifiers,Qt::NoScrollPhase,false);
                QApplication::sendEvent(view,&shrink);
                QVERIFY(redCount()<original);
                QWheelEvent expand(cloakPoint,view->mapToGlobal(cloakPoint),{},QPoint(0,120),
                                   Qt::NoButton,removeModifiers,Qt::NoScrollPhase,false);
                QApplication::sendEvent(view,&expand);
                // Animated cyan dashes beneath the anti-aliased red boundary
                // can change the color classification of a few rim pixels.
                QVERIFY(std::abs(redCount()-original)<=std::max(2,original/50));
                QTest::keyRelease(view,Qt::Key_Shift,ctrl);
                QCOMPARE(redCount(),0);
                QVERIFY(pixel(view->grabFramebuffer(),368,397));
            }
            QTest::mouseClick(view,Qt::LeftButton,removeModifiers,cloakPoint);
            const auto corrected=view->grabFramebuffer();
            QVERIFY(pixel(corrected,380,292) && !pixel(corrected,368,397));
            QTest::mouseClick(view,Qt::LeftButton,removeModifiers,cloakPoint);
            QVERIFY(pixel(view->grabFramebuffer(),380,292) && !pixel(view->grabFramebuffer(),368,397));
            QTest::keyPress(view,Qt::Key_Shift);
            auto greenCount=[&] {
                auto im=view->grabFramebuffer();
                int count=0;
                for(int y=0;y<im.height();++y) for(int x=0;x<im.width();++x) {
                    auto c=im.pixelColor(x,y);
                    if(c.green()>125 && c.red()<85 && c.blue()<85) ++count;
                }
                return count;
            };
            int green=greenCount();
            QVERIFY(green>5);
            dump("hinzufuegen-vorschau.png");
            QWheelEvent shrinkAdd(cloakPoint,view->mapToGlobal(cloakPoint),{},QPoint(0,-120),
                                  Qt::NoButton,Qt::ShiftModifier,Qt::NoScrollPhase,false);
            QApplication::sendEvent(view,&shrinkAdd);
            QVERIFY(greenCount()<green);
            QTest::keyRelease(view,Qt::Key_Shift);
            QCOMPARE(greenCount(),0);
            QVERIFY(!pixel(view->grabFramebuffer(),368,397));
            QTest::mouseClick(view,Qt::LeftButton,Qt::ShiftModifier,cloakPoint);
            QVERIFY(pixel(view->grabFramebuffer(),380,292) && pixel(view->grabFramebuffer(),368,397));
            // Add another disconnected component, then resize the original plate.
            QTest::mouseClick(view,Qt::LeftButton,Qt::ShiftModifier,helmet);
            QApplication::sendEvent(view,&grow);
            QVERIFY(pixel(view->grabFramebuffer(),380,292) && pixel(view->grabFramebuffer(),433,266));
        }
        QTest::mouseClick(view,Qt::LeftButton,{},QPoint(4,4));
        auto *adjust=window.findChild<QToolButton*>("selectionSettings");
        auto *fine=window.findChild<sc::SelectionPanel*>();
        QVERIFY(adjust && fine);
        QTest::mouseClick(adjust,Qt::LeftButton); QVERIFY(fine->isVisible());
        auto infos=fine->findChildren<QPushButton*>("selectionInfo");
        QCOMPARE(infos.size(),4);
        for(auto *info:infos) QVERIFY(!info->toolTip().isEmpty());
        auto *mode=fine->findChild<sc::PreviewChoices*>("detectionMode"); QVERIFY(mode);
        QCOMPARE(mode->group->buttons().size(),5);
        auto *join=fine->findChild<QCheckBox*>(); QVERIFY(join);
        QTest::mouseClick(mode->group->button(int(sc::DetectionMode::Island)),Qt::LeftButton);
        QVERIFY(!join->isEnabled());
        QTest::mouseClick(mode->group->button(int(sc::DetectionMode::Concavities)),Qt::LeftButton);
        auto sliders=fine->findChildren<QSlider*>();
        QCOMPARE(sliders.size(),2); for(auto *s:sliders) s->setValue(10);
        auto *reset=fine->findChild<QPushButton*>("selectionReset"); QVERIFY(reset);
        QTest::mouseClick(reset,Qt::LeftButton);
        QCOMPARE(fine->options().gap,45); QCOMPARE(fine->options().edgeProtection,70);
        QCOMPARE(mode->group->checkedId(),0); QVERIFY(join->isEnabled());
        QTest::mouseClick(join,Qt::LeftButton);
        QVERIFY(!fine->options().joinIslands);
        QTest::mouseMove(view,helmet); scroll(120);
        QCOMPARE(view->grabFramebuffer(),selected);
        QTest::mouseClick(join,Qt::LeftButton);
        QTest::mouseMove(view,helmet); scroll(120);
        QTRY_VERIFY(pixel(view->grabFramebuffer(),434,310)); dump("auswahl-feineinstellungen.png");
        QTest::mouseClick(adjust,Qt::LeftButton); QVERIFY(!fine->isVisible());
        QTest::mouseMove(view,helmet);
        for(int i=0;i<8;i++) scroll(-120);
        QVERIFY(yellow(view->grabFramebuffer())<yellow(selected));
        scroll(120);
        QTest::mouseClick(view,Qt::LeftButton,{},helmet);
        QTest::mouseMove(view,{5,5});
        QVERIFY(yellow(view->grabFramebuffer())>0);
        view->setQuad(true);
        auto quadSelection=view->grabFramebuffer();
        for(int i=0;i<4;++i) {
            QRect pane(i%2*quadSelection.width()/2,i/2*quadSelection.height()/2,
                       quadSelection.width()/2,quadSelection.height()/2);
            // Occluded faces may be invisible in some orthographic views.
            if(i==1) QVERIFY(yellow(quadSelection.copy(pane))>0);
        }
        // Subtract in the perspective quadrant and verify that the same mask
        // changes in at least one of the three orthographic cameras.
        const QPoint quadPlate=QPoint(view->width()/2,0)+platePoint/2;
        const QPoint quadCloak=QPoint(view->width()/2,0)+cloakPoint/2;
        QWheelEvent growQuad(quadPlate,view->mapToGlobal(quadPlate),{},QPoint(0,120),
                             Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(view,&growQuad);
        QTest::mouseClick(view,Qt::LeftButton,{},quadPlate);
        auto beforeCorrection=view->grabFramebuffer();
        const auto beforeFaces=view->confirmedFaces();
        QTest::mouseMove(view,quadCloak);
        QTest::qWait(50);
        QTest::keyPress(view,Qt::Key_Shift,ctrl);
        dump("abwahl-quad.png");
        QTest::mouseClick(view,Qt::LeftButton,removeModifiers,quadCloak);
        QTest::keyRelease(view,Qt::Key_Shift,ctrl);
        auto afterCorrection=view->grabFramebuffer();
        const auto remaining=view->confirmedFaces();
        const auto remainingFaces=remaining.size();
        const auto subtracted=view->selectionBookmark();
        QTest::keyClick(&window,Qt::Key_Z,Qt::ControlModifier);
        QVERIFY(view->confirmedFaces().size()>remainingFaces);
        QTest::keyClick(&window,Qt::Key_Y,Qt::ControlModifier);
        QCOMPARE(view->selectionBookmark(),subtracted);
        dump("schnittvorschau-quad.png");
        int changedSides=0;
        for(int i=0;i<4;++i) {
            QRect pane(i%2*afterCorrection.width()/2,i/2*afterCorrection.height()/2,
                       afterCorrection.width()/2,afterCorrection.height()/2);
            int before=yellow(beforeCorrection.copy(pane)),after=yellow(afterCorrection.copy(pane));
            if(i==1) QVERIFY(after>0 && after<before);
            else if(after<before) ++changedSides;
        }
        QVERIFY(changedSides>0);
        QTest::keyPress(view,Qt::Key_Shift);
        dump("hinzufuegen-quad.png");
        QTest::mouseClick(view,Qt::LeftButton,Qt::ShiftModifier,quadCloak);
        QTest::keyRelease(view,Qt::Key_Shift);
        QVERIFY(view->confirmedFaces().size()>remainingFaces);
        // A restored face can cover less than one sampled pixel. Animated
        // contour dashes also alter the yellow pixel count without editing.
        // Verify that this click actually restored faces from the removed patch.
        const QSet<int> originalFaces(beforeFaces.begin(),beforeFaces.end());
        const QSet<int> remainingSet(remaining.begin(),remaining.end());
        const auto removedFaces=originalFaces-remainingSet;
        QVERIFY(std::ranges::any_of(view->confirmedFaces(),[&](int face){return removedFaces.contains(face);}));
        // Each camera resolves a hit in its own local coordinate system.
        QTest::mouseClick(view,Qt::LeftButton,{},QPoint(4,4));
        auto clearQuad=view->grabFramebuffer();
        const double dpr=double(clearQuad.width())/view->width();
        for(int i=0;i<4;++i) {
            QRect pane(i%2*clearQuad.width()/2,i/2*clearQuad.height()/2,
                       clearQuad.width()/2,clearQuad.height()/2);
            auto *flyout=window.findChild<sc::PreviewPanel*>("methodPanel");
            QPoint hit;
            // The tool flyout covers part of the top pane. Exercise a real
            // surface pixel that the pointer can reach in each camera.
            for(int radius=0;hit.isNull() && radius<pane.height()/2;++radius) {
                for(int y=-radius;y<=radius && hit.isNull();++y) for(int x:{-radius,radius}) {
                    const auto pixel=pane.center()+QPoint(x,y);
                    const auto pos=QPointF(pixel/dpr).toPoint();
                    if(pane.contains(pixel) && !flyout->geometry().contains(pos) &&
                       clearQuad.pixelColor(pixel).red()>140) {hit=pos; break;}
                }
            }
            QVERIFY(!hit.isNull());
            QTest::mouseMove(view,hit);
            QTRY_VERIFY(yellow(view->grabFramebuffer().copy(pane))>0);
        }
        QPoint quadHead(view->width()*.7325,view->height()*.12);
        QTest::mouseMove(view,quadHead);
        dump("teileauswahl-quad.png");
        view->setQuad(false);
        QTest::mouseClick(selection,Qt::LeftButton);
        QCOMPARE(view->grabFramebuffer(),single);
        auto *palette=window.findChild<sc::AppearancePalette*>();
        auto *toggle=window.findChild<QPushButton*>("appearanceButton");
        QVERIFY(palette && toggle && !palette->isVisible());
        QTest::mouseClick(toggle,Qt::LeftButton);
        QVERIFY(palette->isVisible());
        dump("palette.png");
        auto pick=[&](QString id){ QTest::mouseClick(palette->findChild<QPushButton*>(id),Qt::LeftButton); };
        QSet<QByteArray> materials,lights;
        auto signature=[&]{
            auto im=view->grabFramebuffer();
            return QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char*>(im.constBits()),im.sizeInBytes()),QCryptographicHash::Sha256);
        };
        for(int i=0;i<int(sc::Finish::Count);++i) { pick("finish"+QString::number(i)); materials.insert(signature()); }
        QCOMPARE(materials.size(),int(sc::Finish::Count));
        pick("finish1");
        for(int i=0;i<int(sc::Light::Count);++i) { pick("light"+QString::number(i)); lights.insert(signature()); }
        QCOMPARE(lights.size(),int(sc::Light::Count));
        pick("light1"); pick("wireframe"); QVERIFY(view->grabFramebuffer()!=single);
        pick("wireframe"); QTest::mouseClick(toggle,Qt::LeftButton);
        QVERIFY(!palette->isVisible()); QCOMPARE(view->grabFramebuffer(),single);

        QTest::keyClick(view,Qt::Key_Q,ctrl|Qt::AltModifier);
        QVERIFY(view->isQuad());
        auto four=view->grabFramebuffer();
        QVERIFY(!four.isNull());
        for(int i=0;i<4;++i) {
            QRect pane((i%2)*four.width()/2,(i/2)*four.height()/2,four.width()/2,four.height()/2);
            QVERIFY(bright(four,pane)>20);
        }
        dump("quad.png");
        QPoint front(view->width()/4,3*view->height()/4);
        auto gesture=[&](Qt::KeyboardModifiers mods){
            QTest::mousePress(view,Qt::MiddleButton,mods,front);
            QTest::mouseMove(view,front+QPoint(50,25));
            QTest::mouseRelease(view,Qt::MiddleButton,mods,front+QPoint(50,25));
        };
        gesture({}); QCOMPARE(view->grabFramebuffer(),four);
        gesture(Qt::ShiftModifier);
        auto afterPan=view->grabFramebuffer();
        for(int i=0;i<4;++i) {
            QRect pane(i%2*four.width()/2,i/2*four.height()/2,four.width()/2,four.height()/2);
            QCOMPARE(afterPan.copy(pane)==four.copy(pane),i!=2);
        }
        gesture(ctrl); QVERIFY(view->grabFramebuffer()!=afterPan);

        QTest::mouseClick(window.findChild<QPushButton*>("single"),Qt::LeftButton);
        QVERIFY(!view->isQuad());
        QCOMPARE(view->grabFramebuffer(),single);
        QPoint start=view->rect().center();
        QTest::mousePress(view,Qt::MiddleButton,{},start);
        QTest::mouseMove(view,start+QPoint(60,-20));
        QTest::mouseRelease(view,Qt::MiddleButton,{},start+QPoint(60,-20));
        QVERIFY(view->grabFramebuffer()!=single);
        // Exercise the real window export action and the resulting file.
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        QTemporaryDir dir;
        auto stem=dir.filePath("UI-Export");
        auto path=stem+".glb";
        QTimer::singleShot(100,&window,[stem]{
            auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto *formats=dialog->findChild<QComboBox*>("exportFormat");
            auto *name=dialog->findChild<QLineEdit*>("exportName");
            auto *folder=dialog->findChild<QLineEdit*>("exportFolder");
            QVERIFY(formats && name && folder);
            QCOMPARE(formats->count(),8);
            formats->setCurrentIndex(formats->findData("obj"));
            QCOMPARE(name->text(),"Grabensoldat.obj");
            formats->setCurrentIndex(formats->findData("glb"));
            QCOMPARE(name->text(),"Grabensoldat.glb");
            const auto capture=qEnvironmentVariable("SIMPLECUT_CAPTURE_DIR");
            if(!capture.isEmpty())
                dialog->screen()->grabWindow(0, dialog->parentWidget()->x(),dialog->parentWidget()->y(),
                    dialog->parentWidget()->width(),dialog->parentWidget()->height()).save(QDir(capture).filePath("exportdialog.png"));
            name->setText(QFileInfo(stem).fileName());
            folder->setText(QFileInfo(stem).absolutePath());
            QTest::mouseClick(dialog->findChild<QPushButton*>("confirmExport"),Qt::LeftButton);
        });
        QTimer::singleShot(4000,&window,[]{
            if (auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget())) d->reject();
        });
        QTest::mouseClick(window.findChild<QPushButton*>("exportButton"),Qt::LeftButton);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(path),15000);
        QFile exported(path);
        QVERIFY(exported.open(QIODevice::ReadOnly));
        QCOMPARE(exported.read(4),QByteArray("glTF"));
        QVERIFY(exported.size()>3000);
        QTRY_VERIFY(view->isEnabled());

        QTest::mouseClick(toggle,Qt::LeftButton);
        QTimer::singleShot(100,&window,[]{
            auto *d=qobject_cast<QColorDialog*>(QApplication::activeModalWidget());
            QVERIFY(d); d->setCurrentColor(QColor("#2277bb")); d->accept();
        });
        pick("baseColor"); QVERIFY(palette->settings().baseColor.has_value());
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTest::keyClick(&window,Qt::Key_Z,Qt::ControlModifier);
        QVERIFY(!palette->settings().baseColor.has_value());
        QTest::keyClick(&window,Qt::Key_Y,Qt::ControlModifier);
        QVERIFY(palette->settings().baseColor.has_value());
        QCOMPARE(palette->settings().baseColor.value(),QColor("#2277bb"));
        QTest::mouseClick(toggle,Qt::LeftButton);
        QTest::mouseClick(window.findChild<QPushButton*>("quad"),Qt::LeftButton);
        auto original=view->grabFramebuffer();
        QTest::mouseMove(view,front);
        QTest::keyClick(view,Qt::Key_1,Qt::KeypadModifier);
        QTest::qWait(250);
        auto axis=view->grabFramebuffer();
        for(int i=0;i<4;++i) {
            QRect pane(i%2*axis.width()/2,i/2*axis.height()/2,axis.width()/2,axis.height()/2);
            QCOMPARE(axis.copy(pane)==original.copy(pane),i!=1);
        }

    }
};
QTEST_MAIN(ViewTest)
#include "viewport_test.moc"
