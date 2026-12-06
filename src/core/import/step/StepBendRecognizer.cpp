#include "StepBendRecognizer.h"

#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepTools.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Import {
namespace {

struct Candidate {
    TubePrimitive primitive;
    double area = 0.0;
};

bool finitePositive(double value) {
    return std::isfinite(value) && value > 0.0;
}

bool normalPointsAwayFromAxis(const TopoDS_Face& face, const gp_Ax1& axis) {
    double uMin = 0.0;
    double uMax = 0.0;
    double vMin = 0.0;
    double vMax = 0.0;
    BRepTools::UVBounds(face, uMin, uMax, vMin, vMax);
    if (!std::isfinite(uMin) || !std::isfinite(uMax) ||
        !std::isfinite(vMin) || !std::isfinite(vMax)) {
        return false;
    }

    BRepAdaptor_Surface surface(face, Standard_True);
    BRepLProp_SLProps props(
        surface, 0.5 * (uMin + uMax), 0.5 * (vMin + vMax), 1, 1.0e-7);
    if (!props.IsNormalDefined()) {
        return false;
    }

    gp_Vec normal(props.Normal());
    if (face.Orientation() == TopAbs_REVERSED) {
        normal.Reverse();
    }

    const gp_Vec axisDirection(axis.Direction());
    gp_Vec radial(axis.Location(), props.Value());
    radial -= axisDirection * radial.Dot(axisDirection);
    if (radial.SquareMagnitude() <= 1.0e-18) {
        return false;
    }
    radial.Normalize();
    return normal.Dot(radial) > 0.0;
}

double surfaceArea(const TopoDS_Face& face) {
    GProp_GProps properties;
    BRepGProp::SurfaceProperties(face, properties, Standard_False, Standard_False);
    return std::max(0.0, properties.Mass());
}

} // namespace

TubeRecognitionResult StepBendRecognizer::recognize(
    const TopoDS_Shape& shape,
    const TubeCAD::Tube::ToleranceProfile& tol) const {
    TubeRecognitionResult result;
    if (shape.IsNull()) {
        result.errorMessage = QStringLiteral("Cannot recognize tube primitives from a null shape.");
        return result;
    }

    std::vector<Candidate> candidates;
    int faceIndex = 0;
    for (TopExp_Explorer explorer(shape, TopAbs_FACE);
         explorer.More();
         explorer.Next(), ++faceIndex) {
        const TopoDS_Face face = TopoDS::Face(explorer.Current());
        BRepAdaptor_Surface surface(face, Standard_True);
        TubePrimitive primitive;
        primitive.faceIndex = faceIndex;
        primitive.face = face;

        if (surface.GetType() == GeomAbs_Cylinder) {
            const gp_Cylinder cylinder = surface.Cylinder();
            primitive.kind = TubePrimitiveKind::StraightOd;
            primitive.odRadiusMm = cylinder.Radius();
            primitive.axis = cylinder.Axis();
        } else if (surface.GetType() == GeomAbs_Torus) {
            const gp_Torus torus = surface.Torus();
            primitive.kind = TubePrimitiveKind::BendOd;
            primitive.odRadiusMm = torus.MinorRadius();
            primitive.axis = torus.Axis();
            primitive.bendCenter = torus.Location();
            primitive.clrMm = torus.MajorRadius();
            primitive.uMin = surface.FirstUParameter();
            primitive.uMax = surface.LastUParameter();
        } else {
            continue;
        }

        if (!finitePositive(primitive.odRadiusMm) ||
            (surface.GetType() == GeomAbs_Cylinder &&
             !normalPointsAwayFromAxis(face, primitive.axis))) {
            primitive.kind = TubePrimitiveKind::Rejected;
            primitive.rejectionReason = QStringLiteral("normalPointsInward");
            result.rejected.push_back(std::move(primitive));
            continue;
        }

        candidates.push_back({std::move(primitive), surfaceArea(face)});
    }

    if (candidates.empty()) {
        result.errorMessage = QStringLiteral(
            "No outward cylindrical or toroidal tube faces were recognized.");
        return result;
    }

    const double groupStep = std::max(tol.endpointJoinMm * 10.0, 1.0e-9);
    struct RadiusGroup {
        double representativeRadiusMm = 0.0;
        double totalArea = 0.0;
        std::vector<std::size_t> indices;
    };
    std::vector<RadiusGroup> groups;

    for (std::size_t index = 0; index < candidates.size(); ++index) {
        const double bucket = std::round(
            candidates[index].primitive.odRadiusMm / groupStep);
        auto group = std::find_if(
            groups.begin(), groups.end(),
            [bucket, groupStep](const RadiusGroup& current) {
                return std::round(current.representativeRadiusMm / groupStep) == bucket;
            });
        if (group == groups.end()) {
            groups.push_back({candidates[index].primitive.odRadiusMm, 0.0, {}});
            group = std::prev(groups.end());
        }
        group->totalArea += candidates[index].area;
        group->indices.push_back(index);
    }

    const auto winningGroup = std::max_element(
        groups.begin(), groups.end(),
        [](const RadiusGroup& left, const RadiusGroup& right) {
            return left.totalArea < right.totalArea;
        });
    if (winningGroup == groups.end()) {
        result.errorMessage = QStringLiteral("No valid tube radius group was recognized.");
        return result;
    }

    const auto representative = std::max_element(
        winningGroup->indices.begin(), winningGroup->indices.end(),
        [&candidates](std::size_t left, std::size_t right) {
            return candidates[left].area < candidates[right].area;
        });
    result.outerRadiusMm = candidates[*representative].primitive.odRadiusMm;

    for (std::size_t index = 0; index < candidates.size(); ++index) {
        const bool inWinningGroup = std::find(
            winningGroup->indices.begin(), winningGroup->indices.end(), index) !=
            winningGroup->indices.end();
        if (inWinningGroup) {
            result.odPrimitives.push_back(std::move(candidates[index].primitive));
        } else {
            candidates[index].primitive.kind = TubePrimitiveKind::Rejected;
            candidates[index].primitive.rejectionReason =
                QStringLiteral("radiusGroupNotDominant");
            result.rejected.push_back(std::move(candidates[index].primitive));
        }
    }

    if (result.odPrimitives.empty() || !finitePositive(result.outerRadiusMm)) {
        result.errorMessage = QStringLiteral(
            "Dominant tube radius group produced no primitives.");
        result.odPrimitives.clear();
        return result;
    }

    result.success = true;
    return result;
}

} // namespace TubeCAD::Import
