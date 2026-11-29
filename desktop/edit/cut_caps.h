#pragma once
#include "model_edit.h"
#include <array>

namespace sc {
using Triangle=std::array<uint32_t,3>;
using Ring=std::vector<uint32_t>;
// Rings follow the winding of the cap on the selected side.
std::vector<Triangle> capRings(std::vector<QVector3D> &points,std::vector<Ring> rings,CutFill fill);
}
