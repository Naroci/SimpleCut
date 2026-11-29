#include "model_export.h"
#include <QtCore/private/qzipwriter_p.h>
#include <QBuffer>
#include <QDataStream>
#include <QXmlStreamWriter>
#include <algorithm>
#include <array>
#include <map>
#include <stdexcept>

namespace sc {
void writePly(const Model &model, QIODevice &out, std::optional<QColor> base) {
    size_t vertices = 0, faces = 0;
    bool wide = false;
    const bool colored = base.has_value() || std::ranges::any_of(model.parts, [](const Part &p){ return p.materialColor.has_value() || !p.colors.empty(); });
    for (const auto &part : model.parts) {
        vertices += part.positions.size();
        faces += part.faceSizes.size();
        wide |= std::ranges::any_of(part.faceSizes, [](auto n){ return n > 255; });
    }
    QByteArray header = "ply\nformat binary_little_endian 1.0\nelement vertex " + QByteArray::number(qulonglong(vertices))
            + "\nproperty float x\nproperty float y\nproperty float z\n";
    const bool normals = std::ranges::all_of(model.parts, [](const Part &p){ return p.normals.size() == p.positions.size(); });
    if (normals) header += "property float nx\nproperty float ny\nproperty float nz\n";
    if (colored) header += "property uchar red\nproperty uchar green\nproperty uchar blue\n";
    header += "element face " + QByteArray::number(qulonglong(faces)) + "\nproperty list "
            + (wide ? "uint" : "uchar") + " uint vertex_indices\nend_header\n";
    if (out.write(header) != header.size()) throw std::runtime_error(out.errorString().toStdString());
    QDataStream stream(&out);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.setFloatingPointPrecision(QDataStream::SinglePrecision);
    for (const auto &part : model.parts) {
        auto c = part.materialColor.value_or(base.value_or(QColor("#bab8b3")));
        for (size_t i = 0; i < part.positions.size(); ++i) {
            const auto &v = part.positions[i];
            stream << v.x() << v.y() << v.z();
            if (normals) {
                const auto &n = part.normals[i];
                stream << n.x() << n.y() << n.z();
            }
            if(!part.colors.empty()) {const auto rgb=part.colors[i]; c=QColor::fromRgbF(rgb.x(),rgb.y(),rgb.z());}
            if (colored) stream << quint8(c.red()) << quint8(c.green()) << quint8(c.blue());
        }
    }
    quint32 offset = 0;
    for (const auto &part : model.parts) {
        size_t corner = 0;
        for (auto count : part.faceSizes) {
            if (wide) stream << quint32(count); else stream << quint8(count);
            for (unsigned j = 0; j < count; ++j) stream << quint32(offset + part.corners[corner++]);
        }
        offset += quint32(part.positions.size());
    }
    if (stream.status() != QDataStream::Ok) throw std::runtime_error("PLY konnte nicht geschrieben werden.");
}

namespace {
void writeMeshXml(QXmlStreamWriter &xml, const Part &part, const Model &model, size_t firstIndex, size_t firstVertex) {
    xml.writeStartElement("mesh");
    xml.writeStartElement("vertices");
    // 3MF topology uses shared points, including across normal seams in OBJ/STL.
    std::map<std::array<float, 3>, quint32> unique;
    std::vector<quint32> indices;
    indices.reserve(part.positions.size());
    for (const auto &v : part.positions) {
        auto [entry, inserted] = unique.try_emplace({v.x(),v.y(),v.z()}, quint32(unique.size()));
        indices.push_back(entry->second);
        if (inserted) {
            xml.writeEmptyElement("vertex");
            xml.writeAttribute("x", QString::number(v.x(),'g',9));
            xml.writeAttribute("y", QString::number(v.y(),'g',9));
            xml.writeAttribute("z", QString::number(v.z(),'g',9));
        }
    }
    xml.writeEndElement();
    xml.writeStartElement("triangles");
    for (size_t i = firstIndex; i < firstIndex + part.triangleIndexCount; i += 3) {
        xml.writeEmptyElement("triangle");
        for (unsigned k = 0; k < 3; ++k)
            xml.writeAttribute(QString("v%1").arg(k+1), QString::number(indices.at(model.triangles.at(i+k)-firstVertex)));
    }
    xml.writeEndElement();
    xml.writeEndElement();
}
}

void write3mf(const Model &model, QIODevice &out, std::optional<QColor> base) {
    QByteArray document;
    QXmlStreamWriter xml(&document);
    xml.writeStartDocument();
    xml.writeStartElement("model");
    xml.writeDefaultNamespace("http://schemas.microsoft.com/3dmanufacturing/core/2015/02");
    xml.writeAttribute("unit","millimeter");
    xml.writeAttribute("xml:lang","de-DE");
    xml.writeStartElement("resources");
    QList<QColor> colors;
    for (const auto &part : model.parts) {
        auto c = part.materialColor ? part.materialColor : base;
        if (c && !colors.contains(*c)) colors.append(*c);
    }
    if (!colors.empty()) {
        xml.writeStartElement("basematerials"); xml.writeAttribute("id","1");
        for (const auto &c : colors) {
            xml.writeEmptyElement("base");
            xml.writeAttribute("name", c.name());
            xml.writeAttribute("displaycolor", c.name().toUpper());
        }
        xml.writeEndElement();
    }
    size_t firstIndex = 0, firstVertex = 0;
    for (size_t i = 0; i < model.parts.size(); ++i) {
        const auto &part = model.parts[i];
        xml.writeStartElement("object"); xml.writeAttribute("id",QString::number(i+2));
        xml.writeAttribute("type","model"); xml.writeAttribute("name",part.name);
        auto c = part.materialColor ? part.materialColor : base;
        if (c) {
            xml.writeAttribute("pid","1"); xml.writeAttribute("pindex",QString::number(colors.indexOf(*c)));
        }
        writeMeshXml(xml,part,model,firstIndex,firstVertex);
        firstIndex += part.triangleIndexCount;
        firstVertex += part.positions.size();
        xml.writeEndElement();
    }
    xml.writeEndElement();
    xml.writeStartElement("build");
    for (size_t i = 0; i < model.parts.size(); ++i) {
        xml.writeEmptyElement("item"); xml.writeAttribute("objectid",QString::number(i+2));
    }
    xml.writeEndDocument();
    if (xml.hasError()) throw std::runtime_error("Fehler beim Erstellen des 3MF-Modells.");
    QBuffer packed;
    packed.open(QIODevice::WriteOnly);
    QZipWriter zip(&packed);
    zip.addFile("[Content_Types].xml", QByteArrayLiteral(
        R"(<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/></Types>)"));
    zip.addFile("_rels/.rels", QByteArrayLiteral(
        R"(<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="model" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel" Target="/3D/3dmodel.model"/></Relationships>)"));
    zip.addFile("3D/3dmodel.model", document);
    zip.close();
    if (zip.status() != QZipWriter::NoError || out.write(packed.data()) != packed.size())
        throw std::runtime_error("3MF-Paket konnte nicht geschrieben werden.");
}
}
