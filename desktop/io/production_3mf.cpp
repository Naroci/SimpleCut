#include "production_3mf.h"
#include <QtCore/private/qzipreader_p.h>
#include <QDir>
#include <QXmlStreamReader>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace sc {
namespace {
using Attr=QXmlStreamAttributes;
using Key=std::pair<QString,unsigned>;
struct Link { Key key; QMatrix4x4 transform; };
struct Object { Part mesh; std::vector<Link> children; unsigned palette=0,index=0; };
struct Document {
    std::map<unsigned,Object> objects;
    std::map<unsigned,std::vector<QColor>> palettes;
    std::vector<Link> build;
};
[[noreturn]] void invalid(const QString &message) { throw std::runtime_error(message.toStdString()); }
unsigned number(QStringView value) {
    bool ok;
    auto n=value.toUInt(&ok);
    if(!ok) invalid("Invalid 3MF resource or vertex index.");
    return n;
}
float scalar(QStringView value) {
    bool ok;
    auto n=value.toFloat(&ok);
    if(!ok || !std::isfinite(n)) invalid("Invalid 3MF coordinate.");
    return n;
}
Link link(const Attr &a,const QString &path,float unit) {
    QString file=path;
    if(auto external=a.value(production3mfNamespace,u"path"); !external.isEmpty()) {
        file=QDir::cleanPath(external.toString().mid(external.startsWith('/')?1:0));
    }
    Link result{{file,number(a.value("objectid"))},{}};
    if(a.hasAttribute("transform")) {
        auto values=a.value("transform").toString().simplified().split(' ');
        if(values.size()!=12) invalid("Invalid 3MF component transform.");
        for(int col=0;col<4;++col) for(int row=0;row<3;++row)
            result.transform(row,col)=scalar(values[col*3+row])*(col==3?unit:1.f);
    }
    return result;
}

Document readDocument(QZipReader &zip,const QString &path) {
    QXmlStreamReader xml(zip.fileData(path));
    Document doc;
    if(!xml.readNextStartElement() || xml.name()!=u"model") invalid("Missing or invalid 3MF model part: "+path);
    auto unit=modelUnit3mf(xml.attributes().value("unit"));
    Object *object=nullptr;
    std::vector<QColor> *palette=nullptr;
    while(!xml.atEnd()) {
        xml.readNext();
        auto tag=xml.name();
        if(xml.isEndElement()) {
            if(tag==u"object") object=nullptr;
            if(tag==u"basematerials" || tag==u"colorgroup") palette=nullptr;
        }
        if(!xml.isStartElement()) continue;
        const auto a=xml.attributes();
        if(tag==u"object") {
            auto id=number(a.value("id"));
            auto [it,added]=doc.objects.try_emplace(id);
            if(!added) invalid("Duplicate 3MF object ID in "+path);
            object=&it->second;
            object->mesh.name=a.value("name").toString();
            if(a.hasAttribute("pid")) object->palette=number(a.value("pid"));
            if(a.hasAttribute("pindex")) object->index=number(a.value("pindex"));
        } else if(tag==u"basematerials" || tag==u"colorgroup") {
            palette=&doc.palettes[number(a.value("id"))];
        } else if(palette && (tag==u"base" || tag==u"color")) {
            palette->push_back(QColor(a.value(tag==u"base"?"displaycolor":"color").left(7).toString()));
        } else if(tag==u"item") {
            doc.build.push_back(link(a,path,unit));
        } else if(object) {
            auto &part=object->mesh;
            if(tag==u"component") object->children.push_back(link(a,path,unit));
            else if(tag==u"vertex") part.positions.emplace_back(scalar(a.value("x"))*unit,scalar(a.value("y"))*unit,scalar(a.value("z"))*unit);
            else if(tag==u"triangle") {
                for(auto key:{"v1","v2","v3"}) {
                    auto idx=number(a.value(key));
                    if(idx>=part.positions.size()) invalid("3MF triangle references a missing vertex.");
                    part.corners.push_back(idx);
                }
                part.faceSizes.push_back(3);
            }
        }
    }
    if(xml.hasError()) invalid(path+": "+xml.errorString());
    return doc;
}
}
float modelUnit3mf(QStringView unit) {
    if(unit.isEmpty() || unit==u"millimeter") return 1;
    if(unit==u"micron") return .001f;
    if(unit==u"centimeter") return 10;
    if(unit==u"meter") return 1000;
    if(unit==u"inch") return 25.4f;
    if(unit==u"foot") return 304.8f;
    invalid("Unknown 3MF length unit.");
}

std::shared_ptr<Model> readProduction3mf(QZipReader &zip,const QString &root) {
    std::map<QString,Document> documents;
    documents.emplace(root,readDocument(zip,root));
    auto result=std::make_shared<Model>();
    std::set<Key> active;
    auto append=[&](auto &self,const Link &item,const QMatrix4x4 &parent)->void {
        const auto &[file,id]=item.key;
        if(active.size()>=256 || !active.insert(item.key).second) invalid("Invalid recursive 3MF assembly.");
        auto [doc,added]=documents.try_emplace(file);
        if(added) doc->second=readDocument(zip,file);
        auto it=doc->second.objects.find(id);
        if(it==doc->second.objects.end()) invalid(QString("Missing 3MF object %1 in %2").arg(id).arg(file));
        const auto &object=it->second;
        const auto world=parent*item.transform;
        if(!object.mesh.corners.empty()) {
            auto part=object.mesh;
            if(result->vertices.size()+part.positions.size()>UINT32_MAX) invalid("The model has too many vertices for the viewport.");
            if(part.name.isEmpty()) part.name=QFileInfo(file).completeBaseName()+QString("_%1").arg(id);
            auto palette=doc->second.palettes.find(object.palette);
            if(palette!=doc->second.palettes.end() && object.index<palette->second.size())
                part.materialColor=palette->second[object.index];
            for(auto &p:part.positions) {
                p=world.map(p);
                if(!std::isfinite(p.x()) || !std::isfinite(p.y()) || !std::isfinite(p.z())) invalid("Invalid transformed 3MF vertex.");
            }
            part.normals.resize(part.positions.size());
            const bool mirror=world.determinant()<0;
            for(size_t i=0;i<part.corners.size();i+=3) {
                if(mirror) std::swap(part.corners[i+1],part.corners[i+2]);
                auto a=part.corners[i],b=part.corners[i+1],c=part.corners[i+2];
                auto n=QVector3D::crossProduct(part.positions[b]-part.positions[a],part.positions[c]-part.positions[a]);
                part.normals[a]+=n; part.normals[b]+=n; part.normals[c]+=n;
            }
            for(auto &n:part.normals) n.normalize();
            auto triangles=part.corners;
            appendPart(*result,std::move(part),triangles);
        }
        for(const auto &child:object.children) self(self,child,world);
        active.erase(item.key);
    };
    for(const auto &item:documents.at(root).build) append(append,item,{});
    if(result->triangles.empty()) invalid("The 3MF build contains no renderable mesh faces.");
    return result;
}
}
