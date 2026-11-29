#include "io/mesh_io.h"
#include "io/export_scope.h"
#include "io/model_export.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>
using namespace sc;
static void check(bool ok,const char *message) { if (!ok) throw std::runtime_error(message); }
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        QTemporaryDir dir;
        auto path=dir.filePath("Test mit Umlaut ä.obj");
        QFile f(path); check(f.open(QIODevice::WriteOnly),"fixture");
        QFile mtl(dir.filePath("material.mtl")); check(mtl.open(QIODevice::WriteOnly),"mtl");
        mtl.write("newmtl Red\nKd 1 0 0\n"); mtl.close();
        f.write("mtllib material.mtl\no Quad\nv 2 3 4\nv 4 3 4\nv 4 5 4\nv 2 5 4\nf -4 -3 -2 -1\no Tip\nusemtl Red\nv 3 4 6\nf 1 2 5\n");
        f.close();
        auto model=readModel(path);
        check(model->parts.size()==2 && model->triangles.size()==9,"parts and triangles");
        check(!model->parts[0].materialColor && model->parts[1].materialColor==QColor(Qt::red),"material assignments");
        check(model->edges.size()==14,"original polygon wireframe");
        auto colored=dir.filePath("colored.obj");
        writeModel(*model,colored,QColor(Qt::blue));
        auto painted=readModel(colored);
        check(painted->parts[0].materialColor==QColor(Qt::blue) && painted->parts[1].materialColor==QColor(Qt::red),"fallback only on unassigned faces");
        for(auto ext : {"obj","stl"}) {
            auto out=dir.filePath(QString("export.")+ext);
            writeModel(*model,out);
            auto copy=readModel(out);
            check(copy->triangles.size()==9 && copy->minimum==model->minimum && copy->maximum==model->maximum,"geometry round trip");
            if (QString(ext)=="obj") check(copy->parts.size()==2 && copy->parts[0].faceSizes[0]==4,"OBJ quad preservation");
        }
        auto subset=selectedGeometry(*model,std::array{2,0,0});
        check(subset.triangles.size()==6 && subset.parts.size()==2,"partial multi-object selection");
        check(subset.parts[1].materialColor==QColor(Qt::red),"selection material");
        writeModel(subset,dir.filePath("Auswahl.obj"));
        check(readModel(dir.filePath("Auswahl.obj"))->triangles.size()==6,"selection export");
        check(selectedGeometry(*model,std::array{1,0}).parts.front().faceSizes.front()==4,"whole selected quad");
        auto names=collectionNames(*model,"Modell.v2.obj","obj");
        check(names==QStringList{"Modell.v2.Quad.obj","Modell.v2.Tip.obj"},"collection filenames");
        writeCollection(*model,"Modell.v2.obj","obj",QDir(dir.path()));
        for(size_t i=0;i<model->parts.size();++i) {
            auto part=readModel(dir.filePath(names[i]));
            check(part->parts.size()==1 && part->parts.front().positions==model->parts[i].positions,
                  "one object per file in original coordinates");
        }
        bool refused=false;
        try { writeCollection(*model,"Modell.v2.obj","obj",QDir(dir.path())); }
        catch(const std::exception &) {refused=true;}
        check(refused,"existing collection protected");
        Model duplicate=*model;
        duplicate.parts[0].name="Arm/L"; duplicate.parts[1].name="arm:l";
        check(collectionNames(duplicate,"Modell.stl","stl")==QStringList{"Modell.Arm_L.stl","Modell.arm_l_2.stl"},
              "portable unique filenames");
        if (argc > 1) {
            const QDir target(app.arguments().at(1));
            for (const auto &filter : exportFilters()) {
                const auto suffix = exportSuffix(filter);
                if (suffix == "blend" && !app.arguments().contains("--blend")) continue;
                writeModel(*model, target.filePath("Modell." + suffix), QColor("#4080c0"));
            }
        }
        auto blend = dir.filePath("vorhanden.blend");
        QFile original(blend);
        check(original.open(QIODevice::WriteOnly), "previous export fixture");
        original.write("previous"); original.close();
        qputenv("SIMPLECUT_BLENDER", dir.filePath("missing-blender").toUtf8());
        bool reportedFailure = false;
        try { writeModel(*model, blend); }
        catch (const std::exception &) { reportedFailure = true; }
        check(reportedFailure && original.open(QIODevice::ReadOnly) && original.readAll()=="previous",
              "failed conversion must preserve the prior file");
        QFile bad(dir.filePath("empty.stl")); check(bad.open(QIODevice::WriteOnly),"empty fixture"); bad.close();
        try { readModel(bad.fileName()); } catch(const std::exception &) { return 0; }
        throw std::runtime_error("empty mesh accepted");
    } catch (const std::exception &e) { std::cerr<<e.what()<<'\n'; return 1; }
}
