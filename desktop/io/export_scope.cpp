#include "export_scope.h"
#include "mesh_io.h"
#include "model_export.h"
#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <algorithm>
#include <stdexcept>

namespace sc {
namespace {
void fail(const QString &message) { throw std::runtime_error(message.toStdString()); }

void appendWhole(Model &out,const Model &source,const Part &part,size_t firstIndex,size_t vertexBase) {
    std::vector<uint32_t> local;
    local.reserve(part.triangleIndexCount);
    for(size_t n=firstIndex;n<firstIndex+part.triangleIndexCount;++n)
        local.push_back(uint32_t(source.triangles[n]-vertexBase));
    appendPart(out,part,local);
}

QString portableName(QString name) {
    static const QRegularExpression unsafe(R"tag([\x00-\x1f<>:"/\\|?*])tag");
    name=name.normalized(QString::NormalizationForm_C).trimmed().replace(unsafe,"_");
    while(name.endsWith('.') || name.endsWith(' ')) name.chop(1);
    return name.isEmpty() ? QStringLiteral("Objekt") : name;
}
}

Model selectedGeometry(const Model &source,std::span<const int> faces) {
    std::vector<int> ids(faces.begin(),faces.end());
    std::sort(ids.begin(),ids.end());
    ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
    if(ids.empty() || ids.front()<0 || size_t(ids.back())>=source.triangles.size()/3)
        fail("Bitte zuerst eine gültige Auswahl bestätigen.");
    Model result;
    size_t first=0,vertexBase=0;
    auto begin=ids.begin();
    for(const auto &part:source.parts) {
        auto end=std::lower_bound(begin,ids.end(),(first+part.triangleIndexCount)/3);
        if(begin!=end && size_t(end-begin)*3==part.triangleIndexCount) {
            appendWhole(result,source,part,first,vertexBase);
        } else if(begin!=end) {
            Part subset;
            subset.name=part.name;
            subset.orientation=part.orientation;
            subset.materialColor=part.materialColor;
            std::vector<int> remap(part.positions.size(),-1);
            for(auto it=begin;it!=end;++it) {
                for(int k=0;k<3;++k) {
                    auto index=source.triangles[size_t(*it)*3+k];
                    auto &mapped=remap.at(index-vertexBase);
                    if(mapped<0) {
                        mapped=int(subset.positions.size());
                        subset.positions.push_back(source.vertices[index].position);
                        if(!part.colors.empty()) subset.colors.push_back(part.colors[index-vertexBase]);
                        subset.normals.push_back(source.vertices[index].normal);
                    }
                    subset.corners.push_back(uint32_t(mapped));
                }
                subset.faceSizes.push_back(3);
            }
            auto local=subset.corners;
            appendPart(result,std::move(subset),local);
        }
        first+=part.triangleIndexCount;
        vertexBase+=part.positions.size();
        begin=end;
    }
    return result;
}

QStringList collectionNames(const Model &source,const QString &sourcePath,const QString &suffix) {
    if(!std::ranges::any_of(exportFilters(),[&](const QString &filter){ return exportSuffix(filter)==suffix; }))
        fail("Unbekanntes Exportformat.");
    auto stem=portableName(QFileInfo(sourcePath).completeBaseName());
    static const QRegularExpression reserved(R"(^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])($|\.))",
                                             QRegularExpression::CaseInsensitiveOption);
    if(reserved.match(stem).hasMatch()) stem.prepend('_');
    QStringList names;
    QSet<QString> used;
    for(const auto &part:source.parts) {
        QString base=stem+"."+portableName(part.name);
        QString candidate=base+"."+suffix;
        for(int i=2;used.contains(candidate.toCaseFolded());++i)
            candidate=base+"_"+QString::number(i)+"."+suffix;
        used.insert(candidate.toCaseFolded());
        names.push_back(candidate);
    }
    return names;
}

void writeCollection(const Model &source,const QString &sourcePath,const QString &suffix,
                     const QDir &destination,std::optional<QColor> baseColor) {
    auto names=collectionNames(source,sourcePath,suffix);
    if(names.isEmpty()) fail("Keine Objekte zum Exportieren vorhanden.");
    for(const auto &name:names) {
        if(QFileInfo::exists(destination.filePath(name)))
            fail("Datei bereits vorhanden: "+name+". Bitte einen anderen Zielordner wählen.");
    }
    QTemporaryDir stage(destination.filePath(".simplecut-XXXXXX"));
    if(!stage.isValid()) fail(stage.errorString());
    size_t first=0,base=0;
    for(size_t i=0;i<source.parts.size();++i) {
        Model object;
        const auto &part=source.parts[i];
        appendWhole(object,source,part,first,base);
        writeModel(object,stage.filePath(names.at(i)),baseColor);
        first+=part.triangleIndexCount;
        base+=part.positions.size();
    }
    QStringList published;
    try {
        for(const auto &name:QDir(stage.path()).entryList(QDir::Files)) {
            const auto target=destination.filePath(name);
            QFile staged(stage.filePath(name));
            if(!staged.rename(target)) {
                // Material libraries are content-addressed and may already be shared.
                QFile existing(target);
                if(name.endsWith(".mtl") && staged.open(QIODevice::ReadOnly) &&
                   existing.open(QIODevice::ReadOnly) && staged.readAll()==existing.readAll()) continue;
                fail("Export fehlgeschlagen: "+target+" — "+staged.errorString());
            }
            published.push_back(target);
        }
    } catch(...) {
        for(const auto &target:published) if(!target.endsWith(".mtl")) QFile::remove(target);
        throw;
    }
}
}
