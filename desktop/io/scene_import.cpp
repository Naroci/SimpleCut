#include "scene_import.h"
#include "production_3mf.h"
#include "meshopt_gltf.h"
#include <assimp/Importer.hpp>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <QtCore/private/qzipreader_p.h>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QXmlStreamReader>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace sc {
namespace {
struct PackageInfo {
    float millimetres=1;
    QString externalRoot;
    QHash<QString,QString> names;
};

// Assimp supplies the 3MF build/component transforms and materials, but names
// meshes by resource ID and leaves the package's unit conversion to the caller.
PackageInfo packageInfo(QZipReader &zip) {
    QXmlStreamReader rels(zip.fileData("_rels/.rels"));
    QString target;
    while(!rels.atEnd()) {
        rels.readNext();
        if(rels.isStartElement() && rels.name()==u"Relationship" &&
           rels.attributes().value("Type").endsWith(u"/3dmodel")) {
            target=rels.attributes().value("Target").toString();
            if(target.startsWith('/')) target.remove(0,1);
            break;
        }
    }
    if(target.isEmpty()) throw std::runtime_error("The 3MF package has no reference to a print model.");
    QXmlStreamReader xml(zip.fileData(QDir::cleanPath(target)));
    PackageInfo info;
    while(!xml.atEnd()) {
        xml.readNext();
        if(!xml.isStartElement()) continue;
        const auto attr=xml.attributes();
        if(xml.name()==u"model") info.millimetres=modelUnit3mf(attr.value("unit"));
        if((xml.name()==u"component" || xml.name()==u"item") && attr.hasAttribute(production3mfNamespace,u"path")) {
            info.externalRoot=QDir::cleanPath(target);
            break;
        }
        if(xml.name()==u"object") info.names.insert(attr.value("id").toString(),attr.value("name").toString());
    }
    if(xml.hasError()) throw std::runtime_error(xml.errorString().toStdString());
    return info;
}

float displayChannel(float n,bool linear) {
    n=std::clamp(n,0.f,1.f);
    return !linear ? n : n<=.0031308f ? 12.92f*n : 1.055f*std::pow(n,1.f/2.4f)-.055f;
}

QMatrix4x4 matrixOf(const aiMatrix4x4 &m) {
    return {m.a1,m.a2,m.a3,m.a4,m.b1,m.b2,m.b3,m.b4,m.c1,m.c2,m.c3,m.c4,m.d1,m.d2,m.d3,m.d4};
}

struct MeshData {
    Part part;
    std::vector<uint32_t> triangles;
};

void appendNode(Model &model,const aiNode &node,const QMatrix4x4 &parent,const std::vector<MeshData> &meshes,
                const PackageInfo &package) {
    const auto matrix=parent*matrixOf(node.mTransformation);
    const auto normals=matrix.normalMatrix();
    for(unsigned i=0;i<node.mNumMeshes;++i) {
        const auto &data=meshes.at(node.mMeshes[i]);
        if(data.triangles.empty()) continue;
        auto part=data.part;
        const auto nodeName=QString::fromUtf8(node.mName.C_Str());
        auto name=package.names.value(part.name);
        if(name.isEmpty()) name=nodeName;
        if(!name.isEmpty()) part.name=name;
        if(node.mNumMeshes>1) part.name+=QString("_%1").arg(i+1);
        for(auto &p:part.positions) {
            p=matrix.map(p);
            if(!std::isfinite(p.x()) || !std::isfinite(p.y()) || !std::isfinite(p.z()))
                throw std::runtime_error("The model contains invalid world coordinates.");
        }
        for(auto &n:part.normals) n=transformNormal(normals,n);
        if(matrix.determinant()<0) {
            auto triangles=data.triangles;
            for(size_t j=0;j<triangles.size();j+=3) std::swap(triangles[j+1],triangles[j+2]);
            auto first=part.corners.begin();
            for(auto count:part.faceSizes) {std::reverse(first,first+count); first+=count;}
            appendPart(model,std::move(part),triangles);
        } else appendPart(model,std::move(part),data.triangles);
    }
    for(unsigned i=0;i<node.mNumChildren;++i) appendNode(model,*node.mChildren[i],matrix,meshes,package);
}
}

std::shared_ptr<Model> readSceneModel(const QString &path,const QString &format) {
    const bool sceneUnits=format=="gltf" || format=="glb" || format=="fbx";
    PackageInfo package;
    if(format=="3mf") {
        QZipReader zip(path);
        package=packageInfo(zip);
        if(!package.externalRoot.isEmpty()) return readProduction3mf(zip,package.externalRoot);
    }
    Assimp::Importer reader;
    const auto flags=aiProcess_JoinIdenticalVertices|aiProcess_GenSmoothNormals|aiProcess_ValidateDataStructure;
    QByteArray unpacked;
    if(format=="gltf" || format=="glb") unpacked=unpackMeshoptGltf(path,format=="glb");
    auto scene=unpacked.isEmpty() ? reader.ReadFile(QFileInfo(path).absoluteFilePath().toUtf8().constData(),flags)
                                  : reader.ReadFileFromMemory(unpacked.constData(),unpacked.size(),flags,"glb");
    unpacked.clear();
    if(!scene) throw std::runtime_error(reader.GetErrorString());
    std::vector<MeshData> meshes(scene->mNumMeshes);
    for(unsigned i=0;i<scene->mNumMeshes;++i) {
        const auto &mesh=*scene->mMeshes[i];
        if(!(mesh.mPrimitiveTypes&(aiPrimitiveType_TRIANGLE|aiPrimitiveType_POLYGON))) continue;
        const auto &mat=*scene->mMaterials[mesh.mMaterialIndex];
        aiColor4D color;
        std::optional<QColor> material;
        if(format!="ply" && std::string_view(mat.GetName().C_Str())!=AI_DEFAULT_MATERIAL_NAME &&
           (mat.Get(AI_MATKEY_BASE_COLOR,color)==AI_SUCCESS || mat.Get(AI_MATKEY_COLOR_DIFFUSE,color)==AI_SUCCESS))
            material=QColor::fromRgbF(displayChannel(color.r,sceneUnits),displayChannel(color.g,sceneUnits),displayChannel(color.b,sceneUnits));
        auto &part=meshes[i].part;
        part=copyPolygons(mesh,material);
        if(mesh.HasVertexColors(0)) {
            part.colors.reserve(mesh.mNumVertices);
            for(unsigned j=0;j<mesh.mNumVertices;++j) {
                auto c=mesh.mColors[0][j];
                if(sceneUnits && material) { c.r*=color.r; c.g*=color.g; c.b*=color.b; }
                part.colors.emplace_back(displayChannel(c.r,sceneUnits),displayChannel(c.g,sceneUnits),displayChannel(c.b,sceneUnits),1);
            }
        }
    }
    scene=reader.ApplyPostProcessing(aiProcess_Triangulate);
    if(!scene || !scene->mRootNode) throw std::runtime_error("Could not triangulate the scene.");
    for(unsigned i=0;i<scene->mNumMeshes;++i) {
        const auto &mesh=*scene->mMeshes[i];
        auto &indices=meshes.at(i).triangles;
        for(unsigned j=0;j<mesh.mNumFaces;++j) {
            const auto &f=mesh.mFaces[j];
            if(f.mNumIndices==3) indices.insert(indices.end(),f.mIndices,f.mIndices+3);
        }
    }
    QMatrix4x4 basis;
    if(sceneUnits) {
        basis.rotate(90,1,0,0); // Scene Y-up to SimpleCut Z-up.
        basis.scale(format=="fbx"?10.f:1000.f); // Assimp FBX normalizes its root to centimetres.
    } else basis.scale(package.millimetres);
    auto result=std::make_shared<Model>();
    appendNode(*result,*scene->mRootNode,basis,meshes,package);
    if(result->triangles.empty()) throw std::runtime_error("The file contains no renderable mesh faces.");
    return result;
}
}
