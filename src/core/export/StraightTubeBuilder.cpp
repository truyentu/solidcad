#include "StraightTubeBuilder.h"

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <cmath>

namespace TubeCAD::Export {
namespace {
// Slightly oversize marker rings so annotations sit visibly outside the tube surface.
constexpr double kBendMarkerRadiusScale = 1.002;
}

TopoDS_Shape StraightTubeBuilder::buildHollowTube(double length, double od, double wt) const {
    if (!std::isfinite(length) || !std::isfinite(od) || !std::isfinite(wt)) {
        return {};
    }

    const double ro = od * 0.5;
    if (length <= 0 || od <= 0 || wt <= 0 || wt >= ro) {
        return {};
    }

    try {
        const double ri = ro - wt;
        TopoDS_Shape outer = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), ro, length).Shape();
        TopoDS_Shape inner = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(-1, 0, 0), gp_Dir(1, 0, 0)), ri, length + 2).Shape();

        BRepAlgoAPI_Cut cut(outer, inner);
        cut.SetFuzzyValue(1e-5);
        cut.Build();
        if (!cut.IsDone()) {
            return {};
        }

        TopoDS_Shape result = cut.Shape();
        BRepCheck_Analyzer analyzer(result);
        return analyzer.IsValid() ? result : TopoDS_Shape();
    } catch (...) {
        return {};
    }
}

std::vector<TopoDS_Shape> StraightTubeBuilder::buildBendMarkerRings(const std::vector<BendZone>& zones, double radius) const {
    std::vector<TopoDS_Shape> out;
    if (!std::isfinite(radius) || radius <= 0) {
        return out;
    }

    for (const auto& zone : zones) {
        if (!std::isfinite(zone.sStartMm) || !std::isfinite(zone.sEndMm) ||
            zone.sStartMm < 0 || zone.sEndMm < zone.sStartMm) {
            continue;
        }

        for (double s : {zone.sStartMm, zone.sEndMm}) {
            try {
                gp_Circ circle(gp_Ax2(gp_Pnt(s, 0, 0), gp_Dir(1, 0, 0)), radius * kBendMarkerRadiusScale);
                TopoDS_Edge edge = BRepBuilderAPI_MakeEdge(circle);
                out.push_back(BRepBuilderAPI_MakeWire(edge));
            } catch (...) {
                continue;
            }
        }
    }

    return out;
}

} // namespace TubeCAD::Export
