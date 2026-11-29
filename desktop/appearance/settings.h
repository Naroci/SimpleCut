#pragma once
#include <QColor>
#include <QImage>
#include <QString>
#include <optional>

namespace sc {
enum class Finish { Off, Clay, Plastic, Metal, Porcelain, Rubber, Hologram, Count };
enum class Light { Off, Studio, Soft, Side, Rim, Day, Count };
struct Appearance {
    Finish finish = Finish::Clay;
    Light light = Light::Studio;
    bool wireframe = false;
    std::optional<QColor> baseColor;
    bool operator==(const Appearance &) const = default;
};
QString label(Finish finish);
QString label(Light light);
QImage preview(Finish finish, Light light, bool wireframe = false);
}
