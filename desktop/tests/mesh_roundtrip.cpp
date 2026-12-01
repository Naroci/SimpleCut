#include "io/mesh_io.h"
#include "io/export_scope.h"
#include "io/model_export.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <iostream>
#include <algorithm>
#include <stdexcept>
using namespace sc;
static void check(bool ok,const char *message) { if (!ok) throw std::runtime_error(message); }
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        if(app.arguments().value(1)=="--scene-fixtures") {
            QDir dir(app.arguments().at(2));
            auto gltf=readModel(dir.filePath("Instanzen.gltf"));
            check(gltf->parts.size()==2 && gltf->triangles.size()==6,"glTF mesh instances");
            check((gltf->maximum-QVector3D(2000,0,1000)).length()<.001f,"glTF node transform and metre conversion");
            for(size_t i=0;i<gltf->triangles.size();i+=3) {
                const auto &a=gltf->vertices[gltf->triangles[i]];
                const auto &b=gltf->vertices[gltf->triangles[i+1]];
                const auto &c=gltf->vertices[gltf->triangles[i+2]];
                check(QVector3D::dotProduct(QVector3D::normal(a.position,b.position,c.position),a.normal)>.99f,
                      "reflected glTF winding and normals");
            }
            auto package=readModel(dir.filePath("Baugruppe.3mf"));
            check(package->parts.size()==2 && package->triangles.size()==6,"3MF component instances");
            check((package->maximum-QVector3D(76.2f,25.4f,0)).length()<.001f,"3MF inch unit and component placement");
            for(auto file:{"Compressed.glb","Compressed.gltf"}) {
                auto decoded=readModel(dir.filePath(file));
                check(decoded->triangles.size()==3 && decoded->vertices.size()==3,"meshopt triangle");
                check((decoded->maximum-QVector3D(1000,0,1000)).length()<.001f,"meshopt exponential filter");
                for(auto &v:decoded->vertices)
                    check((v.normal-QVector3D(0,-1,0)).length()<.001f,"meshopt signed normalized normals");
            }
            bool invalidRangeRejected=false;
            try { readModel(dir.filePath("Invalid.gltf")); }
            catch(const std::exception &) { invalidRangeRejected=true; }
            check(invalidRangeRejected,"invalid compressed range must fail");
            auto external=readModel(dir.filePath("Production.3mf"));
            check(external->parts.size()==2 && external->triangles.size()==6,"3MF external instances");
            check(external->parts[0].name=="Plate" && (external->maximum-QVector3D(51.8f,1,0)).length()<.001f,
                  "3MF document-local IDs, name, units and composed placement");
            return 0;
        }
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
            QStringList testedFormats;
            for (const auto &filter : exportFilters()) {
                const auto suffix = exportSuffix(filter);
                if (suffix == "blend" && !app.arguments().contains("--blend")) continue;
                const auto filename=target.filePath("Modell."+suffix);
                writeModel(*model,filename,QColor("#4080c0"));
                if(suffix=="blend") {
                    auto backup=dir.filePath("Backup.blend1");
                    check(QFile::copy(filename,backup),"create Blender backup fixture");
                    check(readModel(backup)->triangles.size()==model->triangles.size(),"import numbered Blender backup");
                }
                auto reopened=readModel(filename);
                const auto error=(reopened->minimum-model->minimum).length()+(reopened->maximum-model->maximum).length();
                if(reopened->triangles.size()!=model->triangles.size() || error>1e-3f)
                    throw std::runtime_error(("Geometrie beim Wiederöffnen von "+suffix+" verändert: "+QString::number(error)).toStdString());
                for(const auto &source:model->vertices) {
                    if(!std::ranges::any_of(reopened->vertices,[&](const Vertex &v){return (v.position-source.position).length()<1e-3f;}))
                        throw std::runtime_error(("Punktposition beim Wiederöffnen von "+suffix+" verändert.").toStdString());
                }
                if(suffix!="stl") {
                    auto painted=[&](QColor expected) {return std::ranges::any_of(reopened->vertices,[&](auto &vertex){
                        auto color=vertex.material;
                        return color.w()>0 && (color.toVector3D()-QVector3D(expected.redF(),expected.greenF(),expected.blueF())).length()<.025f;
                    });};
                    if(!painted(QColor("#4080c0")) || !painted(Qt::red))
                        throw std::runtime_error(("Materialfarben beim Wiederöffnen von "+suffix+" verändert.").toStdString());
                }
                if(suffix!="stl" && suffix!="ply") {
                    QStringList names;
                    for(const auto &part:reopened->parts) names<<part.name;
                    if(!names.contains("Quad") || !names.contains("Tip"))
                        throw std::runtime_error(("Objektnamen in "+suffix+": "+names.join(", ")).toStdString());
                }
                testedFormats<<suffix;
                std::cout<<suffix.toStdString()<<" Import und Export OK"<<std::endl;
            }
            if(app.arguments().contains("--matrix")) {
                int passed=0;
                for(const auto &source:testedFormats) {
                    auto imported=readModel(target.filePath("Modell."+source));
                    for(const auto &dest:testedFormats) {
                        const auto output=dir.filePath("Konvertiert-"+source+"."+dest);
                        writeModel(*imported,output);
                        auto converted=readModel(output);
                        bool valid=converted->triangles.size()==imported->triangles.size();
                        for(const auto &v:imported->vertices)
                            valid &= std::ranges::any_of(converted->vertices,[&](const auto &point){
                                return (point.position-v.position).length()<.001f;
                            });
                        if(!valid) throw std::runtime_error(("Geometrie verändert bei "+source+" -> "+dest).toStdString());
                        ++passed;
                    }
                }
                std::cout<<passed<<" Formatkombinationen mit erneutem Import geprüft"<<std::endl;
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
