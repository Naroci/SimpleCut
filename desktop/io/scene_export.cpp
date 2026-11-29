#include "model_export.h"
#include <assimp/Exporter.hpp>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <QDataStream>
#include <QtEndian>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace sc {
namespace {
enum class Target { Fbx, Gltf };
constexpr float mmToMetres = 0.001f;
constexpr float mmToCentimetres = 0.1f;

float linearChannel(float s) {
    return s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
}

aiVector3D yUp(QVector3D v) { return {v.x(), v.z(), -v.y()}; }

std::unique_ptr<aiMesh> makeMesh(const Part &part, unsigned material, float unitScale) {
    auto mesh = std::make_unique<aiMesh>();
    mesh->mName.Set(part.name.toStdString());
    mesh->mMaterialIndex = material;
    mesh->mNumVertices = unsigned(part.positions.size());
    mesh->mVertices = new aiVector3D[mesh->mNumVertices];
    for (unsigned i = 0; i < mesh->mNumVertices; ++i)
        mesh->mVertices[i] = yUp(part.positions[i]) * unitScale;
    if (!part.colors.empty()) {
        mesh->mColors[0]=new aiColor4D[mesh->mNumVertices];
        for(unsigned i=0;i<mesh->mNumVertices;++i) {
            const auto &c=part.colors[i];
            mesh->mColors[0][i]={linearChannel(c.x()),linearChannel(c.y()),linearChannel(c.z()),1};
        }
    }
    if (!part.normals.empty()) {
        mesh->mNormals = new aiVector3D[mesh->mNumVertices];
        for (unsigned i = 0; i < mesh->mNumVertices; ++i)
            mesh->mNormals[i] = yUp(part.normals[i]).NormalizeSafe();
    }
    mesh->mNumFaces = unsigned(part.faceSizes.size());
    mesh->mFaces = new aiFace[mesh->mNumFaces];
    size_t corner = 0;
    for (unsigned i = 0; i < mesh->mNumFaces; ++i) {
        auto &face = mesh->mFaces[i];
        face.mNumIndices = part.faceSizes[i];
        mesh->mPrimitiveTypes |= face.mNumIndices == 3 ? aiPrimitiveType_TRIANGLE : aiPrimitiveType_POLYGON;
        face.mIndices = new unsigned[face.mNumIndices];
        std::copy_n(part.corners.begin() + corner, face.mNumIndices, face.mIndices);
        corner += face.mNumIndices;
    }
    return mesh;
}

std::unique_ptr<aiScene> makeScene(const Model &model, std::optional<QColor> base, Target target) {
    auto scene = std::make_unique<aiScene>();
    scene->mRootNode = new aiNode("SimpleCut");
    auto *root = scene->mRootNode;
    const auto count = unsigned(model.parts.size());
    scene->mNumMeshes = scene->mNumMaterials = root->mNumChildren = count;
    scene->mMeshes = new aiMesh*[count]{};
    scene->mMaterials = new aiMaterial*[count]{};
    root->mChildren = new aiNode*[count]{};
    for (unsigned i = 0; i < count; ++i) {
        const auto &part = model.parts[i];
        auto *material = scene->mMaterials[i] = new aiMaterial();
        const QColor c = part.colors.empty() ? part.materialColor.value_or(base.value_or(QColor("#bab8b3"))) : QColor(Qt::white);
        const aiString materialName("Material_" + std::to_string(i + 1));
        material->AddProperty(&materialName, AI_MATKEY_NAME);
        aiColor4D diffuse(linearChannel(c.redF()), linearChannel(c.greenF()), linearChannel(c.blueF()), 1);
        material->AddProperty(&diffuse, 1, AI_MATKEY_COLOR_DIFFUSE);
        material->AddProperty(&diffuse, 1, AI_MATKEY_BASE_COLOR);
        float metallic = 0, roughness = 1;
        material->AddProperty(&metallic, 1, AI_MATKEY_METALLIC_FACTOR);
        material->AddProperty(&roughness, 1, AI_MATKEY_ROUGHNESS_FACTOR);
        scene->mMeshes[i] = makeMesh(part, i, target == Target::Gltf ? mmToMetres : mmToCentimetres).release();
        auto *node = root->mChildren[i] = new aiNode(part.name.isEmpty() ? "Mesh_" + std::to_string(i+1) : part.name.toStdString());
        node->mParent = root;
        node->mNumMeshes = 1;
        node->mMeshes = new unsigned[1]{i};
    }
    return scene;
}

void writeBytes(QIODevice &out, QByteArrayView data) {
    if (out.write(data.data(), data.size()) != data.size())
        throw std::runtime_error(out.errorString().toStdString());
}

// Assimp 6.0.4 seeds float minima with the smallest positive double. Recompute
// them from the exported bytes so external viewers can frame positive coordinates.
void fixFloatBounds(QJsonObject &root, QByteArrayView geometry) {
    auto accessors = root["accessors"].toArray();
    const auto views = root["bufferViews"].toArray();
    for (qsizetype i = 0; i < accessors.size(); ++i) {
        auto accessor = accessors[i].toObject();
        if (accessor["componentType"].toInt() != 5126 || accessor["type"] != "VEC3") continue;
        const auto view = views.at(accessor["bufferView"].toInt()).toObject();
        const qint64 offset = view["byteOffset"].toInteger() + accessor["byteOffset"].toInteger();
        const qint64 count = accessor["count"].toInteger();
        const qint64 stride = view["byteStride"].toInteger(12);
        if (count < 1 || stride < 12 || offset < 0 || offset + (count-1)*stride + 12 > geometry.size())
            throw std::runtime_error("Ungültiger glTF-Geometriepuffer.");
        QJsonArray minimum;
        for (int axis = 0; axis < 3; ++axis) {
            float low = std::numeric_limits<float>::max();
            for (qint64 j = 0; j < count; ++j) {
                auto bits = qFromLittleEndian<quint32>(geometry.data() + offset + j*stride + axis*4);
                low = std::min(low, std::bit_cast<float>(bits));
            }
            minimum.append(low);
        }
        accessor["min"] = minimum;
        accessors[i] = accessor;
    }
    root["accessors"] = accessors;
}

void writeGltf(QIODevice &out, const aiExportDataBlob &blob, bool binary) {
    auto root = QJsonDocument::fromJson(QByteArray::fromRawData(static_cast<const char*>(blob.data), blob.size)).object();
    auto buffers = root["buffers"].toArray();
    if (buffers.size() != 1 || !blob.next || blob.next->next)
        throw std::runtime_error("glTF-Export erwartet einen Geometriepuffer.");
    auto buffer = buffers[0].toObject();
    auto &bin = *blob.next;
    if (buffer["uri"].toString() != QString::fromUtf8(bin.name.C_Str()) ||
        buffer["byteLength"].toInteger() != qint64(bin.size))
        throw std::runtime_error("Unvollständiger glTF-Geometriepuffer.");
    auto bytes = QByteArray::fromRawData(static_cast<const char*>(bin.data), qsizetype(bin.size));
    fixFloatBounds(root, bytes);
    if (binary) buffer.remove("uri");
    else buffer["uri"] = "data:application/octet-stream;base64," + QString::fromLatin1(bytes.toBase64());
    buffers[0] = buffer;
    root["buffers"] = buffers;
    auto json = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (!binary) {
        writeBytes(out, json);
        return;
    }
    json.append((4 - json.size()%4)%4, ' ');
    const int padding = (4 - bytes.size()%4)%4;
    const quint64 length = 28ull + json.size() + bytes.size() + padding;
    if (length > UINT32_MAX) throw std::runtime_error("GLB überschreitet die Formatgrenze von 4 GiB.");
    QDataStream stream(&out);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream << quint32(0x46546c67) << quint32(2) << quint32(length);
    stream << quint32(json.size()) << quint32(0x4e4f534a);
    writeBytes(out, json);
    stream << quint32(bytes.size()+padding) << quint32(0x004e4942);
    writeBytes(out, bytes);
    writeBytes(out, QByteArray(padding, char(0)));
    if (stream.status() != QDataStream::Ok) throw std::runtime_error(out.errorString().toStdString());
}

}

void writeScene(const Model &model, QIODevice &out, const QString &format, std::optional<QColor> base) {
    const bool fbx = format == "fbx";
    auto scene = makeScene(model, base, fbx ? Target::Fbx : Target::Gltf);
    Assimp::Exporter exporter;
    const char *id = fbx ? "fbx" : "gltf2";
    Assimp::ExportProperties properties;
    properties.SetPropertyString(AI_CONFIG_EXPORT_BLOB_NAME, fbx ? "scene.fbx" : "scene.gltf");
    const auto *blob = exporter.ExportToBlob(scene.get(), id, fbx ? 0u : unsigned(aiProcess_Triangulate), &properties);
    if (!blob || !blob->size) throw std::runtime_error(QString("Export %1 fehlgeschlagen: %2")
            .arg(format, QString::fromUtf8(exporter.GetErrorString())).toStdString());
    if (fbx) writeBytes(out, {static_cast<const char*>(blob->data), qsizetype(blob->size)});
    else writeGltf(out, *blob, format == "glb");
}
}
