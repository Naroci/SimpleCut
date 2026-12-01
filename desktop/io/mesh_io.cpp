#include "mesh_io.h"
#include "scene_import.h"
#include "model_export.h"
#include <assimp/Importer.hpp>
#include <assimp/material.h>
#include <assimp/DefaultIOSystem.h>
#include <assimp/MemoryIOWrapper.h>
#include <QCryptographicHash>
#include <QDir>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <QDataStream>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QTextStream>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace sc {
namespace {
void fail(const QString &message) { throw std::runtime_error(message.toStdString()); }

QVector3D vector(const aiVector3D &v) { return {v.x, v.y, v.z}; }

bool hasSurface(const aiMesh &mesh) {
    return (mesh.mPrimitiveTypes & (aiPrimitiveType_TRIANGLE | aiPrimitiveType_POLYGON)) != 0;
}

// Loading mtllib changes Assimp's active material even before the first usemtl.
// Load declarations first and restore the initial unassigned state explicitly.
class ObjFiles final : public Assimp::IOSystem {
public:
    ObjFiles(const QString &path,QByteArray bytes) : path(QFileInfo(path).absoluteFilePath()) {
        if (!bytes.contains("mtllib")) { source=std::move(bytes); return; }
        QByteArray body,libraries;
        body.reserve(bytes.size());
        qsizetype pos=0;
        while (pos<bytes.size()) {
            auto end=bytes.indexOf('\n',pos);
            if (end<0) end=bytes.size();
            QByteArrayView line(bytes.constData()+pos,end-pos);
            QByteArrayView trimmed=line.trimmed();
            if (trimmed.startsWith("mtllib ") || trimmed.startsWith("mtllib\t")) {
                libraries.append(line); libraries+='\n';
            } else {
                body.append(line); body+='\n';
            }
            pos=end+1;
        }
        if(libraries.isEmpty()) { source=std::move(bytes); return; }
        missing="__SimpleCut_no_material";
        while(bytes.contains(missing)) missing+='_';
        source=libraries+"usemtl "+missing+"\n"+body;
    }
    bool Exists(const char *name) const override { return native.Exists(name); }
    char getOsSeparator() const override { return native.getOsSeparator(); }
    Assimp::IOStream *Open(const char *name,const char *mode) override {
        if(QFileInfo(QString::fromUtf8(name)).absoluteFilePath()==path)
            return new Assimp::MemoryIOStream(reinterpret_cast<const uint8_t*>(source.constData()),size_t(source.size()));
        return native.Open(name,mode);
    }
    void Close(Assimp::IOStream *s) override { delete s; }
    QByteArray missing;
private:
    QString path;
    QByteArray source;
    Assimp::DefaultIOSystem native;
};

std::optional<QColor> diffuseColor(const aiScene &scene,const aiMesh &mesh,const QByteArray &unassigned) {
    const auto *material=scene.mMaterials[mesh.mMaterialIndex];
    aiString name;
    material->Get(AI_MATKEY_NAME,name);
    if (name.length==0 || QByteArrayView(name.C_Str())==unassigned) return {};
    aiColor3D c(0.8f,0.8f,0.8f);
    material->Get(AI_MATKEY_COLOR_DIFFUSE,c);
    return QColor::fromRgbF(std::clamp(c.r,0.f,1.f),std::clamp(c.g,0.f,1.f),std::clamp(c.b,0.f,1.f));
}

} // namespace

Part copyPolygons(const aiMesh &mesh,std::optional<QColor> material) {
    Part part;
    part.materialColor=material;
    part.name = QString::fromUtf8(mesh.mName.C_Str()).simplified();
    part.positions.reserve(mesh.mNumVertices);
    for (unsigned i = 0; i < mesh.mNumVertices; ++i) {
        const auto p = vector(mesh.mVertices[i]);
        if (!std::isfinite(p.x()) || !std::isfinite(p.y()) || !std::isfinite(p.z()))
            fail("The model contains invalid coordinates.");
        part.positions.push_back(p);
        if (mesh.HasNormals()) part.normals.push_back(vector(mesh.mNormals[i]));
    }
    for (unsigned i = 0; i < mesh.mNumFaces; ++i) {
        const auto &f = mesh.mFaces[i];
        if (f.mNumIndices < 3) continue;
        part.faceSizes.push_back(f.mNumIndices);
        part.corners.insert(part.corners.end(), f.mIndices, f.mIndices + f.mNumIndices);
    }
    return part;
}

namespace {
QString materialName(const QColor &c) { return "color_"+c.name(QColor::HexRgb).mid(1); }

QString writeMaterials(const Model &model,const QString &path,std::optional<QColor> base) {
    QByteArray data;
    QSet<QString> written;
    for (const auto &part : model.parts) {
        auto color=part.materialColor ? part.materialColor : base;
        if (!color) continue;
        auto name=materialName(*color);
        if (written.contains(name)) continue;
        written.insert(name);
        data+="newmtl "+name.toUtf8()+"\nKd "+QByteArray::number(color->redF(),'g',8)+" "
             +QByteArray::number(color->greenF(),'g',8)+" "+QByteArray::number(color->blueF(),'g',8)+"\n\n";
    }
    if (data.isEmpty()) return {};
    // Immutable sidecars keep the previous OBJ valid while its replacement is being written.
    const auto hash=QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex();
    QString name="simplecut-"+QString::fromLatin1(hash.left(20))+".mtl";
    auto target=QFileInfo(path).dir().filePath(name);
    QFile existing(target);
    if (existing.exists()) {
        if (existing.open(QIODevice::ReadOnly) && existing.readAll()==data) return name;
        fail("Existing material file has different contents: "+target);
    }
    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly) || file.write(data)!=data.size() || !file.commit()) fail(file.errorString());
    return name;
}

void writeObj(const Model &model, QIODevice &device, const QString &library,std::optional<QColor> base) {
    QTextStream out(&device);
    out.setLocale(QLocale::c());
    out.setRealNumberPrecision(9);
    if (!library.isEmpty()) out << "mtllib " << library << '\n';
    uint64_t positionBase = 1, normalBase = 1;
    std::vector<const Part*> parts;
    for (const auto &part : model.parts) parts.push_back(&part);
    std::stable_partition(parts.begin(),parts.end(),[](const Part *part){return !part->materialColor;});
    for (auto *entry : parts) {
        const auto &part=*entry;
        out << "o " << (part.name.isEmpty() ? QStringLiteral("Mesh") : part.name) << '\n';
        for (const auto &v : part.positions) out << "v " << v.x() << ' ' << v.y() << ' ' << v.z() << '\n';
        for (const auto &n : part.normals) out << "vn " << n.x() << ' ' << n.y() << ' ' << n.z() << '\n';
        const auto color=part.materialColor ? part.materialColor : base;
        if (color) out << "usemtl " << materialName(*color) << '\n';
        size_t corner = 0;
        for (const auto size : part.faceSizes) {
            out << 'f';
            for (unsigned k = 0; k < size; ++k) {
                const auto index = part.corners[corner++];
                out << ' ' << qulonglong(positionBase + index);
                if (!part.normals.empty()) out << "//" << qulonglong(normalBase + index);
            }
            out << '\n';
        }
        positionBase += part.positions.size();
        normalBase += part.normals.size();
    }
    out.flush();
    if (out.status() != QTextStream::Ok) fail("Could not write the OBJ file.");
}

void writeStl(const Model &model, QIODevice &device) {
    QDataStream out(&device);
    out.setByteOrder(QDataStream::LittleEndian);
    out.setFloatingPointPrecision(QDataStream::SinglePrecision);
    const QByteArray header = QByteArray("SimpleCut").leftJustified(80, '\0');
    out.writeRawData(header.constData(), header.size());
    out << quint32(model.triangles.size() / 3);
    for (size_t i = 0; i < model.triangles.size(); i += 3) {
        const auto &a = model.vertices[model.triangles[i]].position;
        const auto &b = model.vertices[model.triangles[i+1]].position;
        const auto &c = model.vertices[model.triangles[i+2]].position;
        const auto n = QVector3D::normal(a,b,c);
        for (const auto &v : {n,a,b,c}) out << v.x() << v.y() << v.z();
        out << quint16(0);
    }
    if (out.status() != QDataStream::Ok) fail("Could not write the STL file.");
}
}

std::shared_ptr<Model> readModel(const QString &path) {
    const auto suffix = QFileInfo(path).suffix().toLower().toLatin1();
    // Blender appends its backup generation to the original extension (e.g. .blend1).
    if(suffix=="blend" || (suffix.startsWith("blend") && suffix.size()>5 &&
       std::all_of(suffix.begin()+5,suffix.end(),[](char c){return c>='0' && c<='9';})))
        return readBlend(path);
    if(suffix=="ply" || suffix=="gltf" || suffix=="glb" || suffix=="3mf" || suffix=="fbx")
        return readSceneModel(path,QString::fromLatin1(suffix));
    if(suffix!="obj" && suffix!="stl") fail("Unsupported 3D file format: "+QString::fromLatin1(suffix));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) fail(file.errorString());
    Assimp::Importer reader;
    reader.SetPropertyFloat(AI_CONFIG_PP_GSN_MAX_SMOOTHING_ANGLE,48.f);
    const unsigned normals = suffix == "stl" ? aiProcess_ForceGenNormals : 0;
    const unsigned flags=normals | aiProcess_GenSmoothNormals | aiProcess_JoinIdenticalVertices | aiProcess_ValidateDataStructure;
    const aiScene *scene = nullptr;
    QByteArray unassigned=AI_DEFAULT_MATERIAL_NAME;
    if (suffix=="obj") {
        // Assimp resolves mtllib relative to the real source path.
        auto *files=new ObjFiles(path,file.readAll());
        if (!files->missing.isEmpty()) unassigned=files->missing;
        reader.SetIOHandler(files);
        scene=reader.ReadFile(QFileInfo(path).absoluteFilePath().toUtf8().constData(),flags);
    } else {
        auto bytes=file.readAll();
        if (file.error()!=QFileDevice::NoError) fail(file.errorString());
        scene=reader.ReadFileFromMemory(bytes.constData(),bytes.size(),flags,"stl");
    }
    if (!scene) fail(QString::fromUtf8(reader.GetErrorString()));
    auto model = std::make_shared<Model>();
    for (unsigned i = 0; i < scene->mNumMeshes; ++i) {
        const auto &mesh=*scene->mMeshes[i];
        if (hasSurface(mesh)) model->parts.push_back(copyPolygons(mesh,suffix=="obj"?diffuseColor(*scene,mesh,unassigned):std::nullopt));
    }
    size_t partIndex=0;
    scene = reader.ApplyPostProcessing(aiProcess_Triangulate);
    if (!scene) fail(QString::fromUtf8(reader.GetErrorString()));
    for (unsigned i = 0; i < scene->mNumMeshes; ++i) {
        const auto &mesh = *scene->mMeshes[i];
        if (!hasSurface(mesh)) continue;
        const auto base = model->vertices.size();
        if (base + mesh.mNumVertices > UINT32_MAX) fail("The model has too many vertices for the viewport.");
        auto &part=model->parts.at(partIndex++);
        const auto triangleStart=model->triangles.size();
        QVector4D material;
        if (auto c=part.materialColor) material={c->redF(),c->greenF(),c->blueF(),1};
        size_t corner=0;
        for (const auto count : part.faceSizes) {
            for (uint32_t j=0;j<count;++j) {
                model->edges.push_back(uint32_t(base+part.corners[corner+j]));
                model->edges.push_back(uint32_t(base+part.corners[corner+(j+1)%count]));
            }
            corner+=count;
        }
        for (unsigned j = 0; j < mesh.mNumVertices; ++j) {
            const auto p = vector(mesh.mVertices[j]);
            if (model->vertices.empty()) model->minimum = model->maximum = p;
            for (int axis = 0; axis < 3; ++axis) {
                model->minimum[axis] = std::min(model->minimum[axis], p[axis]);
                model->maximum[axis] = std::max(model->maximum[axis], p[axis]);
            }
            model->vertices.push_back({p, mesh.HasNormals() ? vector(mesh.mNormals[j]) : QVector3D(0,0,1),material});
        }
        for (unsigned j = 0; j < mesh.mNumFaces; ++j) {
            const auto &f = mesh.mFaces[j];
            if (f.mNumIndices == 3)
                for (unsigned k = 0; k < 3; ++k) model->triangles.push_back(uint32_t(base + f.mIndices[k]));
        }
        part.triangleIndexCount=model->triangles.size()-triangleStart;
    }
    if (model->triangles.empty()) fail("The file contains no renderable faces.");
    return model;
}

namespace {
struct ExportFormat { const char *extension; const char *filter; };
constexpr ExportFormat formats[]{
    {"stl","STL (*.stl)"}, {"obj","Wavefront OBJ (*.obj)"}, {"ply","Stanford PLY (*.ply)"},
    {"gltf","glTF 2.0 (*.gltf)"}, {"glb","glTF Binary (*.glb)"}, {"3mf","3D Manufacturing Format (*.3mf)"},
    {"fbx","FBX (*.fbx)"}, {"blend","Blender (*.blend)"}
};
}

QString modelOpenFilter() {
    QStringList patterns;
    for(const auto &format:formats) {
        const auto suffix=QString::fromLatin1(format.extension);
        patterns<<"*."+suffix<<"*."+suffix.toUpper();
    }
    return "3D Models ("+patterns.join(' ')+");;All Files (*)";
}

QStringList exportFilters() {
    QStringList result;
    for (const auto &format : formats) result << QString::fromLatin1(format.filter);
    return result;
}

QString exportSuffix(const QString &filter) {
    for (const auto &format : formats)
        if (filter == QLatin1StringView(format.filter)) return QString::fromLatin1(format.extension);
    return {};
}

void writeModel(const Model &model, const QString &path,std::optional<QColor> baseColor) {
    const auto format = QFileInfo(path).suffix().toLower();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) fail(file.errorString());
    if (format == "obj") writeObj(model,file,writeMaterials(model,path,baseColor),baseColor);
    else if (format == "stl") writeStl(model,file);
    else if (format == "ply") writePly(model,file,baseColor);
    else if (format == "3mf") write3mf(model,file,baseColor);
    else if (format == "blend") writeBlend(model,file,baseColor);
    else if (format == "fbx" || format == "gltf" || format == "glb") writeScene(model,file,format,baseColor);
    else fail("Unsupported export extension: "+format);
    if (!file.commit()) fail(file.errorString());
}
}
