#pragma once

#include "DevelopedCenterline.h"

#include <optional>

namespace TubeCAD::Export {

class TubeMaterialMapper {
public:
    explicit TubeMaterialMapper(const DevelopedCenterline& c);

    std::optional<MaterialPoint> bentPointToMaterial(const gp_Pnt& p) const;
    gp_Pnt materialToStraightPoint(const MaterialPoint& mp) const;
    void annotateBendOverlap(MappedNotchLoop& loop) const;

private:
    const DevelopedCenterline& m_centerline;
};

} // namespace TubeCAD::Export
