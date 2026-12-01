#include "meshopt_gltf.h"
#include "third_party/meshoptimizer/meshoptimizer.h"
#include <QFileInfo>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QSet>
#include <QtEndian>
#include <algorithm>
#include <bit>
#include <stdexcept>

namespace sc {
namespace {
constexpr auto extension="EXT_meshopt_compression";
[[noreturn]] void fail(const char *reason) { throw std::runtime_error(reason); }
int integer(const QJsonObject &o,const char *key,int absent=-1) {
    auto value=o.value(key);
    if(value.isUndefined() && absent>=0) return absent;
    auto n=value.toInt(-1);
    if(n<0) fail("Invalid offset, length or index in compressed glTF.");
    return n;
}
QByteArrayView slice(QByteArrayView src,int start,int length) {
    if(start<0 || length<0 || start>src.size() || length>src.size()-start)
        fail("A glTF buffer view exceeds its source buffer.");
    return src.sliced(start,length);
}
void word(QByteArray &out,quint32 n) {
    auto le=qToLittleEndian(n);
    out.append(reinterpret_cast<const char*>(&le),4);
}
void align(QByteArray &out,char fill=0) {out.append((4-out.size()%4)%4,fill);}
void unpackView(QByteArray &out,QByteArrayView src,const QJsonObject &view,const QJsonObject &ext) {
    int length=integer(view,"byteLength"),stride=integer(ext,"byteStride"),count=integer(ext,"count");
    if(!count || !stride || qint64(stride)*count!=length || integer(view,"byteStride",stride)!=stride)
        fail("Invalid meshopt element count or stride.");
    auto mode=ext.value("mode").toString(),filter=ext.value("filter").toString("NONE");
    auto input=reinterpret_cast<const unsigned char*>(src.data());
    const auto begin=out.size();
    if(length>INT_MAX-begin) fail("Decoded glTF exceeds the viewport buffer limit.");
    out.resizeForOverwrite(begin+length);
    auto dst=out.data()+begin;
    int status=-1;
    if(mode=="ATTRIBUTES" && stride<=256 && stride%4==0)
        status=meshopt_decodeVertexBuffer(dst,count,stride,input,src.size());
    else if((stride==2 || stride==4) && filter=="NONE") {
        if(mode=="TRIANGLES" && count%3==0) status=meshopt_decodeIndexBuffer(dst,count,stride,input,src.size());
        if(mode=="INDICES") status=meshopt_decodeIndexSequence(dst,count,stride,input,src.size());
    }
    if(status) fail("Invalid meshopt bitstream or compression mode.");
    if(filter=="NONE") return;
    if(filter=="OCTAHEDRAL" && (stride==4 || stride==8)) meshopt_decodeFilterOct(dst,count,stride);
    else if(filter=="QUATERNION" && stride==8) meshopt_decodeFilterQuat(dst,count,stride);
    else if(filter=="EXPONENTIAL") meshopt_decodeFilterExp(dst,count,stride);
    else fail("Invalid meshopt attribute filter.");
}

// Assimp's vector accessor reader copies native floats. Expand quantized spatial attributes
// after decompression (including sparse overrides), leaving index and joint accessors intact.
float component(const char *p,int type,bool normalized) {
    switch(type) {
    case 5120: {int v=qint8(*p); return normalized?std::max(-1.f,v/127.f):v;}
    case 5121: {int v=quint8(*p); return normalized?v/255.f:v;}
    case 5122: {int v=qFromLittleEndian<qint16>(p); return normalized?std::max(-1.f,v/32767.f):v;}
    case 5123: {int v=qFromLittleEndian<quint16>(p); return normalized?v/65535.f:v;}
    default: fail("Invalid quantized glTF attribute type.");
    }
}
void expandVectors(QJsonObject &doc,QJsonArray &views,QByteArray &data) {
    QSet<int> ids;
    auto collect=[&](QJsonObject attrs) {
        for(auto it=attrs.begin();it!=attrs.end();++it)
            if(it.key()=="POSITION" || it.key()=="NORMAL" || it.key()=="TANGENT" || it.key().startsWith("TEXCOORD_"))
                ids.insert(it.value().toInt(-1));
    };
    for(auto m:doc.value("meshes").toArray()) for(auto v:m.toObject().value("primitives").toArray()) {
        auto p=v.toObject(); collect(p.value("attributes").toObject());
        for(auto t:p.value("targets").toArray()) collect(t.toObject());
    }
    auto accessors=doc.value("accessors").toArray();
    for(int id:ids) {
        if(id<0 || id>=accessors.size()) fail("Invalid glTF attribute accessor.");
        auto a=accessors[id].toObject(); int type=integer(a,"componentType");
        if(type==5126) continue;
        auto shape=a.value("type").toString();
        int dims=shape=="VEC2"?2:shape=="VEC3"?3:shape=="VEC4"?4:0;
        if(!dims || type<5120 || type>5123) fail("Unsupported quantized glTF vector.");
        const int width=type<=5121?1:2;
        auto expand=[&](QJsonObject &range,int count) {
            auto view=views.at(integer(range,"bufferView")).toObject();
            auto stride=integer(view,"byteStride",width*dims);
            auto offset=integer(range,"byteOffset",0);
            auto bytes=slice(data,integer(view,"byteOffset"),integer(view,"byteLength"));
            if(!count || stride<width*dims || qint64(offset)+qint64(count-1)*stride+width*dims>bytes.size()
                || qint64(count)*dims*4>INT_MAX-data.size()-4)
                fail("Invalid quantized glTF accessor range.");
            QByteArray floats(count*dims*4,Qt::Uninitialized);
            for(int i=0;i<count;++i) for(int k=0;k<dims;++k) {
                float v=component(bytes.data()+offset+qsizetype(i)*stride+k*width,type,a.value("normalized").toBool());
                qToLittleEndian(std::bit_cast<quint32>(v),floats.data()+(qsizetype(i)*dims+k)*4);
            }
            align(data);
            range["bufferView"]=views.size(); range.remove("byteOffset");
            views.append(QJsonObject{{"buffer",0},{"byteOffset",data.size()},{"byteLength",floats.size()}});
            data+=floats;
        };
        if(a.contains("bufferView")) expand(a,integer(a,"count"));
        if(a.contains("sparse")) {
            auto sparse=a.value("sparse").toObject(),values=sparse.value("values").toObject();
            expand(values,integer(sparse,"count")); sparse["values"]=values;a["sparse"]=sparse;
        }
        // Bounds are optional for Assimp's geometry reader; recompute them from decoded positions in SimpleCut.
        a.remove("min"); a.remove("max"); a.remove("normalized"); a["componentType"]=5126;
        accessors[id]=a;
    }
    doc["accessors"]=accessors;
}
}

QByteArray unpackMeshoptGltf(const QString &path,bool binary) {
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) throw std::runtime_error(file.errorString().toStdString());
    QByteArray json;
    if(binary) {
        auto h=file.read(20);
        if(h.size()!=20 || h.first(4)!="glTF" || h.last(4)!="JSON") return {};
        auto n=qFromLittleEndian<quint32>(h.constData()+12);
        if(n>file.size()-20) fail("Truncated GLB JSON chunk.");
        json=file.read(n);
    } else json=file.readAll();
    if(!json.contains(extension)) return {};
    auto doc=QJsonDocument::fromJson(json).object();
    if(!doc.value("extensionsUsed").toArray().contains(extension)) return {};
    const auto buffers=doc.value("buffers").toArray();
    QHash<int,QByteArray> cache;
    auto buffer=[&](int index)->QByteArrayView {
        if(index>=buffers.size()) fail("Missing glTF buffer.");
        if(!cache.contains(index)) {
            auto b=buffers[index].toObject(); auto uri=b.value("uri").toString();
            QByteArray bytes;
            if(uri.isEmpty() && binary && index==0) {
                auto h=file.read(8);
                if(h.size()!=8 || h.last(4)!=QByteArray("BIN\0",4)) fail("Missing GLB binary chunk.");
                auto n=qFromLittleEndian<quint32>(h.constData());
                if(n>file.bytesAvailable()) fail("Truncated GLB binary chunk.");
                bytes=file.read(n);
            } else if(uri.startsWith("data:") && uri.section(',',0,0).endsWith(";base64")) {
                bytes=QByteArray::fromBase64(uri.section(',',1).toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
            } else {
                if(uri.isEmpty() || !QUrl(uri).isRelative()) fail("Missing local glTF buffer URI.");
                QFile source(QFileInfo(path).dir().filePath(QUrl::fromPercentEncoding(uri.toUtf8())));
                if(!source.open(QIODevice::ReadOnly)) throw std::runtime_error(source.errorString().toStdString());
                bytes=source.readAll();
            }
            auto n=integer(b,"byteLength");
            if(bytes.size()<n) fail("Truncated glTF buffer.");
            bytes.truncate(n); cache.insert(index,std::move(bytes));
        }
        return cache.constFind(index).value();
    };
    auto views=doc.value("bufferViews").toArray();
    QByteArray data;
    for(qsizetype i=0;i<views.size();++i) {
        auto v=views.at(i).toObject(),extensions=v.value("extensions").toObject();
        auto ext=extensions.take(extension).toObject();
        const auto &src=ext.isEmpty()?v:ext;
        auto bytes=slice(buffer(integer(src,"buffer")),integer(src,"byteOffset",0),integer(src,"byteLength"));
        align(data);
        auto offset=data.size();
        if(ext.isEmpty()) data.append(bytes.data(),bytes.size());
        else unpackView(data,bytes,v,ext);
        if(data.size()>INT_MAX) fail("Decoded glTF exceeds the viewport buffer limit.");
        if(extensions.isEmpty()) v.remove("extensions"); else v["extensions"]=extensions;
        v["buffer"]=0; v["byteOffset"]=offset; views[i]=v;
    }
    expandVectors(doc,views,data);
    doc["bufferViews"]=views;
    doc["buffers"]=QJsonArray{QJsonObject{{"byteLength",data.size()}}};
    for(auto key:{"extensionsUsed","extensionsRequired"}) {
        auto a=doc.value(key).toArray();
        for(qsizetype i=a.size();i-->0;) if(a[i].toString()==extension || a[i].toString()=="KHR_mesh_quantization") a.removeAt(i);
        if(a.isEmpty()) doc.remove(key); else doc[key]=a;
    }
    json=QJsonDocument(doc).toJson(QJsonDocument::Compact); align(json,' '); align(data);
    QByteArray glb("glTF"); word(glb,2); word(glb,28+json.size()+data.size());
    word(glb,json.size()); glb+="JSON"; glb+=json;
    word(glb,data.size()); glb.append("BIN\0",4); glb+=data;
    return glb;
}
}
