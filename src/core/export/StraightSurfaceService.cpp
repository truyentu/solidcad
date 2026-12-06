#include "StraightSurfaceService.h"

#include "OuterSurfaceCutTopology.h"

#include <BRepCheck_Analyzer.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Export {
namespace {

OuterSurfaceLaserPathStats makeLaserPath(
    const TubeCAD::Import::MappedBoundaryFeature& feature,
    const OuterSurfaceCutResult& classified) {
    OuterSurfaceLaserPathStats path;
    path.id = feature.id;
    path.sourcePointCount = feature.sourcePointCount;
    path.sampledPointCount = static_cast<int>(classified.outerChain.materialPoints.size());
    path.usesOuterSurfaceOnly = true;
    path.isClosed = classified.stats.isClosed;
    path.sMinMm = classified.stats.sMinMm;
    path.sMaxMm = classified.stats.sMaxMm;
    path.thetaMinRad = classified.stats.thetaMinRad;
    path.thetaMaxRad = classified.stats.thetaMaxRad;
    path.developedPoints = classified.outerChain.materialPoints;
    path.straightPoints = classified.outerChain.straightPreviewPoints;
    return path;
}

bool allFacesAreCylindrical(const TopoDS_Shape& shape) {
    if (shape.IsNull()) return false;
    int faceCount = 0;
    for (TopExp_Explorer explorer(shape, TopAbs_FACE);
         explorer.More(); explorer.Next()) {
        BRepAdaptor_Surface surface(TopoDS::Face(explorer.Current()));
        if (surface.GetType() != GeomAbs_Cylinder) return false;
        ++faceCount;
    }
    return faceCount > 0;
}

} // namespace

StraightSurfaceOutput StraightSurfaceService::build(
    const TubeCAD::Import::OdMappingResult& mapping,
    const TubeCAD::Tube::TubeDatum& datum,
    double outerRadiusMm,
    const TubeCAD::Tube::ToleranceProfile& tol) const {
    StraightSurfaceOutput output;
    output.radiusMm = outerRadiusMm;
    output.sourceFeatureCount = static_cast<int>(mapping.features.size());
    if (!mapping.success) {
        output.warnings << QStringLiteral(
            "OD boundary mapping failed; no straight surface was built.");
        return output;
    }
    if (!std::isfinite(outerRadiusMm) || outerRadiusMm <= 0.0 ||
        !std::isfinite(mapping.sOdMinMm) || !std::isfinite(mapping.sOdMaxMm) ||
        mapping.sOdMaxMm <= mapping.sOdMinMm) {
        output.warnings << QStringLiteral(
            "OD mapping has invalid radius or laser envelope bounds.");
        return output;
    }

    output.laserOriginShiftMm = -std::min(0.0, mapping.sOdMinMm);
    output.laserEnvelopeLengthMm = mapping.sOdMaxMm - mapping.sOdMinMm;

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = output.laserEnvelopeLengthMm;
    input.outerRadiusMm = outerRadiusMm;
    input.tolerances = tol;

    OuterSurfaceCutClassifier classifier;
    for (const auto& feature : mapping.features) {
        if (feature.status == QStringLiteral("mapped")) {
            ++output.mappedFeatureCount;
        } else if (feature.status == QStringLiteral("partial")) {
            ++output.partialFeatureCount;
        } else if (feature.status == QStringLiteral("ambiguous")) {
            ++output.ambiguousFeatureCount;
            continue;
        } else {
            ++output.unsupportedFeatureCount;
            continue;
        }

        MaterialNotchLoop loop;
        loop.id = feature.id;
        loop.sourceFeature = feature.id;
        loop.role = NotchLoopRole::Outer;
        for (MaterialPoint point : feature.materialPoints) {
            point.sMm += output.laserOriginShiftMm;
            loop.materialPoints.push_back(point);
        }
        OuterSurfaceCutInput cutInput;
        cutInput.sourceFeature = feature.id;
        cutInput.sourceLoop = loop;
        cutInput.developedLengthMm = output.laserEnvelopeLengthMm;
        cutInput.outerRadiusMm = outerRadiusMm;
        cutInput.tolerances = tol;
        const OuterSurfaceCutResult classified = classifier.classify(cutInput);
        if (classified.stats.classificationRejected ||
            classified.stats.kind == OuterSurfaceCutKind::Unknown) {
            ++output.unsupportedFeatureCount;
            output.warnings << QStringLiteral(
                "Mapped feature %1 could not be classified for analytic OD output.")
                .arg(feature.id);
            continue;
        }

        const OuterSurfaceLaserPathStats path = makeLaserPath(feature, classified);
        switch (classified.stats.kind) {
            case OuterSurfaceCutKind::FullWrapStartCope:
                input.startCope = path;
                break;
            case OuterSurfaceCutKind::FullWrapEndCope:
                input.endCope = path;
                break;
            case OuterSurfaceCutKind::ClosedSideHole:
                input.sideNotches.push_back(path);
                break;
            case OuterSurfaceCutKind::StartOpenSlot:
                input.startOpenSlots.push_back(path);
                break;
            case OuterSurfaceCutKind::EndOpenSlot:
                input.endOpenSlots.push_back(path);
                break;
            case OuterSurfaceCutKind::ThroughSlot:
                input.throughSlots.push_back(path);
                break;
            case OuterSurfaceCutKind::Unknown:
                break;
        }
    }

    const OuterSurfaceCamSafeCylinderResult built =
        OuterSurfaceCamSafeCylinderBuilder().build(input);
    output.shape = built.shape;
    output.legacyBuilderCamSafe = built.camSafe;
    output.warnings.append(built.warnings);
    if (output.shape.IsNull()) {
        output.warnings << QStringLiteral(
            "Analytic OD builder returned no shape; no faceted fallback was used.");
        return output;
    }

    output.valid = BRepCheck_Analyzer(output.shape).IsValid();
    output.analytic = allFacesAreCylindrical(output.shape);
    (void)datum;
    return output;
}

} // namespace TubeCAD::Export
