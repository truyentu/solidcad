#include "OdBoundaryMapper.h"

#include <BRep_Tool.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <gp_Ax1.hxx>
#include <Geom2d_Curve.hxx>
#include <GCPnts_TangentialDeflection.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::Import {
namespace {

int segmentIndexForFace(const std::vector<TubeCAD::Tube::ReferenceSegment>& segments,
                        int sourceFaceIndex) {
    for (std::size_t i = 0; i < segments.size(); ++i) {
        const auto& ids = segments[i].sourceFaceIndices;
        if (std::find(ids.begin(), ids.end(), sourceFaceIndex) != ids.end()) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool mapPointOnLine(const TubeCAD::Tube::ReferenceSegment& segment,
                    const gp_Pnt& point,
                    double& sMm) {
    const gp_Vec tangent(segment.startTangent);
    sMm = segment.sStartMm + gp_Vec(segment.startPoint, point).Dot(tangent);
    return std::isfinite(sMm);
}

bool mapPointOnArc(const TubeCAD::Tube::ReferenceSegment& segment,
                   const gp_Pnt& point,
                   double& sMm) {
    const gp_Vec normal(segment.bendPlaneNormal);
    gp_Vec radius(segment.bendCenter, point);
    // Tọa độ trên major circle phải bỏ thành phần dọc pháp tuyến bend.
    radius -= normal * radius.Dot(normal);
    if (radius.Magnitude() <= 1.0e-9 || segment.clrMm <= 0.0) return false;
    radius.Normalize();
    gp_Vec startRadius(segment.bendCenter, segment.startPoint);
    startRadius.Normalize();
    double delta = std::atan2(normal.Dot(startRadius.Crossed(radius)),
                              startRadius.Dot(radius));
    if (std::abs(delta) < 1.0e-12) delta = 0.0;
    if (segment.signedSweepRad >= 0.0 && delta < 0.0) delta += 2.0 * M_PI;
    if (segment.signedSweepRad < 0.0 && delta > 0.0) delta -= 2.0 * M_PI;
    if (std::abs(delta) > std::abs(segment.signedSweepRad) + 1.0e-6) return false;
    sMm = segment.sStartMm + segment.clrMm * std::abs(delta);
    return std::isfinite(sMm);
}

bool mapPointToMaterial(const gp_Pnt& point,
                        const std::vector<TubeCAD::Tube::ReferenceSegment>& segments,
                        int segmentIndex,
                        const TubeCAD::Tube::TubeDatum& datum,
                        double outerRadiusMm,
                        const TubeCAD::Tube::ToleranceProfile& tol,
                        TubeCAD::Export::MaterialPoint& material) {
    const auto& segment = segments[segmentIndex];
    double sMm = 0.0;
    const bool mapped = segment.type == TubeCAD::Tube::ReferenceSegmentType::Line
        ? mapPointOnLine(segment, point, sMm)
        : mapPointOnArc(segment, point, sMm);
    if (!mapped) return false;

    gp_Vec zero(datum.angularZero);
    gp_Vec positive(datum.angularPositive);
    // Transport từ datum qua các bend trước, không reset góc về world frame.
    for (int i = 0; i < segmentIndex; ++i) {
        if (segments[i].type != TubeCAD::Tube::ReferenceSegmentType::Arc) continue;
        const gp_Ax1 rotation(gp_Pnt(0, 0, 0), segments[i].bendPlaneNormal);
        zero.Rotate(rotation, segments[i].signedSweepRad);
        positive.Rotate(rotation, segments[i].signedSweepRad);
    }

    gp_Pnt centerlinePoint = segment.startPoint;
    if (segment.type == TubeCAD::Tube::ReferenceSegmentType::Line) {
        centerlinePoint = segment.startPoint.Translated(
            gp_Vec(segment.startTangent) * (sMm - segment.sStartMm));
    } else {
        const double angle = (sMm - segment.sStartMm) / segment.clrMm *
            (segment.signedSweepRad < 0.0 ? -1.0 : 1.0);
        centerlinePoint.Rotate(gp_Ax1(segment.bendCenter, segment.bendPlaneNormal), angle);
        const gp_Ax1 rotation(gp_Pnt(0, 0, 0), segment.bendPlaneNormal);
        zero.Rotate(rotation, angle);
        positive.Rotate(rotation, angle);
    }

    const gp_Vec value(centerlinePoint, point);
    const double n = value.Dot(zero);
    const double b = value.Dot(positive);
    const double radius = std::sqrt(n * n + b * b);
    if (std::abs(radius - outerRadiusMm) > tol.outerRadiusBandMm) return false;
    material.sMm = sMm;
    material.thetaRad = std::atan2(b, n);
    material.radiusMm = radius;
    return true;
}

} // namespace

OdMappingResult OdBoundaryMapper::map(
    const OdBoundaryResult& boundaries,
    const std::vector<TubeCAD::Tube::ReferenceSegment>& segments,
    const TubeCAD::Tube::TubeDatum& datum,
    double outerRadiusMm,
    const TubeCAD::Tube::ToleranceProfile& tol) const {
    OdMappingResult result;
    if (!boundaries.success) {
        result.errorMessage = QStringLiteral(
            "Cannot map boundaries from an unsuccessful extraction.");
        return result;
    }
    if (segments.empty() || outerRadiusMm <= 0.0) {
        result.errorMessage = QStringLiteral(
            "Cannot map boundaries without segments and a positive OD radius.");
        return result;
    }

    double globalMin = std::numeric_limits<double>::max();
    double globalMax = -std::numeric_limits<double>::max();
    for (const SourceBoundaryFeature& sourceFeature : boundaries.features) {
        MappedBoundaryFeature mapped;
        mapped.id = sourceFeature.id;
        mapped.sourcePointCount = static_cast<int>(sourceFeature.edgeIndices.size());
        for (const int edgeIndex : sourceFeature.edgeIndices) {
            const auto edgeIt = std::find_if(
                boundaries.edges.begin(), boundaries.edges.end(),
                [edgeIndex](const OdEdgeRecord& record) {
                    return record.edgeIndex == edgeIndex;
                });
            if (edgeIt == boundaries.edges.end()) {
                ++mapped.mappingFailureCount;
                continue;
            }
            const int segmentIndex = segmentIndexForFace(
                segments, edgeIt->sourceFaceIndex);
            if (segmentIndex < 0) {
                ++mapped.mappingFailureCount;
                mapped.warnings << QStringLiteral(
                    "Boundary edge has no segment provenance; nearest-segment fallback was not used.");
                continue;
            }

            Standard_Real first = 0.0;
            Standard_Real last = 0.0;
            const Handle(Geom2d_Curve) pcurve = BRep_Tool::CurveOnSurface(
                edgeIt->edge, edgeIt->sourceFace, first, last);
            if (pcurve.IsNull()) {
                ++mapped.mappingFailureCount;
                mapped.warnings << QStringLiteral(
                    "Boundary edge is missing its source-face pcurve.");
                continue;
            }

            const int sampleCount = 16;
            for (int pointIndex = 0; pointIndex < sampleCount; ++pointIndex) {
                const double parameter = first + (last - first) * pointIndex /
                    static_cast<double>(sampleCount - 1);
                const gp_Pnt2d uv = pcurve->Value(parameter);
                const gp_Pnt point = BRepAdaptor_Surface(edgeIt->sourceFace).Value(uv.X(), uv.Y());
                TubeCAD::Export::MaterialPoint material;
                if (mapPointToMaterial(point, segments, segmentIndex,
                                       datum, outerRadiusMm, tol, material)) {
                    mapped.sourcePoints.push_back(point);
                    mapped.materialPoints.push_back(material);
                    ++mapped.mappedPointCount;
                } else {
                    ++mapped.mappingFailureCount;
                }
            }
        }

        if (mapped.materialPoints.empty()) mapped.status = QStringLiteral("unsupported");
        else if (boundaries.ambiguous) mapped.status = QStringLiteral("ambiguous");
        else if (mapped.mappingFailureCount > 0) mapped.status = QStringLiteral("partial");
        else mapped.status = QStringLiteral("mapped");

        if (!mapped.materialPoints.empty()) {
            mapped.sMinMm = mapped.sMaxMm = mapped.materialPoints.front().sMm;
            mapped.thetaMinRad = mapped.thetaMaxRad = mapped.materialPoints.front().thetaRad;
            for (const auto& point : mapped.materialPoints) {
                mapped.sMinMm = std::min(mapped.sMinMm, point.sMm);
                mapped.sMaxMm = std::max(mapped.sMaxMm, point.sMm);
                mapped.thetaMinRad = std::min(mapped.thetaMinRad, point.thetaRad);
                mapped.thetaMaxRad = std::max(mapped.thetaMaxRad, point.thetaRad);
            }
            globalMin = std::min(globalMin, mapped.sMinMm);
            globalMax = std::max(globalMax, mapped.sMaxMm);
        }
        result.features.push_back(std::move(mapped));
    }

    if (result.features.empty()) {
        result.errorMessage = QStringLiteral("No boundary features were available for mapping.");
        return result;
    }
    result.sOdMinMm = globalMin == std::numeric_limits<double>::max() ? 0.0 : globalMin;
    result.sOdMaxMm = globalMax == -std::numeric_limits<double>::max() ? 0.0 : globalMax;
    result.success = std::all_of(
        result.features.begin(), result.features.end(),
        [](const MappedBoundaryFeature& feature) {
            return feature.status == QStringLiteral("mapped");
        });
    if (!result.success) {
        result.warnings << QStringLiteral(
            "One or more boundary features are not fully mapped.");
    }
    return result;
}

} // namespace TubeCAD::Import
