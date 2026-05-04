#pragma once

#include "StraightExportTypes.h"

namespace TubeCAD::Export {

class StraightTubeBuilder {
public:
    TopoDS_Shape buildHollowTube(double lengthMm, double outerDiameterMm, double wallThicknessMm) const;
    std::vector<TopoDS_Shape> buildBendMarkerRings(const std::vector<BendZone>& zones, double outerRadiusMm) const;
};

} // namespace TubeCAD::Export
