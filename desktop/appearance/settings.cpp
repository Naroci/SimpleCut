#include "settings.h"
#include <QVector3D>
#include <algorithm>
#include <array>
#include <cmath>

namespace sc {
namespace {
using vec3 = QVector3D;
float dot(vec3 a,vec3 b) { return QVector3D::dotProduct(a,b); }
vec3 normalize(vec3 v) { return v.normalized(); }
vec3 reflect(vec3 v,vec3 n) { return v-2*dot(v,n)*n; }
float smoothstep(float a,float b,float x) {
    const float t=std::clamp((x-a)/(b-a),0.f,1.f); return t*t*(3-2*t);
}
using std::abs;
using std::cos;
using std::pow;
float max(float a,float b) { return std::max(a,b); }
#include "shading.inc"
}
QString label(Finish value) {
    static constexpr std::array names{"Aus","Ton","Kunststoff","Metall","Porzellan","Gummi","Hologram"};
    return QString::fromUtf8(names.at(size_t(value)));
}
QString label(Light value) {
    static constexpr std::array names{"Aus","Studio","Weiches Licht","Seitenlicht","Gegenlicht","Tageslicht"};
    return QString::fromUtf8(names.at(size_t(value)));
}
QImage preview(Finish finish,Light light,bool wireframe) {
    constexpr int size=112;
    QImage image(size,size,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    for(int y=0;y<size;++y) for(int x=0;x<size;++x) {
        const float nx=(2*x+1-size)/float(size-4), ny=(size-2*y-1)/float(size-4);
        const float r2=nx*nx+ny*ny;
        if(r2>=1) continue;
        QVector3D normal(nx,ny,std::sqrt(1-r2));
        auto color=shadeSurface(int(finish),int(light),{-1,-1,-1},normal,ny);
        if(wireframe) {
            const float lat=std::asin(ny)*5.1f;
            const float lon=std::atan2(nx,normal.z())*4.5f;
            auto edge=[](float t){return std::abs(t-std::round(t));};
            const bool line=std::min({edge(lat),edge(lon),edge(lat+lon)})<0.055f;
            color=line ? QVector3D(.85,.87,.90) : QVector3D(.14,.15,.16);
        }
        image.setPixelColor(x,y,QColor::fromRgbF(std::clamp(color.x(),0.f,1.f),std::clamp(color.y(),0.f,1.f),std::clamp(color.z(),0.f,1.f)));
    }
    return image;
}
}
