#pragma once
#include "core/model.h"
#include <memory>
class QZipReader;
namespace sc {
inline constexpr auto production3mfNamespace=u"http://schemas.microsoft.com/3dmanufacturing/production/2015/06";
float modelUnit3mf(QStringView unit);
std::shared_ptr<Model> readProduction3mf(QZipReader &zip,const QString &root);
}
